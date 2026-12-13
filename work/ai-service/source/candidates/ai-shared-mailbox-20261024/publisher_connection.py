"""Ordered PWB2 mailbox operations over an existing shared mapping."""
import ctypes as C
import importlib.util
import json
from pathlib import Path
import time
import threading

HERE=Path(__file__).resolve().parent
_spec=importlib.util.spec_from_file_location('_bf2_shared_mapping',HERE/'shared_mapping.py')
shared=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(shared)
MAX_BATCH=16
_leases=set()
_lease_lock=threading.Lock()

class BatchTransportError(RuntimeError):
 def __init__(self,message,responses,unknown_from):
  super().__init__(message);self.responses=tuple(responses);self.unknown_from=unknown_from
class BatchOperationError(RuntimeError):
 def __init__(self,responses,failed_indexes):
  super().__init__('publisher rejected batch operations: '+str(failed_indexes));self.responses=tuple(responses);self.failed_indexes=tuple(failed_indexes);self.unknown_from=None

class NativeResult(C.Structure):
 _fields_=[('ok',C.c_uint32),('before',C.c_uint32),('after',C.c_uint32),('reserved',C.c_uint32),('read_calls',C.c_uint64),('read_bytes',C.c_uint64),('write_calls',C.c_uint64),('write_bytes',C.c_uint64),('error',C.c_char*192)]
assert C.sizeof(NativeResult)==240
operation=shared.access.shared_operation
operation.argtypes=(C.c_void_p,C.c_uint32,C.c_uint32,C.c_uint64,C.c_uint64,C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_void_p,C.c_void_p,C.POINTER(NativeResult))
operation.restype=None

class Connection:
 def __init__(self,allocation,out,*,exe=None,variant):
  del exe
  self.closed=self.broken=False;self.process=None;self.view=self.lease=None;self.lease_key=None
  self.out=Path(out);self.out.mkdir(parents=True,exist_ok=True);self.next_batch=1
  self.metrics=dict(protocol='PWB2',transport='shared-memory-v1',calls=0,batches=0,batch_operations_saved=0,max_batch=0,sent_bytes=0,received_bytes=0,packet_original_bytes=0,packet_wire_bytes=0,proof_original_bytes=0,proof_wire_bytes=0,packet_encode_ns=0,rejected_operations=0,remote_read_calls=0,remote_read_requested_bytes=0,remote_write_calls=0,remote_write_requested_bytes=0,shared_read_calls=0,shared_read_bytes=0,shared_write_calls=0,shared_write_bytes=0,native_operation_ns=0)
  try:
   self.view=shared.SharedView(allocation,write=True,variant=variant)
   v=self.view;self.lock_name=f'Local\\BF2AIJoint_{v.pid}_{v.ticks}'
   key=(v.pid,v.ticks,v.base)
   with _lease_lock:
    if key in _leases:raise RuntimeError('another publisher client owns this allocation')
    _leases.add(key);self.lease_key=key
   self.lease=shared.NamedMutex(f'Local\\BF2AIPublisher_{v.pid}_{v.ticks}_{v.base}',0)
   with shared.NamedMutex(self.lock_name):
    v.validate()
    if v.word(v.base+0x48)!=1:raise RuntimeError('publisher lifetime is not pinned')
  except BaseException:self.abort_transport();raise
 @staticmethod
 def _stopped(response,item):
  return item['op']==1 and item.get('allow_stop_rejection',False) and response.get('state_changed') is False and response.get('state_before')==response.get('state_after')==0 and response.get('error')=='publishing is disabled/stopping or publisher lifetime is not pinned'
 def call_many(self,operations,*,raise_on_error=True):
  if self.closed or self.broken:raise RuntimeError('publisher pipe closed or response identity uncertain')
  items=[dict(item) for item in operations]
  if not 1<=len(items)<=MAX_BATCH:raise ValueError('publisher batch must have 1..16 operations')
  for item in items:
   if set(item)-{'op','slot','cookie','packet','allow_stop_rejection'}:raise ValueError('unknown publisher operation fields')
   item.setdefault('slot',0);item.setdefault('cookie',0);op,slot,cookie=item.get('op'),item['slot'],item['cookie']
   if op not in (1,2,3,4) or any(type(x) is not int or not 0<=x<=0xFFFFFFFF for x in (slot,cookie)):raise ValueError('invalid publisher op/slot/cookie')
   if (op in (3,4) and (slot or cookie)) or (op==3 and len(items)!=1):raise ValueError('DONE must be alone; DONE/STOP require zero slot/cookie')
   if op==1:
    if not isinstance(item.get('packet'),bytes) or len(item['packet'])!=65536:raise ValueError('publisher input must be exact immutable 64KiB bytes')
   elif item.get('packet'):raise ValueError('packet supplied for non-publish opcode')
  batch=self.next_batch;self.next_batch+=1;responses=[]
  self.metrics['calls']+=len(items);self.metrics['batches']+=1;self.metrics['batch_operations_saved']+=len(items)-1;self.metrics['max_batch']=max(self.metrics['max_batch'],len(items))
  self.metrics['packet_original_bytes']+=sum(65536 for item in items if item['op']==1)
  try:
   for index,item in enumerate(items):
    v=self.view
    with shared.NamedMutex(self.lock_name):
     if not v.alive():raise RuntimeError('publisher target process ended')
     result=NativeResult();proof=C.create_string_buffer(65536) if item['op']==2 else None
     packet=item.get('packet');packet_pointer=C.c_char_p(packet) if packet is not None else None
     start=time.perf_counter_ns()
     operation(v.address,shared.MAPPING_SIZE,v.pid,v.ticks,v.nonce,v.base,v.variant,item['op'],item['slot'],item['cookie'],packet_pointer,proof,C.byref(result))
     self.metrics['native_operation_ns']+=time.perf_counter_ns()-start
    before=None if result.before==0xFFFFFFFF else result.before;after=None if result.after==0xFFFFFFFF else result.after
    response=dict(protocol='PWB2',batch_id=batch,index=index,count=len(items),ok=bool(result.ok),op=item['op'],slot=item['slot'],cookie=item['cookie'],state_before=before,state_after=after,state_changed=None if before is None or after is None else before!=after,remote_io=dict(read_calls=0,read_requested_bytes=0,write_calls=0,write_requested_bytes=0),shared_io=dict(read_calls=result.read_calls,read_bytes=result.read_bytes,write_calls=result.write_calls,write_bytes=result.write_bytes))
    if result.error:response['error']=result.error.decode('utf-8','replace')
    if item['op']==2 and result.ok:response['proof']=proof.raw;self.metrics['proof_original_bytes']+=65536
    if item['op']==3 and result.ok:response['publisher_done']=True
    for name in ('read_calls','read_bytes','write_calls','write_bytes'):self.metrics['shared_'+name]+=getattr(result,name)
    responses.append(response)
  except BaseException as exc:
   self.broken=True;raise BatchTransportError(str(exc),responses,len(responses)) from exc
  failed=[i for i,(item,response) in enumerate(zip(items,responses)) if not response['ok'] and not self._stopped(response,item)]
  self.metrics['rejected_operations']+=len(failed)
  if failed and raise_on_error:raise BatchOperationError(responses,failed)
  return responses
 def call(self,op,slot=0,cookie=0,packet=b'',allow_stop_rejection=False):return self.call_many([dict(op=op,slot=slot,cookie=cookie,packet=packet,allow_stop_rejection=allow_stop_rejection)])[0]
 def _save(self):(self.out/'PUBLISHER_TRANSPORT.json').write_text(json.dumps(self.metrics,indent=2),encoding='utf-8')
 def _close(self):
  if self.lease:self.lease.close();self.lease=None
  if self.lease_key is not None:
   with _lease_lock:_leases.discard(self.lease_key)
   self.lease_key=None
  if self.view:self.view.close();self.view=None
  self.closed=True;self._save()
 def finish(self):
  response=self.call(3);self._close();return response
 def abort_transport(self):
  # Retain PIN on any uncertain/aborted operation; the original independent
  # owner recovery path decides whether standalone DONE is safe.
  self.broken=True;self._close()
