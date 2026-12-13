"""CLJ2/RES2 cluster overlay transport. Local workers use the old Service."""
import importlib.util
from pathlib import Path
import queue
import struct
import time

HERE=Path(__file__).resolve().parent
_spec=importlib.util.spec_from_file_location('_legacy_worker_transport',HERE.parent/'ai-worker-transport-20261024/service.py')
legacy=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(legacy)
Clock=legacy.Clock
MAX_FRAME=legacy.MAX_FRAME

def echo(job):
 out=legacy.echo(job,2)
 revision=job['input_revision'];overlay=job['enabled_overlay']
 if type(revision) is not int or not 1<=revision<=0xFFFFFFFF:raise ValueError('input_revision must be nonzero uint32')
 if type(overlay) is not list or any(type(v) is not int or v not in (0,1) for v in overlay):raise ValueError('enabled_overlay must be a list of integer 0/1')
 out.update(input_revision=revision,enabled_overlay=list(overlay));return out

def encode(batch_id,generation,jobs,cluster_count):
 if type(batch_id) is not int or not 0<batch_id<=0xFFFFFFFFFFFFFFFF or type(generation) is not int or not 0<generation<=0xFFFFFFFFFFFFFFFF or len(jobs)>100000:raise ValueError('batch identity/count')
 if type(cluster_count) is not int or not 1<=cluster_count<=65535:raise ValueError('cluster count')
 size=24+(68+cluster_count)*len(jobs)
 if size>MAX_FRAME:raise ValueError('request frame too large')
 payload=bytearray(struct.pack('<4sQQI',b'CLJ2',batch_id,generation,len(jobs)))
 for job in jobs:
  j=echo(job)
  if len(j['enabled_overlay'])!=cluster_count:raise ValueError('enabled_overlay length must equal graph clusters')
  if any(type(j[k]) is not int or not 0<j[k]<=0xFFFFFFFFFFFFFFFF for k in ('request_id','generation')):raise ValueError('request identity')
  payload+=struct.pack('<QQII6I5I',j['request_id'],j['generation'],j['start'],j['goal'],*j['xyz_bits'],j['selector'],j['max_iterations'],j['max_depth'],j['input_revision'],cluster_count)
  payload+=bytes(j['enabled_overlay'])
 return struct.pack('<I',len(payload))+payload

def decode_result(raw,pending,threads,graph_generation,cluster_count):
 d=legacy.Decoder(raw)
 tag,lane,batch,generation,actual_threads,ms,published_tsc,published_aux,count=d.values('<4sIQQIdQII')
 if (tag,lane,generation,actual_threads)!=(b'RES2',2,graph_generation,threads):raise ValueError('overlay response lane/version/generation/thread identity mismatch')
 jobs=pending.get(batch)
 if jobs is None or count!=len(jobs):raise ValueError('unknown/duplicate response batch or result count mismatch')
 results=[]
 for job in jobs:
  rid,request_generation,revision=d.values('<QQI')
  if (rid,request_generation,revision)!=(job['request_id'],job['generation'],job['input_revision']):raise ValueError('overlay result request/revision identity mismatch')
  answer={k:v for k,v in job.items() if k!='enabled_overlay'};answer['status']=d.text()
  values=d.values('<QQQQII');answer.update(zip(('expansions','updates','reopens','finished_tsc','finished_aux','counter'),values))
  answer['cluster_path']=d.vector(65535);answer['incoming_portals']=d.vector(65535)
  answer['read_indices']={k:d.vector(cluster_count if k in ('clusters','enabled') else 10000000) for k in ('clusters','portals','weights','enabled')}
  enabled=answer['read_indices']['enabled']
  if enabled!=sorted(set(enabled)) or any(i>=cluster_count for i in enabled):raise ValueError('enabled read set bounds/order')
  n=d.scalar('I')
  if n!=len(answer['cluster_path']) or n!=len(answer['incoming_portals']) or n*20>len(raw)-d.offset:raise ValueError('cluster node count/size mismatch')
  answer['node_words']=[p|(i<<16) for p,i in zip(answer['cluster_path'],answer['incoming_portals'])];answer['nodes']=[]
  for p,incoming in zip(answer['cluster_path'],answer['incoming_portals']):
   g,f,depth=d.values('<ddI');answer['nodes'].append(dict(cluster=p,incoming=incoming,g=g,f=f,depth=depth))
  results.append(answer)
 d.done()
 return dict(schema=2,algorithm='cluster-owned-globalmin-fifo-double-overlay',batch_id=batch,actual_threads=threads,host_wall_ms=ms,graph_generation=generation,published_tsc=published_tsc,published_aux=published_aux,results=results)

class Service(legacy.Service):
 def __init__(self,exe,graph,threads,graph_generation,clock):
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
     self.ready_value=dict(ready=True,schema=2,transport='binary-overlay-v2',lane='cluster',actual_threads=threads,graph_generation=generation);self.ready.set()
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
  start=time.perf_counter_ns();copies=[echo(j) for j in jobs];payload=encode(batch_id,self.graph_generation,copies,self.cluster_count);self.encode_ns+=time.perf_counter_ns()-start
  with self._lock:
   if batch_id in self._pending:raise ValueError('duplicate in-flight batch identity')
   if len(self._pending)>=64:self.dropped+=len(jobs);return False
   self._pending[batch_id]=copies
   try:self.inputs.put_nowait(payload)
   except queue.Full:del self._pending[batch_id];self.dropped+=len(jobs);return False
   self.sent+=1
  return True
 def metrics(self):
  out=super().metrics();out['transport']='binary-overlay-v2';return out
