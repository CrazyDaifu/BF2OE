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

BASE=Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'
HERE=BASE.parent/'ai-joint-offload-20261023/local'
spec=importlib.util.spec_from_file_location('owned_consumer_plan',BASE/'plan.py')
plan_module=importlib.util.module_from_spec(spec);spec.loader.exec_module(plan_module)
RECORD=struct.Struct('<IIQ')


class Connection:
    def __init__(self,allocation,out):
        self.responses=queue.Queue();self.closed=False;self.broken=False
        self.stderr=None;self.process=None;self.thread=None
        try:
            self.stderr=(Path(out)/'publisher.stderr.txt').open('w',encoding='utf-8')
            self.process=subprocess.Popen([str(HERE/'observer_timed.exe'),'--publisher-service',
                str(allocation['pid']),str(allocation['creation_ticks']),str(allocation['allocation_base'])],
                stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=self.stderr,creationflags=subprocess.CREATE_NO_WINDOW)
            def receive():
                try:
                    for line in self.process.stdout:self.responses.put(json.loads(line))
                except BaseException as exc:self.responses.put(exc)
                finally:self.responses.put(EOFError('publisher service ended'))
            self.thread=threading.Thread(target=receive,daemon=True);self.thread.start()
            ready=self._receive()
            if ready!={'ready':True,'variant':26,'slots':8}:raise ValueError(f'publisher READY mismatch: {ready}')
        except BaseException:
            self.abort_transport()
            raise

    def _receive(self):
        try:result=self.responses.get(timeout=5)
        except queue.Empty:
            self.broken=True
            raise TimeoutError('publisher response timeout; private allocation remains pinned')
        if isinstance(result,BaseException):
            self.broken=True
            raise RuntimeError(str(result))
        if not isinstance(result,dict):
            self.broken=True
            raise ValueError('publisher response is not an object')
        return result

    def call(self,op,slot=0,cookie=0,packet=b'',allow_stop_rejection=False):
        if self.closed or self.broken:raise RuntimeError('publisher service closed or response stream uncertain')
        body=struct.pack('<3I',op,slot,cookie)+packet
        try:
            self.process.stdin.write(struct.pack('<I',len(body))+body);self.process.stdin.flush()
            response=self._receive()
        except BaseException:
            self.broken=True
            raise
        if (response.get('op'),response.get('slot'),response.get('cookie'))!=(op,slot,cookie):
            self.broken=True
            raise ValueError('publisher response operation identity mismatch')
        if not response.get('ok'):
            stopped=(op==1 and allow_stop_rejection and response.get('state_changed') is False
                and response.get('state_before')==0 and response.get('state_after')==0
                and response.get('error')=='publishing is disabled/stopping or publisher lifetime is not pinned')
            if not stopped:raise RuntimeError(f'publisher rejected operation: {response}')
        return response

    def finish(self):
        response=self.call(3)
        self.process.stdin.close();self.process.wait(timeout=5)
        self.thread.join(timeout=2)
        self.stderr.close();self.closed=True
        if self.process.returncode:raise RuntimeError('publisher service did not exit cleanly')
        return response

    def abort_transport(self):
        """Destroy uncertain transport before a standalone owner can acquire its lease."""
        self.broken=True
        if self.process is not None:
            if self.process.poll() is None:self.process.terminate()
            self.process.wait(timeout=3)
            if self.process.stdin is not None:
                try:self.process.stdin.close()
                except OSError:pass
        if self.thread is not None:self.thread.join(timeout=2)
        if self.stderr is not None:self.stderr.close()
        self.closed=True



def write_record(file,slot,cookie,rid,blob):
    if len(blob)!=0x10000:raise ValueError('journal record size')
    file.write(RECORD.pack(slot,cookie,rid));file.write(blob);file.flush()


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
        self.packet_file=(self.out/'PACKETS.bin').open('wb');self.proof_file=(self.out/'PROOFS.bin').open('wb')
        self.report=dict(mode='BOUNDED_CONTINUOUS_PATH_POOL',published=False)

    def connect(self):
        if self.connection is None:self.connection=Connection(self.allocation,self.out)

    def harvest(self):
        if self.done:return
        for index,entry in list(self.slots.items()):
            raw=self.reader.read(self.mailbox.slot_address(self.base,index),8)
            if len(raw)!=8:raise RuntimeError('pool slot read failed before publisher acknowledgement')
            state,cookie=struct.unpack('<2I',raw)
            if cookie!=entry['cookie']:raise ValueError('live slot cookie changed before harvest')
            if state not in (4,5):continue
            start=time.perf_counter_ns();reply=self.connection.call(2,index,cookie)
            rpc_us=(time.perf_counter_ns()-start)/1000
            proof=bytes.fromhex(reply['proof_hex']);decoded=verify_proof(proof,entry['plan'],self.mailbox)
            write_record(self.proof_file,index,cookie,entry['request_id'],proof)
            stop_flag=self.reader.read(self.base+0x4c,4)
            if len(stop_flag)!=4:raise RuntimeError('stop flag unavailable while publisher still holds pin')
            record=dict(slot=index,cookie=cookie,request_id=entry['request_id'],state=decoded['state'],
                adopted=bool(decoded['adopt_committed']),output=bool(decoded['consume_post_count']),
                reject_reason=decoded['reject_reason'],stopping=self.stopping or bool(struct.unpack('<I',stop_flag)[0]),
                harvest_rpc_us=rpc_us,harvest_total_us=(time.perf_counter_ns()-start)/1000)
            self.proofs.append(record);self.counters['harvested']+=1
            if record['adopted']:
                self.counters['adopted']+=1;self.counters['output_verified']+=int(record['output'])
            else:self.rejections[decoded['reject_name']]+=1
            del self.slots[index]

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
        published_this_poll=0
        while self.pending and len(self.slots)<self.mailbox.SLOT_COUNT and published_this_poll<2:
            rid=self.pending.popleft();r=tracker.requests[rid];answer=r['reply']
            if tracker.active.get(r['resource']) is not r or r.get('canceled') or r.get('retired'):
                self.counters['inactive_or_already_advanced']+=1;continue
            if answer['status']!='found' or not 2<=len(answer['polygon_path'])<=self.mailbox.MAX_NODES:
                self.counters['not_supported_found_path']+=1;continue
            if any(e['resource']==r['resource'] for e in self.slots.values()):
                self.counters['resource_already_has_packet']+=1;continue
            index=next(i for i in range(self.mailbox.SLOT_COUNT) if i not in self.slots)
            start=time.perf_counter_ns()
            try:
                geometry=self.geometries[(r['tree'],r['cost_object'])]
                nodes_base=self.mailbox.slot_address(self.base,index)+self.mailbox.NODES
                plan=plan_module.build_plan(r,answer,geometry,nodes_base,r['map_generation'])
                packet=self.mailbox.pack_plan(plan,r,self.reader,self.base,index)
            except (ValueError,OSError,RuntimeError) as exc:
                self.counters['plan_rejected']+=1;self.report['last_plan_rejection']=str(exc);continue
            pack_us=(time.perf_counter_ns()-start)/1000;cookie=struct.unpack_from('<I',packet,4)[0]
            journal_position=self.packet_file.tell()
            write_record(self.packet_file,index,cookie,rid,packet)
            start=time.perf_counter_ns();response=self.connection.call(1,index,cookie,packet,allow_stop_rejection=True)
            if not response.get('ok'):
                h=self.reader.read(self.base,0x50)
                if (len(h)!=0x50 or struct.unpack_from('<I',h,12)[0]!=0
                    or struct.unpack_from('<I',h,0x48)[0]!=1 or struct.unpack_from('<I',h,0x4c)[0]!=1):
                    raise RuntimeError(f'publication rejected without confirmed pinned stop: {response}')
                # Native service proved the EMPTY slot was untouched. Remove
                # only this unaccepted final journal record, retain all others.
                self.packet_file.seek(journal_position);self.packet_file.truncate();self.packet_file.flush()
                self.counters['publication_raced_stop']+=1;self.stopping=True
                break
            record=dict(slot=index,cookie=cookie,request_id=rid,resource=r['resource'],node_count=plan['node_count'],
                        pack_us=pack_us,publish_rpc_us=(time.perf_counter_ns()-start)/1000,native_publish=response)
            self.publications.append(record);self.per_slot[index]+=1
            self.slots[index]=dict(request_id=rid,cookie=cookie,resource=r['resource'],plan=plan)
            self.counters['published']+=1;published_this_poll+=1;self.report['published']=True
            self.counters['peak_occupied']=max(self.counters['peak_occupied'],len(self.slots))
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
        self.stopping=True
        self.connect();self.harvest()
        self.report['publisher_pin_released']=self.connection.finish();self.done=True
        self.packet_file.close();self.proof_file.close()
        self.report.update(counters=dict(self.counters),rejection_reasons=dict(self.rejections),
            per_slot_publications=dict(self.per_slot),publications=self.publications,proofs=self.proofs,
            unharvested=[dict(slot=i,cookie=e['cookie'],request_id=e['request_id']) for i,e in self.slots.items()])
        self.save(self.out/'PUBLISHER.json',self.report)

    def abort_transport(self):
        if self.connection is not None:self.connection.abort_transport()
        self.packet_file.close();self.proof_file.close()
