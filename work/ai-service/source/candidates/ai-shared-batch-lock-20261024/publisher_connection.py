"""Dirty-page publish/full proofs, with one persistent mutex and one lock per batch."""
import ctypes as C
import importlib.util
import json
from pathlib import Path
import time
import threading
import struct

HERE=Path(__file__).resolve().parent
_spec=importlib.util.spec_from_file_location('_bf2_shared_mapping_batch_lock',HERE/'shared_mapping.py')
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
 _fields_=[('ok',C.c_uint32),('before',C.c_uint32),('after',C.c_uint32),('reserved',C.c_uint32),('read_calls',C.c_uint64),('read_bytes',C.c_uint64),('write_calls',C.c_uint64),('write_bytes',C.c_uint64),('error',C.c_char*192),
  *[(name,C.c_uint64) for name in ('compared_pages','copied_pages','packet_copy_bytes','packet_requested_bytes','proof_copy_bytes','proof_requested_bytes','full_publish','shadow_hit','shadow_rejected')],
  *[(name,C.c_uint32) for name in ('fault_code','fault_offset','fault_size','partial_write')]]
assert C.sizeof(NativeResult)==328
operation=shared.access.shared_operation_slices
operation.argtypes=(C.c_void_p,C.c_uint32,C.c_uint32,C.c_uint64,C.c_uint64,C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_void_p,C.c_void_p,C.c_void_p,C.POINTER(NativeResult))
operation.restype=None
bounded_operation=shared.access.shared_operation_receipt_v1
bounded_operation.argtypes=operation.argtypes[:-1]+(C.c_uint32,C.c_uint32,C.POINTER(NativeResult))
bounded_operation.restype=None

class Connection:
 def __init__(self,allocation,out,*,exe=None,variant):
  del exe
  self.closed=self.broken=False;self.process=None;self.view=self.lease=self.operation_lock=None;self.lease_key=None
  self.out=Path(out);self.out.mkdir(parents=True,exist_ok=True);self.next_batch=1
  self._shadows={}
  self.metrics=dict(protocol='PWB2',transport='shared-memory-v1',calls=0,batches=0,batch_operations_saved=0,max_batch=0,sent_bytes=0,received_bytes=0,packet_original_bytes=0,packet_wire_bytes=0,proof_original_bytes=0,proof_wire_bytes=0,packet_encode_ns=0,rejected_operations=0,remote_read_calls=0,remote_read_requested_bytes=0,remote_write_calls=0,remote_write_requested_bytes=0,shared_read_calls=0,shared_read_bytes=0,shared_write_calls=0,shared_write_bytes=0,native_operation_ns=0)
  self.metrics.update(copy_policy='dirty-page-v1-full-proof',publish_compared_pages=0,publish_copied_pages=0,publish_payload_bytes=0,publish_payload_requested_bytes=0,
   full_proof_read_bytes=0,full_proof_requested_bytes=0,publish_full_attempts=0,publish_full_count=0,publish_sparse_count=0,shadow_hits=0,shadow_header_rejections=0,
   shadow_invalidations=0,local_copy_faults=0,partial_write_failures=0,copy_fault_bytes_unknown=False)
  self.metrics.update(lock_policy='persistent-handle-bounded-batch-v1',operation_mutex_create_calls=0,operation_mutex_handles_created=0,
   operation_mutex_wait_calls=0,operation_mutex_acquired=0,operation_mutex_release_calls=0,operation_mutex_released=0,
   operation_mutex_close_calls=0,operation_mutex_handles_closed=0,operation_mutex_timeouts=0,operation_mutex_abandoned=0)
  try:
   self.view=shared.SharedView(allocation,write=True,variant=variant)
   self.packet_size=shared.slot_size(variant)
   v=self.view;self.lock_name=f'Local\\BF2AIJoint_{v.pid}_{v.ticks}'
   key=(v.pid,v.ticks,v.base)
   with _lease_lock:
    if key in _leases:raise RuntimeError('another publisher client owns this allocation')
    _leases.add(key);self.lease_key=key
   self.lease=shared.NamedMutex(f'Local\\BF2AIPublisher_{v.pid}_{v.ticks}_{v.base}',0)
   self.operation_lock=shared.OperationMutex(self.lock_name,self.metrics)
   with self.operation_lock:
    v.validate()
    raw_mode=v.read(v.base+0x1800,32)
    self.product_mode=raw_mode[:4]==b'AIM1'
    self.debug=True
    if self.product_mode:
     magic,version,debug,size,nonce,reserved1,reserved2=struct.unpack('<4IQ2I',raw_mode)
     if version!=1 or debug not in (0,1) or size!=1024 or nonce!=v.nonce or reserved1 or reserved2:raise RuntimeError('fresh product mode descriptor mismatch')
     self.debug=bool(debug)
     self.metrics.update(copy_policy='dirty-page-v1-full-proof' if self.debug else 'bounded-receipt-v1-conservative-full-publish',validation_mode='debug-full' if self.debug else 'normal-compact',compact_receipts=0,compact_receipt_bytes=0)
    if v.word(v.base+0x48)!=1:raise RuntimeError('publisher lifetime is not pinned')
  except BaseException as exc:
   # Keep the partially constructed owner reachable for caller cleanup. A log
   # failure during close must not replace the original initialization error.
   exc.publisher_connection=self
   try:self.abort_transport()
   except BaseException as cleanup:exc.publisher_transport_cleanup_error=str(cleanup)
   raise
 @property
 def transport_closed(self):
  return (self.closed and self.process is None and self.view is None and
   self.lease is None and self.operation_lock is None and self.lease_key is None)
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
    if not isinstance(item.get('packet'),bytes) or len(item['packet'])!=self.packet_size:raise ValueError('publisher input must be exact immutable 64KiB bytes')
   elif item.get('packet'):raise ValueError('packet supplied for non-publish opcode')
  batch=self.next_batch;self.next_batch+=1;responses=[]
  self.metrics['calls']+=len(items);self.metrics['batches']+=1;self.metrics['batch_operations_saved']+=len(items)-1;self.metrics['max_batch']=max(self.metrics['max_batch'],len(items))
  self.metrics['packet_original_bytes']+=sum(self.packet_size for item in items if item['op']==1)
  try:
   with self.operation_lock:
    for index,item in enumerate(items):
     v=self.view
     if not v.alive():raise RuntimeError('publisher target process ended')
     result=NativeResult();proof_size=self.packet_size if self.debug else 1024;proof=C.create_string_buffer(proof_size) if item['op']==2 else None
     packet=item.get('packet');packet_pointer=C.c_char_p(packet) if packet is not None else None
     shadow=self._shadows.get(item['slot']) if item['op']==1 else None
     start=time.perf_counter_ns()
     arguments=(v.address,shared.MAPPING_SIZE,v.pid,v.ticks,v.nonce,v.base,v.variant,item['op'],item['slot'],item['cookie'],packet_pointer,C.c_char_p(shadow) if shadow is not None else None,proof)
     if self.product_mode:bounded_operation(*arguments,proof_size,int(self.debug),C.byref(result))
     else:operation(*arguments,C.byref(result))
     self.metrics['native_operation_ns']+=time.perf_counter_ns()-start
     before=None if result.before==0xFFFFFFFF else result.before;after=None if result.after==0xFFFFFFFF else result.after
     response=dict(protocol='PWB2',batch_id=batch,index=index,count=len(items),ok=bool(result.ok),op=item['op'],slot=item['slot'],cookie=item['cookie'],state_before=before,state_after=after,state_changed=None if before is None or after is None else before!=after,remote_io=dict(read_calls=0,read_requested_bytes=0,write_calls=0,write_requested_bytes=0),shared_io=dict(read_calls=result.read_calls,read_bytes=result.read_bytes,write_calls=result.write_calls,write_bytes=result.write_bytes))
     if result.error:response['error']=result.error.decode('utf-8','replace')
     response['copy_io']=dict(compared_pages=result.compared_pages,copied_pages=result.copied_pages,packet_copy_bytes=result.packet_copy_bytes,
      packet_requested_bytes=result.packet_requested_bytes,proof_copy_bytes=result.proof_copy_bytes,proof_requested_bytes=result.proof_requested_bytes,
      full_publish=bool(result.full_publish),shadow_hit=bool(result.shadow_hit),shadow_rejected=bool(result.shadow_rejected),
      fault_code=result.fault_code,fault_offset=result.fault_offset,fault_size=result.fault_size,partial_write_possible=bool(result.partial_write))
     if item['op']==2 and result.ok:
      if self.debug:
       response['proof']=proof.raw;self.metrics['proof_original_bytes']+=self.packet_size
       owned=bytearray(proof.raw);owned[:4]=b'\x00'*4;self._shadows[item['slot']]=bytes(owned)
      else:
       response['receipt']=proof.raw;self.metrics['compact_receipts']+=1;self.metrics['compact_receipt_bytes']+=1024
       self._shadows.pop(item['slot'],None)
     elif item['op']==1 and result.ok:self._shadows.pop(item['slot'],None)
     elif not result.ok or item['op'] in (3,4):
      self.metrics['shadow_invalidations']+=len(self._shadows);self._shadows.clear()
     if item['op']==3 and result.ok:response['publisher_done']=True
     for name in ('read_calls','read_bytes','write_calls','write_bytes'):self.metrics['shared_'+name]+=getattr(result,name)
     for field,name in (('compared_pages','publish_compared_pages'),('copied_pages','publish_copied_pages'),('packet_copy_bytes','publish_payload_bytes'),
       ('packet_requested_bytes','publish_payload_requested_bytes'),('proof_copy_bytes','full_proof_read_bytes'),('proof_requested_bytes','full_proof_requested_bytes'),
       ('full_publish','publish_full_attempts'),('shadow_hit','shadow_hits'),('shadow_rejected','shadow_header_rejections')):self.metrics[name]+=getattr(result,field) if self.debug or field not in ('proof_copy_bytes','proof_requested_bytes') else 0
     self.metrics['publish_full_count']+=int(item['op']==1 and bool(result.ok) and bool(result.full_publish))
     self.metrics['publish_sparse_count']+=int(item['op']==1 and bool(result.ok) and not bool(result.full_publish))
     self.metrics['local_copy_faults']+=int(bool(result.fault_code));self.metrics['partial_write_failures']+=int(bool(result.partial_write))
     self.metrics['copy_fault_bytes_unknown']|=bool(result.fault_code)
     responses.append(response)
     if result.fault_code:raise RuntimeError('local shared copy fault; connection requires cooperative recovery')
  except BaseException as exc:
   self.broken=True;self.metrics['shadow_invalidations']+=len(self._shadows);self._shadows.clear()
   raise BatchTransportError(str(exc),responses,len(responses)-1 if responses and responses[-1]['copy_io']['fault_code'] else len(responses)) from exc
  failed=[i for i,(item,response) in enumerate(zip(items,responses)) if not response['ok'] and not self._stopped(response,item)]
  self.metrics['rejected_operations']+=len(failed)
  if failed and raise_on_error:raise BatchOperationError(responses,failed)
  return responses
 def call(self,op,slot=0,cookie=0,packet=b'',allow_stop_rejection=False):return self.call_many([dict(op=op,slot=slot,cookie=cookie,packet=packet,allow_stop_rejection=allow_stop_rejection)])[0]
 def _save(self):(self.out/'PUBLISHER_TRANSPORT.json').write_text(json.dumps(self.metrics,indent=2),encoding='utf-8')
 def _close(self):
  self.metrics['shadow_invalidations']+=len(self._shadows);self._shadows.clear()
  failure=None
  if self.operation_lock:
   try:self.operation_lock.close()
   except BaseException as exc:failure=exc
   else:self.operation_lock=None
  if self.lease:
   try:self.lease.close()
   except BaseException as exc:
    if failure is None:failure=exc
   else:self.lease=None
  if self.lease_key is not None:
   with _lease_lock:_leases.discard(self.lease_key)
   self.lease_key=None
  if self.view:
   try:self.view.close()
   except BaseException as exc:
    if failure is None:failure=exc
   else:self.view=None
  self.closed=True
  try:self._save()
  except BaseException as diagnostic:
   if failure is None:raise
   failure.publisher_transport_diagnostic_error=str(diagnostic)
  if failure is not None:raise failure
 def finish(self):
  response=self.call(3);self._close();return response
 def abort_transport(self):
  # Retain PIN on any uncertain/aborted operation; the original independent
  # owner recovery path decides whether standalone DONE is safe.
  self.broken=True;self._close()
