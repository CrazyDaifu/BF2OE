"""Cluster asynchronous pending policy; no game-thread wait or timeout fallback."""
from pathlib import Path
from collections import Counter
import argparse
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
from connection import Connection
from service import Clock,Service
from runtime_telemetry import ClusterCounters
from session_mode import capture_command

TELEMETRY = None
RESIDENT_CONFIG = None
PUBLISHER_IDENTITY = None
SESSION_GUARD = None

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
    def __init__(self,reader,maps,services,allocation):
        self.reader=reader;self.maps=maps;self.services=services;self.allocation=allocation
        self.requests={};self.active={};self.events=[];self.batch=0;self.counts=Counter();self.attempts={}
    def submit(self,r,*,retry=False):
        snapshot=overlay.read(self.reader,self.allocation,r)
        revision=snapshot['input_revision']
        if retry and revision<=r['input_revision']:
            raise ValueError('retry requires a newer owner-owned enabled revision')
        if retry and snapshot['enabled_overlay']==r['enabled_overlay']:
            raise ValueError('retry requires changed enabled truth values; no redundant redispatch')
        self.batch+=1;r['batch']=self.batch;r['input_revision']=revision
        r['enabled_overlay']=snapshot['enabled_overlay'];r['overlay_identity']=snapshot['identity']
        r.pop('reply',None);r.pop('handled',None)
        key=(r['graph'],r['selector']&65535)
        if not self.services[key].submit(self.batch,[r]):
            r['not_dispatched']='worker_queue_full';return False
        self.attempts[self.batch]=(r['request_id'],revision)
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
        r.setdefault('refresh_events',[]).append(dict(reason=proof['reject_reason'],cookie=proof['cookie'],
            previous_revision=prior,input_revision=r['input_revision']))
    def process(self,events):
        events=[{k:v for k,v in e.items() if k!='raw'} for e in events]
        self.events.extend(events)
        for e in events:
            kind=e['kind'];resource=e['w0'];rid=e['sequence_extended']
            if kind==1:
                r=dict(request_id=rid,generation=rid,resource=resource,tid=e['tid'],owner=e['w1'],manager=e['w2'],graph=e['w3'],
                    start=e['w4'],goal=e['w5'],xyz_bits=[e[f'w{x}'] for x in range(6,12)],tree=e['w12'],selector=e['w14'],input_event=e)
                self.requests[rid]=r;self.active[resource]=r
            elif kind==2:
                r=self.active.get(resource)
                if r is None:continue
                r.update(ready_sequence=rid,start_pointer=e['w11'],goal_pointer=e['w12'],ready_event=e,async_held=bool(e['w13']))
                if r['graph']!=e['w1'] or r['selector']!=e['w10']:r['not_dispatched']='ready_changed';continue
                key=(r['graph'],r['selector']&65535);m=self.maps.get(key)
                if m is None:r['not_dispatched']='unprepared_graph';continue
                entry=m['entry']
                if (e['w2'],e['w3'],e['w4'],e['w5'],e['w8'],e['w9'])!=(entry['counts']['clusters'],entry['pointers']['clusters'],entry['counts']['portals'],entry['pointers']['portals'],entry['counts']['weights'],entry['pointers']['weights']):
                    r['not_dispatched']='descriptor_changed';continue
                if not r.get('async_held'):r['not_dispatched']='native_scope';continue
                r['max_iterations'],r['max_depth']=struct.unpack('<2I',self.reader.read(resource+8,8))
                self.submit(r)
            elif kind==7:
                r=self.active.get(resource)
                if r is not None and r['owner']==e['w10']:r['retired']=True;self.active.pop(resource,None)
    def drain(self):
        for key,service in self.services.items():
            for envelope in service.drain():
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

def phase(metadata,reader,seconds,out,maps=None,services=None):
    out.mkdir(parents=True,exist_ok=True);maps=maps or {};services=services or {}
    pid,ticks,module=metadata['pid'],reader.creation_ticks,metadata['aidll_base']
    save(out/'METADATA.json',metadata);save(out/'CLOCK.json',observe.helper.probe_clock())
    allowlist=sorted({(m['entry']['tree'],key[0],selector) for key,m in maps.items() for selector in m.get('runtime_selectors',[key[1]])})
    if len(allowlist)>8:raise ValueError('pending map allowlist capacity')
    a=observe.invoke('--allocate',pid,ticks,payload.SIZE,module);save(out/'ALLOCATED.json',a);base=a['allocation_base']
    try:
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
    except BaseException:
        observe.invoke('--free',pid,ticks,base)
        raise
    tracker=Tracker(reader,maps,services,base);state={};connection=None;pending={};proofs=[];published=[];publish_rejections=[];nextcookie=1;error=None;closed=False;abort_reason=None
    online = ClusterCounters()
    try:
        start=time.monotonic();last=start
        while child.poll() is None:
            if closed:time.sleep(.001);continue
            h=reader.read(base,0xDC)
            if h[:8]!=b'BF2HSP01' or struct.unpack_from('<I',h,28)[0]==0:time.sleep(.001);continue
            if connection is None:connection=Connection(a,out)
            events=realtime_reader.drain(reader,base,state);tracker.process(events);tracker.drain()
            if SESSION_GUARD is not None:
                SESSION_GUARD.check(tracker,published=published,proofs=proofs)
            stopping=bool(struct.unpack_from('<I',h,0x4C)[0])
            if not stopping and abort_reason is None and struct.unpack_from('<I',h,0xD8)[0]:
                abort_reason='held request identity changed at native advance';connection.call(4)
            if not stopping and abort_reason is None and struct.unpack_from('<I',h,40)[0]:
                abort_reason='native FP snapshot unavailable';connection.call(4)
            if not stopping and abort_reason is None:
                rejected=next((r for r in tracker.requests.values() if r.get('async_held') and r.get('not_dispatched') and not r.get('retired')),None)
                if rejected is not None:
                    abort_reason=f'held request {rejected["request_id"]} not dispatched: {rejected["not_dispatched"]}';connection.call(4)
            ready=[]
            for slot,entry in list(pending.items()):
                raw=reader.read(base+payload.SLOTS+slot*mailbox.SIZE,8);status,cookie=struct.unpack('<2I',raw)
                if cookie!=entry['cookie']:raise ValueError('native slot cookie changed')
                if status in (4,5):ready.append((slot,entry))
            if ready:
                error=None
                try:responses=connection.call_many([dict(op=2,slot=slot,cookie=e['cookie']) for slot,e in ready],raise_on_error=False)
                except BaseException as exc:responses=getattr(exc,'responses',());error=exc
                # All acknowledged slots are already recycled. Save every
                # returned proof before checking any one consumer contract.
                for (slot,entry),response in zip(ready,responses):
                    if response.get('ok'):
                        (out/f'proof-{entry["cookie"]}.bin').write_bytes(response['proof'])
                stopping=stopping or bool(struct.unpack('<I',reader.read(base+0x4c,4))[0])
                for (slot,entry),response in zip(ready,responses):
                    if not response.get('ok'):
                        if error is None:error=RuntimeError('cluster harvest rejected: '+str(response))
                        continue
                    proof=response['proof'];d=mailbox.verify(proof,entry['answer'])
                    online.proof(d)
                    proofs.append(dict(request_id=entry['rid'],slot=slot,**d));del pending[slot]
                    if d['state']==5 and not tracker.requests[entry['rid']].get('retired') and not stopping and abort_reason is None:
                        if d['reject_reason'] in (20,21):
                            tracker.refresh(tracker.requests[entry['rid']],d)
                        else:abort_reason=f'held request {entry["rid"]}: native adoption validation rejected ({d["reject_reason"]})'
                if error is not None:raise error
                if len(responses)!=len(ready):raise RuntimeError('cluster harvest response count')
                if abort_reason is not None and not stopping:connection.call(4)
            if stopping:
                if struct.unpack_from('<I',h,0x50)[0] and not closed:
                    # Owner has disabled logging and fenced all previous writers.
                    for _ in range(2):tracker.process(realtime_reader.drain(reader,base,state))
                    state['final_drained_before_done']=True;connection.finish();closed=True
            elif maps and abort_reason is None:
                free=[i for i in range(payload.SLOT_COUNT) if i not in pending]
                planned=[]
                for rid,r in tracker.requests.items():
                    if not free:break
                    if 'reply' not in r or r.get('handled'):continue
                    r['handled']=True;answer=r['reply']
                    if r.get('retired') or tracker.active.get(r['resource']) is not r:tracker.counts['late_reply']+=1;continue
                    if not r.get('async_held'):
                        tracker.counts['not_held_reply']+=1;continue
                    successful=answer['status']=='found' and 2<=len(answer['nodes'])<=payload.MAX_NODES
                    terminal=(answer['status']=='disabled_goal' and r['start']!=r['goal']
                        and r['enabled_overlay'][r['goal']]==0 and not answer['nodes'])
                    cut_terminal=(answer['status']=='unreachable_cut' and r['start']!=r['goal'] and not answer['nodes'])
                    if not successful and not terminal and not cut_terminal:
                        tracker.counts['unsupported_result']+=1;abort_reason=f'held request {rid}: unsupported worker result {answer["status"]}'
                        connection.call(4);break
                    slot=free.pop(0);cookie=nextcookie;nextcookie+=1
                    try:packet=mailbox.pack(r,answer,maps[r['graph'],r['selector']&65535],reader,base,slot,cookie)
                    except (ValueError,OSError,RuntimeError) as exc:
                        r['not_published']=str(exc);tracker.counts['packet_rejected']+=1;abort_reason=f'held request {rid}: {exc}';connection.call(4);break
                    # Every attempted packet survives an uncertain reply. Only
                    # fully known, rejected operations are removed below.
                    (out/f'packet-{cookie}.bin').write_bytes(packet)
                    planned.append(dict(rid=rid,slot=slot,cookie=cookie,answer=answer,packet=packet))
                if planned and abort_reason is None:
                    error=None
                    ops=[dict(op=1,slot=p['slot'],cookie=p['cookie'],packet=p['packet'],allow_stop_rejection=True) for p in planned]
                    try:responses=connection.call_many(ops,raise_on_error=False)
                    except BaseException as exc:responses=getattr(exc,'responses',());error=exc
                    rejected=[]
                    for item,response in zip(planned,responses):
                        slot,cookie,rid=item['slot'],item['cookie'],item['rid']
                        if not response.get('ok'):
                            publish_rejections.append(dict(request_id=rid,response=response))
                            stopped=(response.get('state_changed') is False and response.get('state_before')==0
                                and response.get('state_after')==0 and response.get('error')==
                                'publishing is disabled/stopping or publisher lifetime is not pinned')
                            if not stopped and error is None:error=RuntimeError('cluster publish rejected: '+str(response))
                            rejected.append(item);continue
                        pending[slot]=dict(rid=rid,cookie=cookie,answer=item['answer'])
                        online.published(slot)
                        published.append(dict(request_id=rid,slot=slot,cookie=cookie,publish_batch_size=len(planned)))
                    if error is not None:raise error
                    if len(responses)!=len(planned):raise RuntimeError('cluster publish response count')
                    for item in rejected:(out/f'packet-{item["cookie"]}.bin').unlink()
                elif planned:
                    # A deterministic local pack/semantic failure stopped the
                    # stage before submitting its accumulated operations.
                    for item in planned:(out/f'packet-{item["cookie"]}.bin').unlink()
            if TELEMETRY is not None:
                TELEMETRY.emit_due(lambda: online.sample(tracker,reader,connection,services,pending,state))
            if time.monotonic()-last>=10:
                successful_adoptions=sum(p['adopted'] for p in proofs if p['result_kind']==0)
                terminal_adoptions=sum(p['adopted'] for p in proofs if p['result_kind'] in (1,2))
                print(f"cluster：已派发{tracker.counts['dispatched']}，回复{tracker.counts['replies']}，发布{len(published)}，成功采用{successful_adoptions}，有限失败终态{terminal_adoptions}。",flush=True);last=time.monotonic()
            time.sleep(.001)
        stdout,stderr=child.communicate(timeout=2);(out/'native.stdout.txt').write_text(stdout);(out/'native.stderr.txt').write_text(stderr)
        cap=read(out/'CAPTURE.json')
        if child.returncode or not cap['restored'] or not cap['freed']:raise RuntimeError(f'cluster恢复/释放未确认：{out}')
        for service in services.values():service.finish()
        tracker.drain()
        if not state.get('final_drained_before_done'):raise RuntimeError('cluster final ring drain not confirmed')
        for slot,entry in list(pending.items()):
            raw=(out/'SLOTS.bin').read_bytes()[slot*mailbox.SIZE:(slot+1)*mailbox.SIZE];d=mailbox.decode(raw)
            if d['state'] in (4,5):
                mailbox.verify(raw,entry['answer']);online.proof(d)
                proofs.append(dict(request_id=entry['rid'],slot=slot,**d));(out/f"proof-{entry['cookie']}.bin").write_bytes(raw)
                del pending[slot]
            elif d['state']!=2:raise ValueError('unsafe final cluster slot')
        for site in payload.SITES.values():
            if reader.read(module+site['rva'],len(site['original']))!=bridge_support.expected_window(site['rva']):raise ValueError('cluster static bridge readback failed')
        raw=(out/'events.bin').read_bytes();byseq={e['sequence']:e for e in tracker.events};overlap=0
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
            scope='Same-AUX ready-to-output elapsed including pending, hooks and scheduling; not pure CPU or native timer units.')
        successes=[p for p in proofs if p['result_kind']==0]
        terminals=[p for p in proofs if p['result_kind'] in (1,2)]
        summary=dict(passed=abort_reason is None,pending_return_events=pending_returns,held_ready_to_output=latency,abort_reason=abort_reason,async_policy=read(out/'ASYNC_POLICY.json'),held_requests=sum(bool(r.get('async_held')) for r in tracker.requests.values()),hold_ready_count=struct.unpack_from('<I',header,0xD0)[0],hold_advance_skips=struct.unpack_from('<I',header,0xD4)[0],capture=cap,requests_seen=len(tracker.requests),counters=dict(tracker.counts),published=len(published),
            adopted=sum(p['adopted'] for p in successes),output_verified=sum(p['consumed'] for p in successes),released=sum(p['released'] for p in successes),
            terminal_adopted=sum(p['adopted'] for p in terminals),terminal_released=sum(p['released'] for p in terminals),
            terminal_consumed=sum(p['terminal_consumed'] for p in terminals),
            terminal_types={str(kind):dict(adopted=sum(p['adopted'] for p in terminals if p['result_kind']==kind),
                consumed=sum(p['terminal_consumed'] for p in terminals if p['result_kind']==kind),
                released=sum(p['released'] for p in terminals if p['result_kind']==kind)) for kind in (1,2)},
            adopted_nodes=sum(p['node_count'] for p in proofs if p['adopted']),rejection_reasons=dict(Counter(p['reject_reason'] for p in proofs if not p['adopted'])),
            live_events=len(tracker.events),raw_overlap_identical=overlap,reader_state=state,restore_free_readback=True,fxsave_unavailable=0,
            scope='Asynchronous successful paths plus owner-validated disabled-goal or directed-closure fail-fast raw3. No busy wait or timeout native fallback. Not all failure states, native schedule equivalence, full-map epoch or FPS acceptance.')
        save(out/'STREAM_EVENTS.json',tracker.events);save(out/'REQUESTS.json',list(tracker.requests.values()));save(out/'PUBLICATIONS.json',published);save(out/'PUBLISH_REJECTIONS.json',publish_rejections);save(out/'PROOFS.json',proofs);save(out/'SUMMARY.json',summary)
        if TELEMETRY is not None:
            TELEMETRY.emit_due(lambda: online.sample(tracker,reader,connection,services,pending,state,cleanup=True),force=True)
        return tracker,summary
    except BaseException as exc:
        error=exc;save(out/'ERROR.json',dict(error=str(exc),type=type(exc).__name__))
        save(out/'REQUESTS.json',list(tracker.requests.values()))
        save(out/'PROOFS.json',proofs)
        save(out/'TRACKER_COUNTERS.json',dict(tracker.counts))
        # Independent stop channel: a broken/absent publisher cannot consume its reply.
        try:observe.invoke('--request-stop',pid,ticks,base)
        except Exception as cleanup:save(out/'STOP_ERROR.json',dict(error=str(cleanup)))
        raise
    finally:
        cleanup_error=None
        if connection is not None and not connection.closed:
            try:
                if connection.broken:raise RuntimeError('publisher response stream uncertain')
                connection.finish()
            except Exception as cleanup:
                cleanup_error=str(cleanup)
                try:connection.abort_transport()
                except Exception as shutdown:cleanup_error+='; transport termination: '+str(shutdown)
        if error is not None and (connection is None or cleanup_error):
            try:observe.invoke('--publisher-done',pid,ticks,base)
            except Exception as cleanup:cleanup_error=(cleanup_error or '')+'; standalone DONE: '+str(cleanup)
        if cleanup_error:save(out/'CLEANUP_ERROR.json',dict(error=cleanup_error))
        if child.poll() is None:
            try:child.communicate(timeout=45 if RESIDENT_CONFIG and RESIDENT_CONFIG.get('resident') else min(seconds+15,55))
            except subprocess.TimeoutExpired:print(f'恢复未确认，请退出BF2：{out}',flush=True)
        if error is not None and (out/'CAPTURE.json').exists():
            final=read(out/'CAPTURE.json')
            save(out/'ERROR_CLEANUP.json',dict(restored=final['restored'],freed=final['freed'],capture=final))
        elif error is not None and child.poll() is not None:
            try:
                observe.invoke('--free',pid,ticks,base)
                save(out/'UNINSTALLED_RESERVATION_RELEASED.json',dict(freed=True))
            except (OSError,ValueError,RuntimeError) as cleanup:
                save(out/'RESERVATION_CLEANUP_ERROR.json',dict(error=str(cleanup)))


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
