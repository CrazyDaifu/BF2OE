"""Bounded CLJ2/RES5 cluster cut service; no live memory access."""
from pathlib import Path
import importlib.util
import queue
import struct
import time
_transport_spec=importlib.util.spec_from_file_location('_cluster_cut_transport',Path(__file__).with_name('transport.py'))
_transport=importlib.util.module_from_spec(_transport_spec);_transport_spec.loader.exec_module(_transport)
Clock,MAX_FRAME,legacy,echo,encode,decode_result=(_transport.Clock,_transport.MAX_FRAME,_transport.legacy,_transport.echo,_transport.encode,_transport.decode_result)

encode_batch=_transport.encode_batch

class Service(legacy.Service):
 def __init__(self,exe,graph,threads,graph_generation,clock):
  if type(threads) is not int or not 1<=threads<=4:raise ValueError('compute thread cap 1..4')
  if not Path(exe).name.lower().startswith('cluster'):raise ValueError('overlay Service only accepts cluster worker; retain original local Service')
  with Path(graph).open('rb') as file:header=file.read(32)
  if len(header)!=32 or header[:8]!=b'CASTAR01':raise ValueError('cluster owned graph header')
  self.cluster_count=struct.unpack_from('<I',header,8)[0]
  if not 1<=self.cluster_count<=65535 or struct.unpack_from('<Q',header,24)[0]!=graph_generation:raise ValueError('cluster graph identity/count')
  super().__init__(exe,graph,threads,graph_generation,clock)
 def _read(self):
  try:
   while True:
    size=struct.unpack('<I',self._exact(4))[0]
    if not 4<=size<=MAX_FRAME:raise ValueError('binary response frame size')
    raw=self._exact(size);received=self.clock.sample();self.response_bytes+=size+4
    if self.ready_value is None:
     if len(raw)!=20:raise ValueError('binary READY frame length')
     tag,lane,threads,generation=struct.unpack('<4sIIQ',raw)
     if (tag,lane,threads,generation)!=(b'RDY1',2,self.threads,self.graph_generation):raise ValueError('binary worker READY mismatch')
     self.ready_value=dict(ready=True,schema=5,transport='binary-cluster-cut-v5',lane='cluster',actual_threads=threads,graph_generation=generation);self.ready.set()
    elif raw[:4]==b'BYE1':
     if len(raw)!=12 or struct.unpack_from('<Q',raw,4)[0]!=self.completed or self._pending or not self.finishing:raise ValueError('binary BYE acknowledgement mismatch')
     if self.process.stdout.read(1):raise ValueError('worker emitted bytes after BYE')
     self.acknowledged=True;return
    else:
     start=time.perf_counter_ns()
     with self._lock:
      result=decode_result(raw,self._pending,self.threads,self.graph_generation,self.cluster_count)
      del self._pending[result['batch_id']];self.completed+=1
     self.decode_ns+=time.perf_counter_ns()-start;self.outputs.put(dict(result=result,received=received))
  except BaseException as exc:self.errors.put(f'{type(exc).__name__}: {exc}')
  finally:self.ready.set()
 def submit(self,batch_id,jobs):
  self.check()
  if self.closed or self.finishing:raise RuntimeError('binary service no longer accepts requests')
  start=time.perf_counter_ns();copies,payload=encode_batch(batch_id,self.graph_generation,jobs,self.cluster_count);self.encode_ns+=time.perf_counter_ns()-start
  with self._lock:
   if batch_id in self._pending:raise ValueError('duplicate in-flight batch identity')
   if len(self._pending)>=64:self.dropped+=len(jobs);return False
   self._pending[batch_id]=copies
   try:self.inputs.put_nowait(payload)
   except queue.Full:del self._pending[batch_id];self.dropped+=len(jobs);return False
   self.sent+=1
  return True
 def metrics(self):
  out=super().metrics();out['transport']='binary-cluster-cut-v5';return out
