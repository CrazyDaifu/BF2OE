"""Bounded native mailbox pool and a persistent, framed publisher connection."""
from collections import Counter,deque
import retention
import importlib.util
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time
from pack_evidence import PackEvidence
from flow_ledger import FlowLedger
import product_receipts
from monitor_evidence import Evidence

DEBUG_ENABLED=True
class NoJournal:
    def tell(self):return 0
    def seek(self,*args):pass
    def truncate(self,*args):pass
    def flush(self):pass
    def close(self):pass

BASE=Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'
HERE=BASE.parent/'ai-joint-offload-20261023/local'
spec=importlib.util.spec_from_file_location('owned_consumer_plan',BASE.parent/'ai-native-plan-20261024/plan.py')
plan_module=importlib.util.module_from_spec(spec);spec.loader.exec_module(plan_module)
spec=importlib.util.spec_from_file_location('owned_terminal_mailbox',BASE.parent/'ai-local-terminal-20261024/terminal_mailbox.py')
terminal_mailbox=importlib.util.module_from_spec(spec);spec.loader.exec_module(terminal_mailbox)
RECORD=struct.Struct('<IIQ')


import bridge_support
return_mailbox=bridge_support.load('joint_native_return_mailbox',
    BASE.parent/'ai-local-return-20261026/return_mailbox.py')
RETURN_WAIT_NS=10_000_000_000
BinaryConnection=bridge_support.load('bridge_direct_connection',
    Path(__file__).resolve().parent/'publisher_connection.py').Connection


class Connection(BinaryConnection):
    def __init__(self,allocation,out):
        super().__init__(allocation,out,exe=HERE/'observer_timed.exe',variant=26)



def write_record(file,slot,cookie,rid,blob):
    if isinstance(file,NoJournal):return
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


def _is_retired_unused(decoded,proof):
    """Only after full mailbox verification: matched release before adoption.

    The release hook can expose state5 before its cancellation log record is
    committed. This proof says the packet was retired, not that an adoption
    check failed; it must not fabricate a tracker cancellation or a success.
    """
    attempts=decoded.get('adoption_attempts')
    if attempts is None:attempts=struct.unpack_from('<I',proof,0xA0)[0]
    return (decoded['state']==5 and decoded['reject_reason']==10 and attempts==0
        and decoded['adopt_committed']==decoded['skip_count']==0
        and decoded['consume_post_count']==decoded['release_count']==decoded['proof_error']==0)


class Publisher:
    def __init__(self,reader,allocation,geometries,out,invoke,save,mailbox):
        self.reader=reader;self.allocation=allocation;self.base=allocation['allocation_base']
        self.geometries=geometries;self.out=Path(out);self.save=save;self.mailbox=mailbox
        self.done=False;self.stopping=False;self.connection=None;self.reply_cursor=0;self.pending=deque();self.slots={}
        self.counters=Counter();self.publications=deque(maxlen=retention.OUTPUT_WINDOW);self.proofs=deque(maxlen=retention.OUTPUT_WINDOW);self.new_proofs=deque(maxlen=retention.OUTPUT_WINDOW);self.rejections=Counter();self.per_slot=Counter()
        self.publication_rejections=deque(maxlen=retention.OUTPUT_WINDOW)
        self.history_paths={name:self.out/f'LOCAL_PUBLISHER_{name.upper()}.jsonl' for name in ('publications','proofs','rejections')}
        self.history_files={}
        self.pack_failures=PackEvidence()
        self.flow=FlowLedger();self.pending_abort=None;self._tracker=None;self.return_waits={}
        self.packet_file=(self.out/'PACKETS.bin').open('wb') if DEBUG_ENABLED else NoJournal()
        self.proof_file=(self.out/'PROOFS.bin').open('wb') if DEBUG_ENABLED else NoJournal()
        self.receipt_file=(self.out/'RECEIPTS.bin').open('wb') if not DEBUG_ENABLED else None
        self.evidence=Evidence(self.out)
        self.report=dict(mode='BOUNDED_CONTINUOUS_PATH_POOL',published=False)

    def _record_history(self,name,row):
        self.counters['history_seen_'+name]+=1
        if not DEBUG_ENABLED and self.counters['history_seen_'+name]>retention.MONITOR_ROWS:return
        f=self.history_files.get(name)
        if f is None:f=self.history_paths[name].open('x',encoding='utf-8',newline='\n');self.history_files[name]=f
        f.write(json.dumps(row,ensure_ascii=False,separators=(',',':'))+'\n')
        if self.counters.get('history_rows',0)%256==0:f.flush()
        self.counters['history_rows']+=1

    def _close_history(self):
        for f in self.history_files.values():
            if not f.closed:f.flush();f.close()

    def _load_history(self,name):
        self._close_history()
        path=self.history_paths[name]
        if not path.exists():return []
        with path.open('r',encoding='utf-8') as f:return [json.loads(line) for line in f if line.strip()]

    @property
    def transport_closed(self):
        return self.connection is None or self.connection.transport_closed

    def connect(self):
        if self.connection is None:
            try:self.connection=Connection(self.allocation,self.out)
            except BaseException as exc:
                self.connection=getattr(exc,'publisher_connection',None)
                raise

    def _sample(self,index,entry,receipt=None,error=None):
        evidence=getattr(self,'evidence',None)
        if evidence is not None:evidence.record(index,entry['cookie'],entry['request_id'],entry.get('evidence_packet'),receipt,error)

    def _held_active(self,request):
        return (bool(request.get('async_held')) and not request.get('native_returned')
            and not request.get('retired') and not request.get('canceled')
            and self._tracker is not None and self._tracker.active.get(request['resource']) is request)

    def _native_return_candidate(self,request,answer):
        return (self._held_active(request) and (
            (answer.get('status')=='disconnected' and answer.get('polygon_path')==[] and not answer.get('portal_steps'))
            or (answer.get('status')=='negative_goal' and isinstance(request.get('terminal_stale_native_return'),dict))
            or (answer.get('status')=='found' and isinstance(request.get('native_return_capacity'),dict))))

    def _abort_held(self,request,reason):
        if self._held_active(request) and self.pending_abort is None:
            request['pending_host_failure']=dict(stage='publisher',reason=reason)
            self.pending_abort=f'held request {request["request_id"]}: {reason}'
            self.stopping=True;self.counters['held_abort']+=1

    def _wait_publication_retirement(self, request):
        wait=request.get('publication_retirement_wait')
        if wait is None:return False
        # Never publish/rebind stale work. Only exact native release closes it.
        if retention._RETIREMENT['matches'](request,request.get('retired')):
            self.flow.mark(request,'inactive_before_publish','publication_generation_retired')
            self.counters['publication_retirement_confirmed']+=1
            request.pop('publication_retirement_wait')
            return True
        if time.monotonic_ns()-wait['started_ns']>=RETURN_WAIT_NS:
            raise RuntimeError('publication generation changed without matching retirement: '+str(request['request_id']))
        self.pending.append(request['request_id'])
        return True

    def harvest(self):
        if self.done or not self.slots:return
        ready=[]
        headers=self.reader.slot_headers(self.base) if len(self.slots)>=3 else None
        if len(self.slots)>=3 and headers is None:raise RuntimeError('pool slot read failed before publisher acknowledgement')
        for index,entry in list(self.slots.items()):
            if headers is None:
                raw=self.reader.read(self.mailbox.slot_address(self.base,index),8)
                if len(raw)!=8:raise RuntimeError('pool slot read failed before publisher acknowledgement')
                state,cookie=struct.unpack('<2I',raw)
            else:state,cookie=headers[index]
            if cookie!=entry['cookie']:raise ValueError('live slot cookie changed before harvest')
            if state not in (4,5):
                if (entry.get('kind')=='native_return' and not self.stopping
                        and time.monotonic_ns()-entry['return_started_ns']>=RETURN_WAIT_NS):
                    self._abort_held(entry['request'],'native return acknowledgement timed out')
                continue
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
                if 'proof' in reply:write_record(self.proof_file,index,entry['cookie'],entry['request_id'],reply['proof'])
                else:
                    pass # compact receipt is validated below, then bounded evidence is retained
        stop_flag=self.reader.read(self.base+0x4c,4)
        if len(stop_flag)!=4:raise RuntimeError('stop flag unavailable while publisher still holds pin')
        if struct.unpack('<I',stop_flag)[0]:self.flow.stop_observed()
        for (index,entry),reply in zip(ready,responses):
            if not reply.get('ok'):
                self.flow.mark(entry['request_id'],'transport_uncertain','harvest_rejected',
                    slot=index,cookie=entry['cookie'])
                if error is None:error=RuntimeError('batch harvest rejected: '+str(reply))
                continue
            cookie=entry['cookie']
            proof=reply.get('proof',reply.get('receipt'))
            terminal=entry['kind']=='negative_goal';native_return=entry['kind']=='native_return'
            try:
                if 'receipt' in reply:
                    receipt=product_receipts.parse(reply['receipt'],variant=26,slot=index,cookie=cookie,nonce=self.connection.view.nonce)
                    decoded,snapshot=product_receipts.local(receipt,entry,self.mailbox,terminal_mailbox)
                elif native_return:
                    decoded=return_mailbox.verify_header(proof[:256],entry['return_packet']);snapshot=None
                elif terminal:
                    decoded=terminal_mailbox.verify_terminal(proof,entry['answer'])
                    if decoded['adopt_committed']:
                        assert decoded['release_owner']==entry['plan']['request_echo']['owner'],decoded
                else:
                    snapshot=self.mailbox.verify_snapshot(proof,entry['snapshot'])
                    decoded=verify_proof(proof,entry['plan'],self.mailbox)
            except (ValueError,RuntimeError,OSError,AssertionError) as exc:
                for (sample_index,sample_entry),sample_reply in zip(ready,responses):
                    self._sample(sample_index,sample_entry,sample_reply.get('proof',sample_reply.get('receipt')),exc)
                self.flow.mark(entry['request_id'],'proof_invalid',type(exc).__name__,error=str(exc))
                raise
            self._sample(index,entry,proof,None if decoded.get('adopt_committed') or decoded.get('native_returned') else decoded.get('reject_name','owner_rejected'))
            returned=bool(native_return and decoded['native_returned'])
            retired_unused=(_is_retired_unused(decoded,proof) or
                (native_return and decoded['reject_reason']==11))
            record=dict(slot=index,cookie=cookie,request_id=entry['request_id'],state=decoded['state'],
                kind=entry['kind'],
                material_overrides=entry['material_overrides'],
                adopted=bool(decoded['adopt_committed']),output=bool(decoded['consume_post_count']),
                native_retired_unused=retired_unused,native_returned=returned,
                native_return_duplicate=bool(decoded.get('native_return_duplicate')),
                reject_reason=decoded['reject_reason'],stopping=self.stopping or bool(struct.unpack('<I',stop_flag)[0]),
                harvest_rpc_us=rpc_us,harvest_total_us=(time.perf_counter_ns()-start)/1000,
                harvest_batch_size=len(ready),full_output_audit='proof' in reply)
            if entry.get('terminal_stale_native_return') is not None:
                record['terminal_stale_native_return']=entry['terminal_stale_native_return']
            if entry.get('native_return_capacity') is not None:record['native_return_capacity']=entry['native_return_capacity']
            self.proofs.append(record);self.counters['harvested']+=1
            self.flow.mark(entry['request_id'],
                ('adopted_terminal' if terminal else 'adopted_success') if record['adopted'] else
                    'native_fallback_returned' if returned else 'native_retired_unused' if retired_unused else 'owner_rejected',
                None if record['adopted'] else decoded['reject_name'],slot=index,cookie=cookie,
                reject_reason=decoded['reject_reason'],
                terminal_stale_native_return=entry.get('terminal_stale_native_return'))
            if not terminal and not native_return:
                record['owner_snapshot']=snapshot
                self.counters['owner_snapshot_verified']+=int(snapshot['verified'])
                self.counters['owner_snapshot_words']+=snapshot.get('word_count',0)
                self.counters['owner_snapshot_faults']+=int(bool(snapshot.get('fault_code')))
                self.counters['owner_cost_verified']+=int(snapshot['cost_verified'])
                self.counters['owner_cost_count']+=snapshot.get('cost_count',0) if snapshot['cost_verified'] else 0
                self.counters['owner_cost_faults']+=int(bool(snapshot.get('cost_fault_code')))
            self._record_history('proofs',record);self.new_proofs.append(record)
            if record['adopted']:
                if terminal:
                    self.counters['terminal_adopted']+=1
                    self.counters['terminal_consumed']+=decoded['terminal_consumed']
                    self.counters['terminal_released']+=decoded['release_count']
                else:
                    self.counters['adopted']+=1;self.counters['output_verified' if DEBUG_ENABLED else 'consume_witnessed']+=int(record['output'])
                    self.counters['released']+=decoded['release_count']
                    self.counters['adopted_nodes']+=entry['plan']['node_count']
            elif returned:
                # Preserve async_held as history; only this verified generation
                # acknowledgement discharges the external waiting obligation.
                entry['request']['native_returned']=dict(slot=index,cookie=cookie,
                    ready_sequence=entry['request']['ready_event']['sequence'],
                    reject_reason=decoded['reject_reason'])
                self.counters['native_fallback_returned']+=1
                self.counters['native_return_duplicates']+=int(record['native_return_duplicate'])
                if entry.get('native_return_capacity') is not None:self.counters['capacity_native_returned']+=1
            else:
                self.rejections[decoded['reject_name']]+=1
                if retired_unused:self.counters['native_retired_unused']+=1
                elif not record['stopping']:
                    self._abort_held(entry['request'],
                        ('native return rejected' if native_return else 'native adoption rejected')
                        +f' ({decoded["reject_reason"]})')
            del self.slots[index]
        if error is not None:raise error
        if len(responses)!=len(ready):raise RuntimeError('batch harvest response count mismatch')

    def offer(self,tracker):
        if self.done:return
        self._tracker=tracker
        if self.connection is None:
            h=self.reader.read(self.base,0x50)
            if len(h)!=0x50 or h[:8]!=b'BF2HSP01':return
            if struct.unpack_from('<I',h,12)[0]!=1 or struct.unpack_from('<I',h,0x44)[0]!=2:return
        self.connect();self.harvest()
        if self.stopping:return
        if getattr(tracker,'rolling_history',False):
            envelopes=tracker.take_new_replies()
        else:
            envelopes=tracker.replies[self.reply_cursor:]
            self.reply_cursor=len(tracker.replies)
        for envelope in envelopes:
            rid=envelope['request_id']
            if tracker.requests[rid].get('native_returned'):
                self.counters['returned_generation_reoffer_ignored']+=1;continue
            r=tracker.requests[rid]
            if (self._held_active(r) and r['reply'].get('status')=='found'
                    and len(r['reply'].get('polygon_path',()))>self.mailbox.MAX_NODES):
                try:
                    capacity=self.mailbox.path_capacity(r,r['reply'])
                except (ValueError,OSError,RuntimeError) as exc:
                    self.pack_failures.record(r,'found','worker_capacity',exc)
                    self.flow.mark(r,'pack_rejected','worker_capacity',error_type=type(exc).__name__,error=str(exc))
                    self._abort_held(r,'worker_capacity: '+str(exc));break
                if capacity is not None:
                    r['native_return_capacity']=capacity
                    self.pack_failures.record(r,'found','worker_capacity',
                        self.mailbox.PacketCapacityError('path node capacity',capacity))
                    self.counters['path_node_capacity_queued']+=1
            self.pending.append(rid);self.flow.mark(r,'queued')
            if self._native_return_candidate(r,r['reply']):
                self.return_waits.setdefault(rid,(r,time.monotonic_ns()))
        # Entries are ordered by first queue time. Remove inactive generations
        # and bound even a return that cannot yet reserve a mailbox slot.
        while self.return_waits:
            rid,(r,started)=next(iter(self.return_waits.items()))
            if not self._held_active(r):self.return_waits.pop(rid);continue
            if time.monotonic_ns()-started>=RETURN_WAIT_NS:
                self._abort_held(r,'native return publication timed out')
            break
        if self.stopping:return
        # Resolve deferred retirement even when every publication slot is busy.
        for _ in range(len(self.pending)):
            rid=self.pending.popleft()
            if not self._wait_publication_retirement(tracker.requests[rid]):self.pending.append(rid)
        if not self.pending:return
        # Keep ring/response polling frequent while owned plans are reconstructed.
        planned=[];reserved=set(self.slots);reserved_resources={e['resource'] for e in self.slots.values()}
        visits=len(self.pending)
        while self.pending and visits and len(reserved)<self.mailbox.SLOT_COUNT and len(planned)<2:
            visits-=1
            rid=self.pending.popleft();r=tracker.requests[rid];answer=r['reply']
            if self._wait_publication_retirement(r):continue
            if tracker.active.get(r['resource']) is not r or r.get('canceled') or r.get('retired'):
                self.return_waits.pop(rid,None)
                self.counters['inactive_or_already_advanced']+=1
                self.flow.mark(r,'inactive_before_publish','retired_canceled_or_not_active');continue
            if r.get('native_returned'):
                self.counters['returned_generation_reoffer_ignored']+=1;continue
            terminal=answer['status']=='negative_goal'
            native_return=self._native_return_candidate(r,answer)
            kind='native_return' if native_return else 'negative_goal' if terminal else 'found'
            if not terminal and not native_return and (answer['status']!='found' or not 2<=len(answer['polygon_path'])<=self.mailbox.MAX_NODES):
                self.counters['not_supported_found_path']+=1
                self.flow.mark(r,'unsupported_result',answer['status'],node_count=len(answer.get('polygon_path',[])))
                self._abort_held(r,'unsupported worker result '+str(answer['status']))
                if self.pending_abort:break
                continue
            if r['resource'] in reserved_resources:
                self.counters['resource_already_has_packet']+=1
                if self._held_active(r):
                    self.pending.append(rid);self.flow.mark(r,'deferred_resource','prior_packet_not_harvested')
                    self.counters['held_resource_deferrals']+=1
                else:self.flow.mark(r,'resource_busy_skipped','prior_packet_not_harvested')
                continue
            index=next(i for i in range(self.mailbox.SLOT_COUNT) if i not in reserved)
            start=time.perf_counter_ns()
            stage='native_return_packet' if native_return else 'terminal_request' if terminal else 'worker_plan'
            self.flow.mark(r,'packing',stage)
            try:
                snapshot=None
                if native_return:
                    plan=dict(node_count=0,request_echo=dict(owner=r['input_event']['w1']))
                    packet=return_mailbox.pack(r,answer,capacity=r.get('native_return_capacity'))
                    if r.get('native_return_capacity') is not None:self.counters['capacity_native_return_prepared']+=1
                elif terminal:
                    bound=terminal_request(r)
                    plan=dict(node_count=0,request_echo=dict(owner=bound['owner']))
                    stage='terminal_packet'
                    packet=terminal_mailbox.pack_terminal(bound,answer,self.reader,self.base,index)
                else:
                    geometry=self.geometries[(r['tree'],r['cost_object'])]
                    nodes_base=self.mailbox.slot_address(self.base,index)+self.mailbox.NODES
                    if DEBUG_ENABLED:
                        plan=plan_module.build_plan(r,answer,geometry,nodes_base,r['map_generation'])
                    else:
                        plan=plan_module.build_plan(r,answer,geometry,nodes_base,r['map_generation'],compact=True)
                    if DEBUG_ENABLED:
                        from product_numeric_audit import check
                        check(plan)
                    stage='success_packet'
                    packet=self.mailbox.pack_plan(plan,r,self.reader,self.base,index)
                    stage='snapshot_expected'
                    snapshot=self.mailbox.prepare(plan,r,packet) if DEBUG_ENABLED else product_receipts.prepare_local(plan,r,packet,self.mailbox)
            except (ValueError,OSError,RuntimeError) as exc:
                self.pack_failures.record(r,kind,stage,exc)
                self.counters['plan_rejected']+=1;self.report['last_plan_rejection']=str(exc)
                stale_terminal=(stage=='terminal_packet' and
                    isinstance(exc,getattr(terminal_mailbox,'StaleTerminalState',())) and
                    self._held_active(r))
                if stale_terminal:
                    stale_reason=exc.reason
                    try:
                        packet=return_mailbox.pack_stale_terminal(r,answer,stale_reason)
                    except (ValueError,OSError,RuntimeError) as failure:
                        self.pack_failures.record(r,'native_return','stale_terminal_native_return',failure)
                        self.flow.mark(r,'pack_rejected','stale_terminal_native_return',
                            error_type=type(failure).__name__,error=str(failure))
                        self._abort_held(r,'stale_terminal_native_return: '+str(failure))
                        if self.pending_abort:break
                        continue
                    r['terminal_stale_native_return']=dict(reason=stale_reason)
                    self.return_waits.setdefault(rid,(r,time.monotonic_ns()))
                    plan=dict(node_count=0,request_echo=dict(owner=r['input_event']['w1']))
                    snapshot=None;kind='native_return';native_return=True
                    self.counters['stale_terminal_native_return_prepared']+=1
                    self.flow.mark(r,'packing','native_return_packet',stale_terminal_reason=stale_reason)
                else:
                    self.flow.mark(r,'pack_rejected',stage,error_type=type(exc).__name__,error=str(exc))
                    if stage in ('terminal_packet','success_packet') and isinstance(exc,(terminal_mailbox.GenerationChanged,getattr(self.mailbox,'GenerationChanged',terminal_mailbox.GenerationChanged))):
                        r['publication_retirement_wait']=dict(started_ns=time.monotonic_ns(),
                            expected=list(exc.expected) if exc.expected is not None else None,
                            observed=list(exc.observed) if exc.observed is not None else None,
                            packet_kind=kind)
                        self.pending.append(rid)
                        self.flow.mark(r,'awaiting_publication_retirement','generation_changed_no_packet')
                        self.counters['publication_retirement_deferred']+=1
                        continue
                    if (stage=='success_packet' and self._held_active(r)
                            and isinstance(exc,getattr(self.mailbox,'PacketCapacityError',()))):
                        # The result is still found. Transfer this unrepresentable
                        # request back to native; retain its original capacity failure.
                        capacity=dict(exc.evidence);r['native_return_capacity']=capacity
                        self.return_waits.setdefault(rid,(r,time.monotonic_ns()))
                        try:
                            packet=return_mailbox.pack(r,answer,capacity=capacity)
                        except (ValueError,OSError,RuntimeError) as failure:
                            self.pack_failures.record(r,'native_return','native_return_packet',failure)
                            self._abort_held(r,'native_return_packet: '+str(failure))
                            if self.pending_abort:break
                            continue
                        plan=dict(node_count=0,request_echo=dict(owner=r['input_event']['w1']))
                        snapshot=None;kind='native_return';native_return=True
                        self.counters['capacity_native_return_prepared']+=1
                        self.flow.mark(r,'packing','native_return_packet',capacity=capacity)
                    else:
                        self._abort_held(r,stage+': '+str(exc))
                        if self.pending_abort:break
                        continue
            pack_us=(time.perf_counter_ns()-start)/1000;cookie=struct.unpack_from('<I',packet,4)[0]
            planned.append(dict(index=index,cookie=cookie,rid=rid,request=r,plan=plan,packet=packet,pack_us=pack_us,
                                kind=kind,answer=answer,snapshot=snapshot,
                                terminal_stale_native_return=r.get('terminal_stale_native_return')))
            reserved.add(index);reserved_resources.add(r['resource'])
            self.flow.mark(r,'publish_pending',kind=kind)
        if self.pending_abort:
            for item in planned:self.flow.mark(item['request'],'stopped_prepared','held_peer_abort')
            return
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
                rejection=dict(request_id=rid,response=response)
                self.publication_rejections.append(rejection);self._record_history('rejections',rejection)
                self.flow.mark(r,'publisher_rejected',response.get('error'),slot=index,cookie=cookie)
                stopped=(response.get('state_changed') is False and response.get('state_before')==0
                    and response.get('state_after')==0 and response.get('error')==
                    'publishing is disabled/stopping or publisher lifetime is not pinned')
                h=self.reader.read(self.base,0x50)
                if (not stopped or len(h)!=0x50 or struct.unpack_from('<I',h,12)[0]!=0
                    or struct.unpack_from('<I',h,0x48)[0]!=1 or struct.unpack_from('<I',h,0x4c)[0]!=1):
                    self._abort_held(r,'publisher rejected: '+str(response.get('error')))
                    if error is None:error=RuntimeError(f'publication rejected without confirmed pinned stop: {response}')
                else:self.counters['publication_raced_stop']+=1;self.stopping=True
                continue
            accepted.append(item)
            record=dict(slot=index,cookie=cookie,request_id=rid,resource=r['resource'],node_count=plan['node_count'],
                        kind=item['kind'],
                        material_overrides=list(r.get('material_overrides',[])),
                        pack_us=item['pack_us'],publish_rpc_us=rpc_us,publish_batch_size=len(planned),native_publish=response)
            if item.get('terminal_stale_native_return') is not None:
                record['terminal_stale_native_return']=item['terminal_stale_native_return']
            if r.get('native_return_capacity') is not None:record['native_return_capacity']=r['native_return_capacity']
            self.publications.append(record);self._record_history('publications',record)
            self.counters['slot_reuses']+=int(self.per_slot[index]>0)
            self.per_slot[index]+=1
            self.slots[index]=dict(request_id=rid,cookie=cookie,resource=r['resource'],plan=plan,
                                  evidence_packet=item['packet'],kind=item['kind'],answer=item['answer'],snapshot=item['snapshot'],stable_header=item['packet'][4:0x80],
                                  material_overrides=record['material_overrides'],request=r,
                                  published_ns=time.monotonic_ns(),
                                  terminal_stale_native_return=item.get('terminal_stale_native_return'),
                                  return_started_ns=self.return_waits[rid][1] if item['kind']=='native_return' else None,
                                  native_return_capacity=r.get('native_return_capacity'),
                                  return_packet=item['packet'] if item['kind']=='native_return' else None)
            self.return_waits.pop(rid,None)
            self.flow.mark(r,'published_awaiting_proof',slot=index,cookie=cookie,kind=item['kind'])
            self.counters['published']+=1;self.report['published']=True
            self.counters['peak_occupied']=max(self.counters['peak_occupied'],len(self.slots))
        if len(responses)<len(planned):
            for item in planned[len(responses):]:
                self.flow.mark(item['request'],'transport_uncertain','publish_response_missing',slot=item['index'],cookie=item['cookie'])
        if error is not None:
            for item in planned:self.evidence.record(item['index'],item['cookie'],item['rid'],item['packet'],error=error)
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
            self.flow.stop_observed()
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
        self.evidence.close()
        self.packet_file.close();self.proof_file.close()
        if self.receipt_file is not None:self.receipt_file.close()
        self._close_history()
        self.report.update(counters=dict(self.counters),rejection_reasons=dict(self.rejections),
            per_slot_publications=dict(self.per_slot),publications=self._load_history('publications'),proofs=self._load_history('proofs'),
            publication_rejections=self._load_history('rejections'),
            unharvested=[dict(slot=i,cookie=e['cookie'],request_id=e['request_id']) for i,e in self.slots.items()])
        self.save(self.out/'NATIVE_PLAN_METRICS.json',plan_module.metrics())
        self.mailbox.close(self.reader)
        self.save(self.out/'NATIVE_MAILBOX_METRICS.json',self.mailbox.metrics())
        self.save(self.out/'PUBLISHER.json',self.report)
        plan_module.close(self.geometries)

    def finalize(self,tracker):
        """After final worker drain, classify host decisions; no live I/O."""
        result=self.flow.finalize(tracker,publisher_done=self.done,pending_ids=self.pending)
        self.counters['flow_requests']=result['requests'];self.counters['flow_unclosed']=result['unclosed']
        self.report['counters']=dict(self.counters)
        self.report['request_flow']=dict(path=str(self.out/'REQUEST_FLOW.json'),
            finalized=True,requests=result['requests'],counts=result['counts'],unclosed=result['unclosed'])
        self.report['pending_abort']=self.pending_abort
        self.save(self.out/'REQUEST_FLOW.json',result);self.save(self.out/'PUBLISHER.json',self.report)
        return result

    def _sample_outstanding(self):
        for index,entry in getattr(self,'slots',{}).items():self._sample(index,entry,error='transport aborted with outstanding request')

    def abort_transport(self):
        # Diagnostics and each local resource are independent cleanup attempts.
        # A first error stays primary, but cannot skip the actual transport close.
        operations=[('monitor_outstanding',self._sample_outstanding),('monitor_evidence',getattr(getattr(self,'evidence',None),'close',lambda:None)),('pack_failure_log',lambda:self.save(self.out/'PACK_FAILURES.json',self.pack_failures.snapshot())),
            ('mailbox',lambda:self.mailbox.close(self.reader))]
        if self.connection is not None:operations.append(('publisher_transport',self.connection.abort_transport))
        operations.extend((('packet_file',self.packet_file.close),('proof_file',self.proof_file.close)))
        if self.receipt_file is not None:operations.append(('receipt_file',self.receipt_file.close))
        operations.extend((('history',self._close_history),('geometry',lambda:plan_module.close(self.geometries))))
        primary=None;errors=[]
        for name,close in operations:
            try:close()
            except BaseException as exc:
                errors.append(dict(operation=name,type=type(exc).__name__,error=str(exc),
                    diagnostic_error=getattr(exc,'publisher_transport_diagnostic_error',None)))
                if primary is None:primary=exc
        if primary is not None:
            primary.publisher_cleanup_errors=errors
            raise primary
