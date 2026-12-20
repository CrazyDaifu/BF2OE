"""CLJ2/RES5: full request echo plus a bounded independent cut bitmap."""
import importlib.util
from pathlib import Path
import queue
import struct
import time

HERE=Path(__file__).resolve().parent
_spec=importlib.util.spec_from_file_location('_cluster_cut_legacy_worker_transport',HERE.parent/'ai-worker-transport-20261024/service.py')
legacy=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(legacy)
Clock=legacy.Clock
MAX_FRAME=legacy.MAX_FRAME

def echo(job):
 out=legacy.echo(job,2)
 revision=job['input_revision'];overlay=job['enabled_overlay']
 if type(revision) is not int or not 1<=revision<=0xFFFFFFFF:raise ValueError('input_revision must be nonzero uint32')
 if type(overlay) is not list:raise ValueError('enabled_overlay must be a list of integer 0/1')
 overlay=overlay.copy()
 for value in overlay:
  if type(value) is not int or value not in (0,1):raise ValueError('enabled_overlay must be a list of integer 0/1')
 out.update(input_revision=revision,enabled_overlay=overlay);return out

def encode(batch_id,generation,jobs,cluster_count):
 return _encode(batch_id,generation,jobs,cluster_count,None)

def encode_batch(batch_id,generation,jobs,cluster_count):
 # Keep the same validated snapshot for wire encoding and response identity checks.
 copies=[]
 payload=_encode(batch_id,generation,jobs,cluster_count,copies)
 return copies,payload

def _encode(batch_id,generation,jobs,cluster_count,copies):
 if type(batch_id) is not int or not 0<batch_id<=0xFFFFFFFFFFFFFFFF or type(generation) is not int or not 0<generation<=0xFFFFFFFFFFFFFFFF or len(jobs)>100000:raise ValueError('batch identity/count')
 if type(cluster_count) is not int or not 1<=cluster_count<=65535:raise ValueError('cluster count')
 size=24+(68+cluster_count)*len(jobs)
 if size>MAX_FRAME:raise ValueError('request frame too large')
 payload=bytearray(struct.pack('<4sQQI',b'CLJ2',batch_id,generation,len(jobs)))
 for job in jobs:
  j=echo(job)
  if copies is not None:copies.append(j)
  if len(j['enabled_overlay'])!=cluster_count:raise ValueError('enabled_overlay length must equal graph clusters')
  if any(type(j[k]) is not int or not 0<j[k]<=0xFFFFFFFFFFFFFFFF for k in ('request_id','generation')):raise ValueError('request identity')
  payload+=struct.pack('<QQII6I5I',j['request_id'],j['generation'],j['start'],j['goal'],*j['xyz_bits'],j['selector'],j['max_iterations'],j['max_depth'],j['input_revision'],cluster_count)
  payload+=bytes(j['enabled_overlay'])
 return struct.pack('<I',len(payload))+payload

def decode_result(raw,pending,threads,graph_generation,cluster_count):
 d=legacy.Decoder(raw)
 tag,lane,batch,generation,actual_threads,ms,published_tsc,published_aux,count=d.values('<4sIQQIdQII')
 if (tag,lane,generation,actual_threads)!=(b'RES5',2,graph_generation,threads):raise ValueError('cut response lane/version/generation/thread identity mismatch')
 jobs=pending.get(batch)
 if jobs is None or count!=len(jobs):raise ValueError('unknown/duplicate response batch or result count mismatch')
 results=[]
 for job in jobs:
  rid,request_generation,revision=d.values('<QQI')
  if (rid,request_generation,revision)!=(job['request_id'],job['generation'],job['input_revision']):raise ValueError('overlay result request/revision identity mismatch')
  values=d.values('<12I')
  supplied=dict(start=values[0],goal=values[1],xyz_bits=list(values[2:8]),selector=values[8],max_iterations=values[9],max_depth=values[10])
  overlay_count=values[11]
  if overlay_count!=cluster_count or overlay_count>len(raw)-d.offset:raise ValueError('cut response overlay echo length')
  supplied['enabled_overlay']=list(raw[d.offset:d.offset+overlay_count]);d.offset+=overlay_count
  if any(supplied[k]!=job[k] for k in supplied):raise ValueError('cut response full input echo mismatch')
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
  node_count,member_count,edge_count,bitmap_bytes=d.values('<4I')
  if bitmap_bytes>1024 or bitmap_bytes>len(raw)-d.offset:raise ValueError('cut bitmap byte bounds')
  bitmap=raw[d.offset:d.offset+bitmap_bytes];d.offset+=bitmap_bytes
  answer.update(cut_node_count=node_count,cut_member_count=member_count,cut_edge_count=edge_count,cut_bitmap_hex=bitmap.hex())
  validate_cut(answer,job,cluster_count)
  results.append(answer)
 d.done()
 return dict(schema=5,algorithm='cluster-owned-globalmin-fifo-double-overlay-bounded-cut',batch_id=batch,actual_threads=threads,host_wall_ms=ms,graph_generation=generation,published_tsc=published_tsc,published_aux=published_aux,results=results)

def validate_cut(answer,job,cluster_count):
 """Shape/identity checks only; graph closure is independently checked by host/owner."""
 n,m,e=answer['cut_node_count'],answer['cut_member_count'],answer['cut_edge_count']
 bits=bytes.fromhex(answer['cut_bitmap_hex'])
 if answer['status']!='unreachable_cut':
  if n or m or e or bits:raise ValueError('non-cut result has a certificate')
  return
 if (n!=cluster_count or not 1<=n<=8192 or not 1<=m<n or e>65536 or len(bits)!=(n+7)//8
     or not 0<=job['start']<n or not 0<=job['goal']<n or job['start']==job['goal']):
  raise ValueError('cut certificate bounds/endpoints')
 if (not bits[job['start']//8]&(1<<(job['start']%8)) or bits[job['goal']//8]&(1<<(job['goal']%8))
     or not job['enabled_overlay'][job['goal']] or sum(x.bit_count() for x in bits)!=m
     or (n%8 and bits[-1]>>(n%8))):raise ValueError('cut membership/overlay mismatch')
 if any(answer[k] for k in ('nodes','cluster_path','incoming_portals','node_words')):raise ValueError('cut cannot contain a successful path')

