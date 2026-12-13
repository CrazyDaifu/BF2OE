from monitor_evidence import Evidence
"""Cluster asynchronous pending policy; no game-thread wait or timeout fallback."""
from pathlib import Path
from collections import Counter,deque
import argparse
import traceback
import json
import os
import statistics
import struct
import subprocess
import threading
import time
import observe
import payload
import realtime_reader
import mailbox
import bridge_support
from idle_poll import IdlePoll, has_work
from worker_pool import drain_services
from controller_timing import ControllerTiming
scope_policy=bridge_support.load('cluster_scope_policy',Path(__file__).resolve().parent.parent/'ai-local-pending-host-20261024/pending_policy.py')
from connection import Connection
from service import Clock,Service
from runtime_telemetry import (ClusterCounters,TimingSamples,initialize_advance_timing,
    observe_advance_events,close_advance_timing,advance_sample)
from session_mode import capture_command

TELEMETRY = None
VALIDATION_DEBUG = True
import product_receipts
import retention
RESIDENT_CONFIG = None
PUBLISHER_IDENTITY = None
SESSION_GUARD = None
RETURN_WAIT_NS=10_000_000_000

HERE=Path(__file__).resolve().parent.parent/'ai-cluster-pending-20261023';ROOT=HERE.parents[2]
save,read=observe.save,observe.read

def prepare_graphs(folder,snapshot):
    maps={}
    for i,e in enumerate(snapshot['maps']):
        if not 1<=e['counts']['clusters']<=payload.OVERLAY_MAX:
            raise ValueError('prepared cluster count exceeds owned enabled overlay capacity (8192)')
        generation=i+1
        raw={k:(folder/e['files'][k]).read_bytes() for k in ('clusters','portals','weights')}
        graph=folder/f'cluster-{i}.bin'
        graph.write_bytes(struct.pack('<8s4IQ',b'CASTAR01',e['counts']['clusters'],e['counts']['portals'],e['counts']['weights'],0,generation)+raw['clusters']+raw['portals']+raw['weights'])
        maps[e['graph'],e['selector']]=dict(entry=e,raw=raw,graph_file=graph,generation=generation)
    return maps

class Tracker:
    def __init__(self,reader,maps,services,allocation,native_fallbacks=None):
        self.reader=reader;self.maps=maps;self.services=services;self.allocation=allocation
        self.native_fallbacks=native_fallbacks or {}
        self.requests={};self.active={};self.reply_ids=set();self.events=deque(maxlen=retention.EVENT_WINDOW);self.batch=0;self.counts=Counter();self.attempts={}
        self.submitted_ns={};self.timing=TimingSamples()
        self.history=None;self.rolling_history=True;self.new_request_ids=deque();self.retired_candidates=deque();self.retired_candidate_ids=set();self.total_requests=0;self.total_events=0;self.last_request_id=0;self.tombstones=retention.Tombstones()
    def start_history(self,out):self.history=retention.HistoryStore(out)
    def record(self,name,value):
        if self.history is not None:self.history.append(name,value)
    def pending_reply_count(self):return len(self.reply_ids)
    def compact(self,pending):
        if self.history is None:return 0
        protected={entry['rid'] for entry in pending.values()};removed=0
        for _ in range(len(self.retired_candidates)):
            rid=self.retired_candidates.popleft();self.retired_candidate_ids.discard(rid)
            r=self.requests.get(rid)
            if r is None:continue
            if not retention.can_archive(rid,r,self.active.get(r['resource']),protected,self.attempts):
                self.retired_candidates.append(rid);self.retired_candidate_ids.add(rid);continue
            self.history.append('requests',r);self.tombstones.remember(r);self.requests.pop(rid);removed+=1
        return removed
    def finish_history(self):
        if self.history is not None:self.history.export_all(self.requests)
    def submit(self,r,*,retry=False):
        snapshot=overlay.read(self.reader,self.allocation,r)
        revision=snapshot['input_revision']
        if retry and revision<=r['input_revision']:
            raise ValueError('retry requires a newer owner-owned enabled revision')
        if retry and snapshot['enabled_overlay']==r['enabled_overlay']:
            raise ValueError('retry requires changed enabled truth values; no redundant redispatch')
        self.batch+=1;r['batch']=self.batch;r['input_revision']=revision
        r['enabled_overlay']=snapshot['enabled_overlay'];r['overlay_identity']=snapshot['identity']
        self.reply_ids.discard(r['request_id']);r.pop('reply',None);r.pop('handled',None)
        key=(r['graph'],r['selector']&65535)
        submitted_ns=time.perf_counter_ns()
        if not self.services[key].submit(self.batch,[r]):
            r['not_dispatched']='worker_queue_full';return False
        self.attempts[self.batch]=(r['request_id'],revision)
        self.submitted_ns[self.batch]=submitted_ns
        r.setdefault('attempts',[]).append(dict(batch=self.batch,input_revision=revision,retry=retry))
        self.counts['dispatched']+=1
        if retry:self.counts['redispatched']+=1
        return True
    def refresh(self,r,proof):
        if r.get('retired') or self.active.get(r['resource']) is not r:
            self.counts['refresh_after_retirement']+=1;return
        if r.get('retry_count',0)>=8:
            raise ValueError('enabled overlay changed more than eight times for one held request')
        prior=r['input_revision']
        if not self.submit(r,retry=True):raise RuntimeError('worker queue full during enabled refresh')
        r['retry_count']=r.get('retry_count',0)+1
        refresh=r.setdefault('refresh_events',[])
        refresh.append(dict(reason=proof['reject_reason'],cookie=proof['cookie'],
            previous_revision=prior,input_revision=r['input_revision']))
        if len(refresh)>16:del refresh[:-16]
    def process(self,events):
        events=[{k:v for k,v in e.items() if k!='raw'} for e in events]
        self.total_events+=len(events);self.events.extend(events)
        if self.history is not None:
            for e in events:self.history.append('events',e)
        for e in events:
            kind=e['kind'];resource=e['w0'];rid=e['sequence_extended']
            if kind==1:
                r=dict(request_id=rid,generation=rid,resource=resource,tid=e['tid'],owner=e['w1'],manager=e['w2'],graph=e['w3'],
                    start=e['w4'],goal=e['w5'],xyz_bits=[e[f'w{x}'] for x in range(6,12)],tree=e['w12'],selector=e['w14'],input_event=e)
                if (self.total_requests and rid<=self.last_request_id) or self.tombstones.contains(rid):raise ValueError('native request sequence reused or regressed')
                self.last_request_id=rid;self.total_requests+=1;self.new_request_ids.append(rid)
                self.requests[rid]=r;self.active[resource]=r
            elif kind==2:
                r=self.active.get(resource)
                if r is None:continue
                r.update(ready_sequence=rid,start_pointer=e['w11'],goal_pointer=e['w12'],ready_event=e,async_held=bool(e['w13']))
                if r['async_held'] and not r.get('held_counted'):
                    self.counts['held_requests']+=1;r['held_counted']=True
                if r['graph']!=e['w1'] or r['selector']!=e['w10']:r['not_dispatched']='ready_changed';continue
                key=(r['graph'],r['selector']&65535);m=self.maps.get(key)
                if m is None:
                    if not r.get('async_held'):
                        policy=self.native_fallbacks.get(key,{})
                        reason=policy.get('reason','unprepared_graph')
                        scope_policy.record_native_scope('cluster',r,reason,self.counts)
                    else:r['not_dispatched']='unprepared_graph'
                    continue
                entry=m['entry']
                if (e['w2'],e['w3'],e['w4'],e['w5'],e['w8'],e['w9'])!=(entry['counts']['clusters'],entry['pointers']['clusters'],entry['counts']['portals'],entry['pointers']['portals'],entry['counts']['weights'],entry['pointers']['weights']):
                    r['not_dispatched']='descriptor_changed';continue
                if not r.get('async_held'):
                    scope_policy.record_native_scope('cluster',r,scope_policy.RegistrationStatus.NATIVE_SCOPE,self.counts)
                    continue
                r['max_iterations'],r['max_depth']=struct.unpack('<2I',self.reader.read(resource+8,8))
                self.submit(r)
            elif kind==7:
                r=self.active.get(resource)
                if r is not None and r['owner']==e['w10']:
                    r['retired']=True;r['retirement_evidence']=dict(kind=7,request_id=r['request_id'],generation=r['generation'],resource=resource,owner=e['w10'],sequence=rid);self.active.pop(resource,None)
                    if r['request_id'] not in self.retired_candidate_ids:self.retired_candidates.append(r['request_id']);self.retired_candidate_ids.add(r['request_id'])
    def drain(self):
        for key,envelope in drain_services(self.services):
            result=envelope['result']
            if result.get('error'):raise ValueError(result)
            if result['graph_generation']!=self.maps[key]['generation']:raise ValueError('worker graph generation')
            for answer in result['results']:
                r=self.requests[answer['request_id']]
                binding=self.attempts.get(result['batch_id'])
                if binding!=(answer['request_id'],answer['input_revision']):raise ValueError('worker attempt/revision identity')
                if r['batch']!=result['batch_id'] or r['input_revision']!=answer['input_revision']:
                    self.counts['stale_reply']+=1;continue
                r['reply']=answer;r['received']=envelope['received'];self.counts['replies']+=1
                if not r.get('handled'):self.reply_ids.add(r['request_id'])
            batch_id=result['batch_id']
            self.attempts.pop(batch_id,None)
            submitted_ns=self.submitted_ns.pop(batch_id,None)
            received_ns=envelope.get('received',{}).get('host_ns')
            if (isinstance(submitted_ns,int) and isinstance(received_ns,int)
                    and not isinstance(received_ns,bool) and received_ns>=submitted_ns):
                self.timing.add('hostSubmitToReply',(received_ns-submitted_ns)/1000)
            host_wall_ms=result.get('host_wall_ms')
            if isinstance(host_wall_ms,(int,float)) and not isinstance(host_wall_ms,bool):
                self.timing.add('workerBatchWall',host_wall_ms*1000)

def process_events(tracker,events,timing_identity):
    observe_advance_events(tracker,events,timing_identity)
    tracker.process(events)


def phase(metadata,reader,seconds,out,maps=None,services=None,native_fallbacks=None):
    preparation=maps is None and services is None and RESIDENT_CONFIG is None
    out.mkdir(parents=True,exist_ok=True);maps=maps or {};services=services or {}
    pid,ticks,module=metadata['pid'],reader.creation_ticks,metadata['aidll_base']
    save(out/'METADATA.json',metadata);save(out/'CLOCK.json',observe.helper.probe_clock())
    allowlist=sorted({(m['entry']['tree'],key[0],selector) for key,m in maps.items() for selector in m.get('runtime_selectors',[key[1]])})
    if len(allowlist)>8:raise ValueError('pending map allowlist capacity')
    a=bridge_support.allocate_with_receipt(observe,pid,ticks,payload.SIZE,module,out,save);base=a['allocation_base'];child=None
    try:
        save(out/'ALLOCATED.json',a)
        binary=out/'payload.bin';image=bytearray(payload.build(base,module))
        if allowlist:
            struct.pack_into('<2I',image,0x60,1,len(allowlist))
            for i,entry in enumerate(allowlist):struct.pack_into('<3I',image,0x68+12*i,*entry)
        binary.write_bytes(image);save(out/'ASYNC_POLICY.json',dict(enabled=bool(allowlist),allowlist=allowlist,game_thread_wait=False,timeout_native_fallback=False))
        save(out/'IDENTITY.json',dict(variant=payload.VARIANT,execution_identity=EXECUTION_IDENTITY,
            scope='Actual joint engine identity; baseline helper HERE is not the executing component identity.'))
        common=(pid,ticks,module,base,payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,
            payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,out)
        command=capture_command(observe.NATIVE,common,seconds,RESIDENT_CONFIG,PUBLISHER_IDENTITY)
        child=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,
            creationflags=subprocess.CREATE_NO_WINDOW)
    except BaseException as primary:
        if preparation:
            bridge_support.cleanup_preparation(observe,pid,ticks,base,child,out,save,primary)
        else:
            try:bridge_support.release_uninstalled_reservation(observe,pid,ticks,base,child,out,save)
            except (OSError,ValueError,RuntimeError) as cleanup:
                bridge_support.save_diagnostic(save,out/'RESERVATION_CLEANUP_ERROR.json',dict(error=str(cleanup)),primary)
        raise
    tracker=None
    evidence=Evidence(out)
    state={};connection=None;pending={};proofs=deque(maxlen=retention.OUTPUT_WINDOW);published=deque(maxlen=retention.OUTPUT_WINDOW);publish_rejections=deque(maxlen=retention.OUTPUT_WINDOW);nextcookie=1;error=None;closed=False;abort_reason=None
    online = ClusterCounters()
    try:
        tracker=Tracker(reader,maps,services,base,native_fallbacks);tracker.start_history(out)
        tracker.controller_timing=ControllerTiming('cluster')
        timing_identity=initialize_advance_timing(tracker,a,'cluster')
        start=time.monotonic();last=start
        idle_poll=IdlePoll()
        while child.poll() is None:
            if closed:time.sleep(.001);continue
            tracker.controller_timing.begin_poll()
            h=reader.read(base,0xDC)
            if h[:8]!=b'BF2HSP01' or struct.unpack_from('<I',h,28)[0]==0:
                tracker.controller_timing.end_poll();time.sleep(.001);continue
            if connection is None:connection=Connection(a,out)
            tracker.controller_timing.mark('stop_check')
            events=realtime_reader.drain(reader,base,state);process_events(tracker,events,timing_identity)
            tracker.controller_timing.mark('ring_dispatch')
            replies_before=tracker.counts['replies'];tracker.drain()
            tracker.controller_timing.mark('replies')
            received_reply=tracker.counts['replies']!=replies_before
            if SESSION_GUARD is not None:
                SESSION_GUARD.check(tracker,published=published,proofs=proofs)
            else:tracker.new_request_ids.clear()
            stopping=bool(struct.unpack_from('<I',h,0x4C)[0])
            if not stopping and abort_reason is None and struct.unpack_from('<I',h,0xD8)[0]:
                abort_reason='held request identity changed at native advance';connection.call(4)
            if not stopping and abort_reason is None and struct.unpack_from('<I',h,40)[0]:
                abort_reason='native FP snapshot unavailable';connection.call(4)
            if not stopping and abort_reason is None:
                rejected=next((r for r in tracker.requests.values() if r.get('async_held') and r.get('not_dispatched') and not r.get('retired')),None)
                if rejected is not None:
                    abort_reason=f'held request {rejected["request_id"]} not dispatched: {rejected["not_dispatched"]}';connection.call(4)
            tracker.controller_timing.mark('housekeeping')
            ready=[]
            headers=reader.slot_headers(base) if len(pending)>=3 else None
            if len(pending)>=3 and headers is None:raise RuntimeError('cluster pool slot read failed before publisher acknowledgement')
            for slot,entry in list(pending.items()):
                if headers is None:
                    raw=reader.read(base+payload.SLOTS+slot*mailbox.SIZE,8);status,cookie=struct.unpack('<2I',raw)
                else:status,cookie=headers[slot]
                if cookie!=entry['cookie']:raise ValueError('native slot cookie changed')
                if status in (4,5):ready.append((slot,entry))
                elif (entry.get('native_return_packet') is not None and not stopping and abort_reason is None
                        and time.monotonic_ns()-entry['return_started_ns']>=RETURN_WAIT_NS):
                    abort_reason=f'held request {entry["rid"]}: native return acknowledgement timed out';connection.call(4)
            if ready:
                error=None
                try:responses=connection.call_many([dict(op=2,slot=slot,cookie=e['cookie']) for slot,e in ready],raise_on_error=False)
                except BaseException as exc:responses=getattr(exc,'responses',());error=exc
                # All acknowledged slots are already recycled. Save every
                # returned proof before checking any one consumer contract.
                for (slot,entry),response in zip(ready,responses):
                    if VALIDATION_DEBUG and response.get('ok'):
                        (out/f'proof-{entry["cookie"]}.bin').write_bytes(response['proof']) if 'proof' in response else (out/f'receipt-{entry["cookie"]}.bin').write_bytes(response['receipt'])
                stopping=stopping or bool(struct.unpack('<I',reader.read(base+0x4c,4))[0])
                for (slot,entry),response in zip(ready,responses):
                    if not response.get('ok'):
                        if error is None:error=RuntimeError('cluster harvest rejected: '+str(response))
                        continue
                    if 'receipt' in response:
                        receipt=product_receipts.parse(response['receipt'],variant=payload.VARIANT,slot=slot,cookie=entry['cookie'],nonce=connection.view.nonce)
                        d=product_receipts.cluster(receipt,entry,mailbox)
                    else:
                        proof=response['proof']
                        d=(mailbox.verify_return_header(proof[:256],entry['native_return_packet'])
                            if entry.get('native_return_packet') is not None else mailbox.verify(proof,entry['answer']))
                    evidence.record(slot,entry['cookie'],entry['rid'],entry.get('evidence_packet'),response.get('proof',response.get('receipt')),None if d['state']==4 or d.get('native_returned') else 'owner rejection')
                    online.proof(d)
                    proof_row=dict(request_id=entry['rid'],slot=slot,**d);tracker.record('proofs',proof_row);proofs.append(proof_row);del pending[slot]
                    if d.get('native_returned'):
                        tracker.requests[entry['rid']]['native_returned']=dict(cookie=entry['cookie'],duplicate=d['native_return_duplicate'])
                        tracker.counts['native_returned']+=int(d['native_return_accepted'])
                    elif d['state']==5 and not tracker.requests[entry['rid']].get('retired') and not stopping and abort_reason is None:
                        if d['reject_reason'] in (20,21):
                            tracker.refresh(tracker.requests[entry['rid']],d)
                        else:abort_reason=f'held request {entry["rid"]}: native adoption validation rejected ({d["reject_reason"]})'
                if error is not None:raise error
                if len(responses)!=len(ready):raise RuntimeError('cluster harvest response count')
                if abort_reason is not None and not stopping:connection.call(4)
            tracker.controller_timing.mark('harvest')
            if stopping:
                if struct.unpack_from('<I',h,0x50)[0] and not closed:
                    # Owner has disabled logging and fenced all previous writers.
                    for _ in range(2):process_events(tracker,realtime_reader.drain(reader,base,state),timing_identity)
                    state['final_drained_before_done']=True;connection.finish();closed=True
            elif maps and abort_reason is None:
                free=[i for i in range(payload.SLOT_COUNT) if i not in pending]
                planned=[]
                # Native request IDs strictly increase, so sorted ready IDs
                # preserve request insertion order without scanning history.
                for rid in (sorted(tracker.reply_ids) if free else ()):
                    if not free:break
                    r=tracker.requests[rid]
                    r['handled']=True;tracker.reply_ids.remove(rid);answer=r['reply']
                    if r.get('retired') or tracker.active.get(r['resource']) is not r:tracker.counts['late_reply']+=1;continue
                    if not r.get('async_held'):
                        tracker.counts['not_held_reply']+=1;continue
                    successful=answer['status']=='found' and 2<=len(answer['nodes'])<=payload.MAX_NODES
                    terminal=(answer['status']=='disabled_goal' and r['start']!=r['goal']
                        and r['enabled_overlay'][r['goal']]==0 and not answer['nodes'])
                    cut_terminal=(answer['status']=='unreachable_cut' and r['start']!=r['goal'] and not answer['nodes'])
                    native_return=mailbox.native_return.eligible(answer)
                    if not successful and not terminal and not cut_terminal and not native_return:
                        tracker.counts['unsupported_result']+=1;abort_reason=f'held request {rid}: unsupported worker result {answer["status"]}'
                        connection.call(4);break
                    slot=free.pop(0);cookie=nextcookie;nextcookie+=1
                    try:packet=mailbox.pack(r,answer,maps[r['graph'],r['selector']&65535],reader,base,slot,cookie)
                    except (ValueError,OSError,RuntimeError) as exc:
                        r['not_published']=str(exc);tracker.counts['packet_rejected']+=1;abort_reason=f'held request {rid}: {exc}';connection.call(4);break
                    # Every attempted packet survives an uncertain reply. Only
                    # fully known, rejected operations are removed below.
                    if VALIDATION_DEBUG:(out/f'packet-{cookie}.bin').write_bytes(packet)
                    planned.append(dict(rid=rid,slot=slot,cookie=cookie,answer=answer,packet=packet,native_return=native_return))
                if planned and abort_reason is None:
                    error=None
                    ops=[dict(op=1,slot=p['slot'],cookie=p['cookie'],packet=p['packet'],allow_stop_rejection=True) for p in planned]
                    try:responses=connection.call_many(ops,raise_on_error=False)
                    except BaseException as exc:responses=getattr(exc,'responses',());error=exc
                    rejected=[]
                    for item,response in zip(planned,responses):
                        slot,cookie,rid=item['slot'],item['cookie'],item['rid']
                        if not response.get('ok'):
                            rejection=dict(request_id=rid,response=response);tracker.record('rejections',rejection);publish_rejections.append(rejection)
                            stopped=(response.get('state_changed') is False and response.get('state_before')==0
                                and response.get('state_after')==0 and response.get('error')==
                                'publishing is disabled/stopping or publisher lifetime is not pinned')
                            if not stopped and error is None:error=RuntimeError('cluster publish rejected: '+str(response))
                            rejected.append(item);continue
                        pending[slot]=dict(evidence_packet=item['packet'],rid=rid,cookie=cookie,answer=item['answer'],stable_header=item['packet'][4:0x48],cut_descriptor=item['packet'][0xC400:0xC440],
                            native_return_packet=item['packet'] if item['native_return'] else None,
                            return_started_ns=time.monotonic_ns() if item['native_return'] else None)
                        online.published(slot)
                        publication=dict(request_id=rid,slot=slot,cookie=cookie,publish_batch_size=len(planned));tracker.record('publications',publication);published.append(publication)
                    if error is not None:raise error
                    if len(responses)!=len(planned):raise RuntimeError('cluster publish response count')
                    if VALIDATION_DEBUG:
                        for item in rejected:(out/f'packet-{item["cookie"]}.bin').unlink()
                elif planned:
                    # A deterministic local pack/semantic failure stopped the
                    # stage before submitting its accumulated operations.
                    if VALIDATION_DEBUG:
                        for item in planned:(out/f'packet-{item["cookie"]}.bin').unlink()
            tracker.controller_timing.mark('prepare_publish')
            if TELEMETRY is not None:
                TELEMETRY.emit_due(lambda: online.sample(tracker,reader,connection,services,pending,state))
            if time.monotonic()-last>=10:
                successful_adoptions=online.counts['successAdopted']
                terminal_adoptions=online.counts['terminalAdopted']
                print(f"cluster：已派发{tracker.counts['dispatched']}，回复{tracker.counts['replies']}，发布{online.counts['published']}，成功采用{successful_adoptions}，有限失败终态{terminal_adoptions}。",flush=True);last=time.monotonic()
            tracker.controller_timing.mark('monitor')
            tracker.compact(pending)
            tracker.controller_timing.mark('housekeeping')
            delay=idle_poll.delay(active=bool(events) or received_reply or
                has_work(tracker,services,pending=pending,state=state),
                stopping=stopping or abort_reason is not None or closed)
            tracker.controller_timing.mark('idle_decision')
            tracker.controller_timing.end_poll()
            time.sleep(delay)
        stdout,stderr=child.communicate(timeout=2);(out/'native.stdout.txt').write_text(stdout);(out/'native.stderr.txt').write_text(stderr)
        cap=read(out/'CAPTURE.json')
        if child.returncode or not cap['restored'] or not cap['freed']:raise RuntimeError(f'cluster恢复/释放未确认：{out}')
        for service in services.values():service.finish()
        tracker.drain()
        if not state.get('final_drained_before_done'):raise RuntimeError('cluster final ring drain not confirmed')
        for slot,entry in list(pending.items()):
            if VALIDATION_DEBUG:
                raw=(out/'SLOTS.bin').read_bytes()[slot*mailbox.SIZE:(slot+1)*mailbox.SIZE];d=mailbox.decode(raw)
                if d['state'] in (4,5) and entry.get('native_return_packet') is not None:
                    d=mailbox.verify_return_header(raw[:256],entry['native_return_packet'])
            else:
                raw=(out/'RECEIPTS.bin').read_bytes()[slot*1024:(slot+1)*1024]
                slot_state=product_receipts.word(raw,32)
                if slot_state==2:continue
                receipt=product_receipts.parse(raw,variant=payload.VARIANT,slot=slot,cookie=entry['cookie'],nonce=a['mapping_nonce'])
                d=product_receipts.cluster(receipt,entry,mailbox)
            if d['state'] in (4,5):
                if VALIDATION_DEBUG and entry.get('native_return_packet') is None:mailbox.verify(raw,entry['answer'])
                online.proof(d)
                proof_row=dict(request_id=entry['rid'],slot=slot,**d);tracker.record('proofs',proof_row);proofs.append(proof_row)
                evidence.record(slot,entry['cookie'],entry['rid'],entry.get('evidence_packet'),raw,None if d['state']==4 or d.get('native_returned') else 'owner rejection')
                if VALIDATION_DEBUG:(out/(('proof-' if VALIDATION_DEBUG else 'receipt-')+str(entry['cookie'])+'.bin')).write_bytes(raw)
                del pending[slot]
            elif d['state']!=2:raise ValueError('unsafe final cluster slot')
        for site in payload.SITES.values():
            if reader.read(module+site['rva'],len(site['original']))!=bridge_support.expected_window(site['rva']):raise ValueError('cluster static bridge readback failed')
        raw=(out/'events.bin').read_bytes() if VALIDATION_DEBUG else b''
        byseq={e['sequence']:e for e in tracker.events};overlap=0
        header=(out/'header.bin').read_bytes()
        if struct.unpack_from('<I',header,40)[0]:raise RuntimeError('cluster FP snapshot was unavailable at a hook')
        for words in struct.iter_unpack('<32I',raw):
            e=byseq[words[0]]
            assert words[16]==words[0]+1 and all(words[k]==words[k+16] for k in (1,2,3,4,5,7))
            assert (words[1],words[4],words[7],words[2]+(words[3]<<32),words[22])==(e['kind'],e['tid'],e['rva'],e['tsc'],e['aux'])
            assert list(words[8:16]+words[24:32])==[e[f'w{k}'] for k in range(16)];overlap+=1
        assert not state.get('missed')
        hz=read(out/'CLOCK.json')['estimated_tsc_hz'];latencies=[];active_timing={};pending_returns=0
        for e in tracker.events:
            if e['kind']==2 and e['w13']:active_timing[e['w0']]=e
            elif e['kind']==4 and e['w0'] in active_timing and e['w1']==1:pending_returns+=1
            elif e['kind']==5 and e['w0'] in active_timing:
                ready=active_timing.pop(e['w0'])
                if e['aux']==ready['aux'] and e['tsc']>=ready['tsc']:latencies.append((e['tsc']-ready['tsc'])*1e6/hz)
            elif e['kind']==7:active_timing.pop(e['w0'],None)
        latency=dict(count=len(latencies),median_us=statistics.median(latencies) if latencies else None,max_us=max(latencies) if latencies else None,
            scope='Recent bounded event window only; includes pending, hooks and scheduling, not pure CPU or native timer units.')
        close_advance_timing(tracker)
        tracker.compact(pending)
        summary=dict(passed=abort_reason is None,pending_return_events=pending_returns,held_ready_to_output=latency,abort_reason=abort_reason,async_policy=read(out/'ASYNC_POLICY.json'),held_requests=tracker.counts['held_requests'],hold_ready_count=struct.unpack_from('<I',header,0xD0)[0],hold_advance_skips=struct.unpack_from('<I',header,0xD4)[0],capture=cap,requests_seen=tracker.total_requests,retained_requests=len(tracker.requests),counters=dict(tracker.counts),timingUs=tracker.timing.snapshot(),published=online.counts['published'],
            advanceTiming=advance_sample(tracker),
            adopted=online.counts['successAdopted'],output_verified=online.counts['successOutput'] if VALIDATION_DEBUG else 0,consume_witnessed=online.counts['successOutput'],full_output_audit=VALIDATION_DEBUG,released=online.counts['successReleased'],
            terminal_adopted=online.counts['terminalAdopted'],terminal_released=online.counts['terminalReleased'],
            terminal_consumed=online.counts['terminalConsumed'],
            native_returned=online.counts['nativeFallbackReturned'],native_return_duplicates=online.counts['nativeReturnDuplicates'],
            terminal_types={str(kind):dict(adopted=online.terminal_types[kind]['adopted'],
                consumed=online.terminal_types[kind]['consumed'],released=online.terminal_types[kind]['released']) for kind in (1,2)},
            adopted_nodes=online.counts['successfulNodes'],rejection_reasons=dict(online.rejections),
            live_events=tracker.total_events,retained_events=len(tracker.events),raw_overlap_identical=overlap,reader_state=state,restore_free_readback=True,fxsave_unavailable=0,
            scope='Asynchronous successful paths, owner-validated failure terminals, and exact per-request native return for uncertified disconnected results. No busy wait or timeout native fallback; not native schedule/FPS equivalence.')
        summary['controllerStages']=tracker.controller_timing.snapshot()
        tracker.finish_history();save(out/'SUMMARY.json',summary)
        if TELEMETRY is not None:
            TELEMETRY.emit_due(lambda: online.sample(tracker,reader,connection,services,pending,state,cleanup=True),force=True)
        return tracker,summary
    except BaseException as exc:
        if tracker is not None and hasattr(tracker,'controller_timing'):tracker.controller_timing.end_poll()
        error=exc
        for sample_slot,sample_entry in pending.items():evidence.record(sample_slot,sample_entry['cookie'],sample_entry['rid'],sample_entry.get('evidence_packet'),error=exc)
        for (sample_slot,sample_entry),sample_response in zip(locals().get('ready',()),locals().get('responses',())):
            evidence.record(sample_slot,sample_entry['cookie'],sample_entry['rid'],sample_entry.get('evidence_packet'),sample_response.get('proof',sample_response.get('receipt')),exc)
        bridge_support.save_diagnostic(save,out/'ERROR.json',
            dict(error=str(exc),type=type(exc).__name__,traceback=traceback.format_exc()),exc)
        if tracker is not None:
            try:tracker.finish_history()
            except Exception as history_error:bridge_support.save_diagnostic(save,out/'HISTORY_EXPORT_ERROR.json',dict(error=str(history_error)),exc)
            bridge_support.save_diagnostic(save,out/'TRACKER_COUNTERS.json',dict(tracker.counts,total_requests=tracker.total_requests,total_events=tracker.total_events,retained_requests=len(tracker.requests),retained_events=len(tracker.events)),exc)
        # Independent stop channel: a broken/absent publisher cannot consume its reply.
        try:observe.invoke('--request-stop',pid,ticks,base)
        except Exception as cleanup:bridge_support.save_diagnostic(save,out/'STOP_ERROR.json',dict(error=str(cleanup)),exc)
        raise
    finally:
        if tracker is not None and hasattr(tracker,'controller_timing'):tracker.controller_timing.end_poll()
        try:evidence.close()
        except OSError as diagnostic:bridge_support.save_diagnostic(save,out/'MONITOR_WRITE_ERROR.json',dict(error=str(diagnostic)),error)
        cleanup_error=None
        if connection is not None and not connection.closed:
            try:
                if connection.broken:raise RuntimeError('publisher response stream uncertain')
                connection.finish()
            except Exception as cleanup:
                cleanup_error=str(cleanup)
                try:connection.abort_transport()
                except Exception as shutdown:cleanup_error+='; transport termination: '+str(shutdown)
        if not preparation and error is not None and (connection is None or cleanup_error):
            try:observe.invoke('--publisher-done',pid,ticks,base)
            except Exception as cleanup:cleanup_error=(cleanup_error or '')+'; standalone DONE: '+str(cleanup)
        if cleanup_error:bridge_support.save_diagnostic(save,out/'CLEANUP_ERROR.json',dict(error=cleanup_error),error)
        if preparation and error is not None:
            bridge_support.cleanup_preparation(observe,pid,ticks,base,child,out,save,error)
        elif child.poll() is None:
            try:child.communicate(timeout=45 if RESIDENT_CONFIG and RESIDENT_CONFIG.get('resident') else min(seconds+15,55))
            except subprocess.TimeoutExpired:print(f'恢复未确认，请退出BF2：{out}',flush=True)
        if error is not None and child.poll() is not None:
            # Preserve actual child return separately from native cleanup proof.
            error.native_process_returned=True
            error.native_process_exit_code=child.returncode
        if error is not None and (out/'CAPTURE.json').exists():
            try:
                final=read(out/'CAPTURE.json')
                bridge_support.save_diagnostic(save,out/'ERROR_CLEANUP.json',dict(restored=final['restored'],freed=final['freed'],capture=final),error)
            except (OSError,ValueError,KeyError) as read_error:error.diagnostic_write_error=str(read_error)
        elif not preparation and error is not None and child.poll() is not None:
            try:
                bridge_support.release_uninstalled_reservation(observe,pid,ticks,base,child,out,save)
            except (OSError,ValueError,RuntimeError) as cleanup:
                bridge_support.save_diagnostic(save,out/'RESERVATION_CLEANUP_ERROR.json',dict(error=str(cleanup)),error)


def snapshot(pid,ticks,specs,out):
    out.mkdir(parents=True,exist_ok=True);spec=out/'spec.bin'
    spec.write_bytes(struct.pack('<8sI',b'BF2CLSS1',len(specs))+b''.join(struct.pack('<8I',*s) for s in specs))
    p=subprocess.run([str(HERE/'snapshot.exe'),'--snapshot',str(pid),str(ticks),str(spec),str(out)],capture_output=True,text=True)
    (out/'snapshot.stdout.txt').write_text(p.stdout);(out/'snapshot.stderr.txt').write_text(p.stderr)
    if p.returncode:raise RuntimeError(f'cluster snapshot failed: {p.stderr}')
    return read(out/'SNAPSHOT.json')

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--pid',type=int);parser.add_argument('--seconds',type=float,default=30);parser.add_argument('--delay',type=float,default=8);parser.add_argument('--threads',type=int,default=4);args=parser.parse_args()
    if not 1<=args.seconds<=120 or not 0<=args.delay<=30 or not 1<=args.threads<=4:raise ValueError('cluster duration/thread bounds')
    observe.require_validation()
    out=ROOT/'temp/runs/ai-cluster-pending-20261023'/str(time.time_ns());out.mkdir(parents=True);print(f'Results: {out}',flush=True)
    services={}
    try:
        metadata=observe.helper.discover(args.pid)
        with observe.helper.ProcessReader(metadata['pid'],metadata['process_started_utc']) as reader:
            identity,_=observe.identity_gate.attach(metadata,reader,observe.helper.runtime_gate);save(out/'EXPECTATION.json',dict(identity=identity,candidate_identity=observe.identity()))
            print(f'{args.delay:g}秒后准备cluster图，随后正式{args.seconds:g}秒；请保持BOT活动、未暂停。',flush=True);time.sleep(args.delay)
            prep,_=phase(metadata,reader,8,out/'preparation');specs={}
            for r in prep.requests.values():
                if 'ready_event' not in r:continue
                e=r['ready_event'];specs[r['graph'],r['selector']&65535]=(r['tree'],r['graph'],r['selector']&65535,e['w2'],e['w3'],e['w4'],e['w5'],0)
            if not specs:raise RuntimeError('准备期间没有cluster请求；入口已恢复，尚未正式采集。')
            snap=snapshot(metadata['pid'],reader.creation_ticks,list(specs.values()),out/'before');maps=prepare_graphs(out/'before',snap);clock=Clock()
            for key,m in maps.items():m['runtime_selectors']=sorted({r['selector'] for r in prep.requests.values() if (r['graph'],r['selector']&65535)==key and r.get('ready_event')})
            for key,m in maps.items():services[key]=Service(HERE/'worker.exe',m['graph_file'],max(1,args.threads//len(maps)),m['generation'],clock)
            for key,service in services.items():
                if not service.ready_value.get('ready') or service.ready_value['graph_generation']!=maps[key]['generation']:raise ValueError('cluster worker READY mismatch')
            print(f'已准备{len(maps)}份owned cluster图；现在正式采集{args.seconds:g}秒。',flush=True)
            tracker,summary=phase(metadata,reader,args.seconds,out/'formal',maps,services)
            save(out/'SUMMARY.json',summary)
            if not summary['passed']:raise RuntimeError('本次异步实验已主动结束并恢复：'+str(summary['abort_reason']))
            print(f"完成：cluster外部采用{summary['adopted']}条，原生输出已核{summary['output_verified']}条。",flush=True)
    finally:
        for s in services.values():s.finish()
        print(f'Results: {out}',flush=True)

if __name__=='__main__':main()
