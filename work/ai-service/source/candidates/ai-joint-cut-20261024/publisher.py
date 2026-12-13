"""Bounded native mailbox pool and a persistent, framed publisher connection."""
from collections import Counter,deque
import importlib.util
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time
from pack_evidence import PackEvidence

BASE=Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'
HERE=BASE.parent/'ai-joint-offload-20261023/local'
spec=importlib.util.spec_from_file_location('owned_consumer_plan',BASE.parent/'ai-native-plan-20261024/plan.py')
plan_module=importlib.util.module_from_spec(spec);spec.loader.exec_module(plan_module)
spec=importlib.util.spec_from_file_location('owned_terminal_mailbox',BASE.parent/'ai-local-terminal-20261024/terminal_mailbox.py')
terminal_mailbox=importlib.util.module_from_spec(spec);spec.loader.exec_module(terminal_mailbox)
RECORD=struct.Struct('<IIQ')


import bridge_support
BinaryConnection=bridge_support.load('bridge_direct_connection',
    Path(__file__).resolve().parent/'publisher_connection.py').Connection


class Connection(BinaryConnection):
    def __init__(self,allocation,out):
        super().__init__(allocation,out,exe=HERE/'observer_timed.exe',variant=26)



def write_record(file,slot,cookie,rid,blob):
    if len(blob)!=0x10000:raise ValueError('journal record size')
    file.write(RECORD.pack(slot,cookie,rid));file.write(blob);file.flush()


def terminal_request(request):
    # Tracker stores owner/manager in the original input event. The success
    # planner expands them into request_echo; a terminal has no path planner.
    return dict(request,owner=request['input_event']['w1'],manager=request['input_event']['w2'])


def verify_proof(proof,plan,mailbox):
    d=mailbox.decode(proof)
    if d['adopt_committed']:
        assert d['state']==4 and d['skip_count']==1 and d['release_count']==1,d
        assert d['result_after_release']==0 and d['scratch_begin_after_release']==d['scratch_end_after_release'],d
        assert d['release_owner']==plan['request_echo']['owner'] and not d['proof_error'],d
        if d['consume_post_count']:
            expected=[dict(polygon_id=n['polygon'],previous_polygon_id=plan['nodes'][i-1]['polygon'] if i else 0xffffffff,
                           xyz_bits=n['xyz_bits']) for i,n in enumerate(plan['nodes'])]
            assert d['output_rows']==expected and d['output_cost_bits']==plan['nodes'][-1]['f_bits'],d
    else:
        assert d['state']==5 and d['skip_count']==0,d
    return d


class Publisher:
    def __init__(self,reader,allocation,geometries,out,invoke,save,mailbox):
        self.reader=reader;self.allocation=allocation;self.base=allocation['allocation_base']
        self.geometries=geometries;self.out=Path(out);self.save=save;self.mailbox=mailbox
        self.done=False;self.stopping=False;self.connection=None;self.reply_cursor=0;self.pending=deque();self.slots={}
        self.counters=Counter();self.publications=[];self.proofs=[];self.rejections=Counter();self.per_slot=Counter()
        self.publication_rejections=[]
        self.pack_failures=PackEvidence()
        self.packet_file=(self.out/'PACKETS.bin').open('wb');self.proof_file=(self.out/'PROOFS.bin').open('wb')
        self.report=dict(mode='BOUNDED_CONTINUOUS_PATH_POOL',published=False)

    def connect(self):
        if self.connection is None:self.connection=Connection(self.allocation,self.out)

    def harvest(self):
        if self.done:return
        ready=[]
        for index,entry in list(self.slots.items()):
            raw=self.reader.read(self.mailbox.slot_address(self.base,index),8)
            if len(raw)!=8:raise RuntimeError('pool slot read failed before publisher acknowledgement')
            state,cookie=struct.unpack('<2I',raw)
            if cookie!=entry['cookie']:raise ValueError('live slot cookie changed before harvest')
            if state not in (4,5):continue
            ready.append((index,entry))
        if not ready:return
        ops=[dict(op=2,slot=index,cookie=entry['cookie']) for index,entry in ready]
        start=time.perf_counter_ns();error=None
        try:responses=self.connection.call_many(ops,raise_on_error=False)
        except BaseException as exc:
            responses=getattr(exc,'responses',());error=exc
        rpc_us=(time.perf_counter_ns()-start)/1000
        # Every acknowledged harvest has already recycled its native slot.
        # Persist the whole verified response prefix before any local checks
        # can raise, including a failure on an earlier proof in the batch.
        for (index,entry),reply in zip(ready,responses):
            if reply.get('ok'):
                write_record(self.proof_file,index,entry['cookie'],entry['request_id'],reply['proof'])
        stop_flag=self.reader.read(self.base+0x4c,4)
        if len(stop_flag)!=4:raise RuntimeError('stop flag unavailable while publisher still holds pin')
        for (index,entry),reply in zip(ready,responses):
            if not reply.get('ok'):
                if error is None:error=RuntimeError('batch harvest rejected: '+str(reply))
                continue
            cookie=entry['cookie']
            proof=reply['proof']
            terminal=entry['kind']=='negative_goal'
            if terminal:
                decoded=terminal_mailbox.verify_terminal(proof,entry['answer'])
                if decoded['adopt_committed']:
                    assert decoded['release_owner']==entry['plan']['request_echo']['owner'],decoded
            else:
                snapshot=self.mailbox.verify_snapshot(proof,entry['snapshot'])
                decoded=verify_proof(proof,entry['plan'],self.mailbox)
            record=dict(slot=index,cookie=cookie,request_id=entry['request_id'],state=decoded['state'],
                kind=entry['kind'],
                material_overrides=entry['material_overrides'],
                adopted=bool(decoded['adopt_committed']),output=bool(decoded['consume_post_count']),
                reject_reason=decoded['reject_reason'],stopping=self.stopping or bool(struct.unpack('<I',stop_flag)[0]),
                harvest_rpc_us=rpc_us,harvest_total_us=(time.perf_counter_ns()-start)/1000,
                harvest_batch_size=len(ready))
            self.proofs.append(record);self.counters['harvested']+=1
            if not terminal:
                record['owner_snapshot']=snapshot
                self.counters['owner_snapshot_verified']+=int(snapshot['verified'])
                self.counters['owner_snapshot_words']+=snapshot.get('word_count',0)
                self.counters['owner_snapshot_faults']+=int(bool(snapshot.get('fault_code')))
                self.counters['owner_cost_verified']+=int(snapshot['cost_verified'])
                self.counters['owner_cost_count']+=snapshot.get('cost_count',0) if snapshot['cost_verified'] else 0
                self.counters['owner_cost_faults']+=int(bool(snapshot.get('cost_fault_code')))
            if record['adopted']:
                if terminal:
                    self.counters['terminal_adopted']+=1
                    self.counters['terminal_consumed']+=decoded['terminal_consumed']
                    self.counters['terminal_released']+=decoded['release_count']
                else:
                    self.counters['adopted']+=1;self.counters['output_verified']+=int(record['output'])
                    self.counters['released']+=decoded['release_count']
                    self.counters['adopted_nodes']+=entry['plan']['node_count']
            else:self.rejections[decoded['reject_name']]+=1
            del self.slots[index]
        if error is not None:raise error
        if len(responses)!=len(ready):raise RuntimeError('batch harvest response count mismatch')

    def offer(self,tracker):
        if self.done:return
        if self.connection is None:
            h=self.reader.read(self.base,0x50)
            if len(h)!=0x50 or h[:8]!=b'BF2HSP01':return
            if struct.unpack_from('<I',h,12)[0]!=1 or struct.unpack_from('<I',h,0x44)[0]!=2:return
        self.connect();self.harvest()
        if self.stopping:return
        self.pending.extend(envelope['request_id'] for envelope in tracker.replies[self.reply_cursor:])
        self.reply_cursor=len(tracker.replies)
        # Keep ring/response polling frequent while owned plans are reconstructed.
        planned=[];reserved=set(self.slots);reserved_resources={e['resource'] for e in self.slots.values()}
        while self.pending and len(reserved)<self.mailbox.SLOT_COUNT and len(planned)<2:
            rid=self.pending.popleft();r=tracker.requests[rid];answer=r['reply']
            if tracker.active.get(r['resource']) is not r or r.get('canceled') or r.get('retired'):
                self.counters['inactive_or_already_advanced']+=1;continue
            terminal=answer['status']=='negative_goal'
            if not terminal and (answer['status']!='found' or not 2<=len(answer['polygon_path'])<=self.mailbox.MAX_NODES):
                self.counters['not_supported_found_path']+=1;continue
            if r['resource'] in reserved_resources:
                self.counters['resource_already_has_packet']+=1;continue
            index=next(i for i in range(self.mailbox.SLOT_COUNT) if i not in reserved)
            start=time.perf_counter_ns()
            stage='terminal_request' if terminal else 'worker_plan'
            try:
                snapshot=None
                if terminal:
                    bound=terminal_request(r)
                    plan=dict(node_count=0,request_echo=dict(owner=bound['owner']))
                    stage='terminal_packet'
                    packet=terminal_mailbox.pack_terminal(bound,answer,self.reader,self.base,index)
                else:
                    geometry=self.geometries[(r['tree'],r['cost_object'])]
                    nodes_base=self.mailbox.slot_address(self.base,index)+self.mailbox.NODES
                    plan=plan_module.build_plan(r,answer,geometry,nodes_base,r['map_generation'])
                    stage='success_packet'
                    packet=self.mailbox.pack_plan(plan,r,self.reader,self.base,index)
                    stage='snapshot_expected'
                    snapshot=self.mailbox.prepare(plan,r,packet)
            except (ValueError,OSError,RuntimeError) as exc:
                self.pack_failures.record(r,'negative_goal' if terminal else 'found',stage,exc)
                self.counters['plan_rejected']+=1;self.report['last_plan_rejection']=str(exc);continue
            pack_us=(time.perf_counter_ns()-start)/1000;cookie=struct.unpack_from('<I',packet,4)[0]
            planned.append(dict(index=index,cookie=cookie,rid=rid,request=r,plan=plan,packet=packet,pack_us=pack_us,
                                kind='negative_goal' if terminal else 'found',answer=answer,snapshot=snapshot))
            reserved.add(index);reserved_resources.add(r['resource'])
        if not planned:
            if self.pending and len(self.slots)==self.mailbox.SLOT_COUNT:self.counters['pool_full_polls']+=1
            return
        journal_position=self.packet_file.tell()
        for item in planned:write_record(self.packet_file,item['index'],item['cookie'],item['rid'],item['packet'])
        ops=[dict(op=1,slot=p['index'],cookie=p['cookie'],packet=p['packet'],allow_stop_rejection=True) for p in planned]
        start=time.perf_counter_ns();error=None
        try:responses=self.connection.call_many(ops,raise_on_error=False)
        except BaseException as exc:
            responses=getattr(exc,'responses',());error=exc
        rpc_us=(time.perf_counter_ns()-start)/1000
        accepted=[]
        for item,response in zip(planned,responses):
            index,cookie,rid,r,plan=(item[k] for k in ('index','cookie','rid','request','plan'))
            if not response.get('ok'):
                self.publication_rejections.append(dict(request_id=rid,response=response))
                stopped=(response.get('state_changed') is False and response.get('state_before')==0
                    and response.get('state_after')==0 and response.get('error')==
                    'publishing is disabled/stopping or publisher lifetime is not pinned')
                h=self.reader.read(self.base,0x50)
                if (not stopped or len(h)!=0x50 or struct.unpack_from('<I',h,12)[0]!=0
                    or struct.unpack_from('<I',h,0x48)[0]!=1 or struct.unpack_from('<I',h,0x4c)[0]!=1):
                    if error is None:error=RuntimeError(f'publication rejected without confirmed pinned stop: {response}')
                else:self.counters['publication_raced_stop']+=1;self.stopping=True
                continue
            accepted.append(item)
            record=dict(slot=index,cookie=cookie,request_id=rid,resource=r['resource'],node_count=plan['node_count'],
                        kind=item['kind'],
                        material_overrides=list(r.get('material_overrides',[])),
                        pack_us=item['pack_us'],publish_rpc_us=rpc_us,publish_batch_size=len(planned),native_publish=response)
            self.publications.append(record)
            self.counters['slot_reuses']+=int(self.per_slot[index]>0)
            self.per_slot[index]+=1
            self.slots[index]=dict(request_id=rid,cookie=cookie,resource=r['resource'],plan=plan,
                                  kind=item['kind'],answer=item['answer'],snapshot=item['snapshot'],
                                  material_overrides=record['material_overrides'])
            self.counters['published']+=1;self.report['published']=True
            self.counters['peak_occupied']=max(self.counters['peak_occupied'],len(self.slots))
        if error is not None:
            # Retain every attempted packet when an operation is uncertain.
            # Confirmed successes are registered before cooperative stop.
            raise error
        if len(responses)!=len(planned):raise RuntimeError('batch publish response count mismatch')
        if len(accepted)!=len(planned):
            # Known outcomes: retain any successes after a rejected operation.
            self.packet_file.seek(journal_position)
            for item in accepted:write_record(self.packet_file,item['index'],item['cookie'],item['rid'],item['packet'])
            self.packet_file.truncate();self.packet_file.flush()
        if self.pending and len(self.slots)==self.mailbox.SLOT_COUNT:self.counters['pool_full_polls']+=1

    def check_stop(self):
        if self.done:return True
        h=self.reader.read(self.base,0x54)
        if len(h)!=0x54:raise RuntimeError('publisher header unavailable before acknowledgement')
        if struct.unpack_from('<I',h,0x4c)[0]:
            self.stopping=True
            # Pin stays held: caller must drain the now immutable committed ring
            # before DONE allows the native owner to restore and free it.
            return bool(struct.unpack_from('<I',h,0x50)[0])
        return False

    def finish(self):
        if self.done:return
        self.save(self.out/'PACK_FAILURES.json',self.pack_failures.snapshot())
        self.stopping=True
        self.connect();self.harvest()
        self.report['publisher_pin_released']=self.connection.finish();self.done=True
        self.packet_file.close();self.proof_file.close()
        self.report.update(counters=dict(self.counters),rejection_reasons=dict(self.rejections),
            per_slot_publications=dict(self.per_slot),publications=self.publications,proofs=self.proofs,
            publication_rejections=self.publication_rejections,
            unharvested=[dict(slot=i,cookie=e['cookie'],request_id=e['request_id']) for i,e in self.slots.items()])
        self.save(self.out/'NATIVE_PLAN_METRICS.json',plan_module.metrics())
        self.mailbox.close(self.reader)
        self.save(self.out/'NATIVE_MAILBOX_METRICS.json',self.mailbox.metrics())
        self.save(self.out/'PUBLISHER.json',self.report)
        plan_module.close(self.geometries)

    def abort_transport(self):
        self.save(self.out/'PACK_FAILURES.json',self.pack_failures.snapshot())
        self.mailbox.close(self.reader)
        if self.connection is not None:self.connection.abort_transport()
        self.packet_file.close();self.proof_file.close()
        plan_module.close(self.geometries)
