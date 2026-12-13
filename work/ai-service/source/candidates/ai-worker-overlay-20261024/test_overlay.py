"""Short owned-geometry, persistent-worker and strict-wire checks."""
import json
from pathlib import Path
import struct
import subprocess
import time
import service
import qualification

HERE=Path(__file__).resolve().parent
OUT=HERE/'fixture-results'/str(time.time_ns());OUT.mkdir(parents=True)
GRAPH=OUT/'graph.bin'
def graph():
 raw=bytearray(struct.pack('<8s4IQ',b'CASTAR01',3,4,1,0,7))
 # Static enabled deliberately zero: only each request overlay may decide it.
 for first,degree in ((0,1),(1,2),(3,1)):raw+=struct.pack('<IIHHHBB',0xCDCDCDCD,0xCCCCCCCC,first,degree,0,0,0xCD)
 for x,dst,poly in ((0,1,10),(0,0,10),(10,2,20),(10,1,20)):raw+=struct.pack('<3fHHI',x,0,0,dst,0xCDCD,poly)
 raw+=struct.pack('<f',10);GRAPH.write_bytes(raw)
def job(index,middle=1,goal=1):
 return dict(request_id=index,generation=index+100,start=0,goal=2,xyz_bits=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0))),selector=0,max_iterations=0,max_depth=0xFFFFFFFF,input_revision=index,enabled_overlay=[1,middle,goal])
def wait(worker,count):
 out=[];until=time.monotonic()+8
 while len(out)<count and time.monotonic()<until:
  out.extend(worker.drain())
  if len(out)<count:time.sleep(.001)
 assert len(out)==count,(len(out),count);return out
def persistent():
 w=service.Service(HERE/'cluster_worker.exe',GRAPH,4,7,service.Clock())
 try:
  sequential=[]
  for i,middle in enumerate((1,0,1),1):
   assert w.submit(i,[job(i,middle)]);r=wait(w,1)[0]['result']['results'][0]
   assert r['input_revision']==i and r['status']==('found' if middle else 'disconnected')
   if middle:assert r['cluster_path']==[0,1,2] and r['read_indices']['enabled']==[0,1,2]
   else:assert r['read_indices']['enabled']==[1] and r['read_indices']['clusters']==[0]
   sequential.append(dict(revision=i,status=r['status'],enabled_reads=r['read_indices']['enabled']))
  jobs=[job(100+i,1 if i%3!=1 else 0,1 if i%3!=2 else 0) for i in range(36)]
  assert w.submit(4,jobs)
  # A caller changing its input after submit cannot mutate a queued owned job.
  jobs[0]['enabled_overlay'][1]=0;jobs[0]['input_revision']=999
  results=wait(w,1)[0]['result']['results'];assert len(results)==36
  for i,r in enumerate(results):
   assert r['input_revision']==100+i and r['request_id']==100+i
   assert r['status']==('found' if i%3==0 else 'disconnected')
   assert r['read_indices']['enabled']==([1] if i%3==1 else [0,1,2])
  sent=w.sent;bad=[]
  for key,value in [('input_revision',0),('input_revision',2**32),('input_revision',True),('enabled_overlay',[1,1]),('enabled_overlay',[1,2,1]),('enabled_overlay',[1,True,1]),('enabled_overlay',bytes([1,1,1]))]:
   j=job(400);j[key]=value
   try:w.submit(20,[j]);assert False,(key,value)
   except (ValueError,TypeError):bad.append(key)
  assert w.sent==sent and not w._pending
  w.finish();return dict(passed=True,sequential=sequential,isolated_jobs=len(results),threads=4,client_rejected_shapes=len(bad),metrics=w.metrics())
 finally:
  if not w.closed:w.abort()
def frames(raw):
 out=[]
 while raw:
  n=struct.unpack_from('<I',raw)[0];out.append(raw[4:4+n]);raw=raw[4+n:]
 return out
def native_wire():
 valid=service.encode(1,7,[job(1)],3);cases={}
 variants={}
 x=bytearray(valid);x[4:8]=b'CLJB';variants['old_request_tag']=bytes(x)
 x=bytearray(valid);struct.pack_into('<I',x,88,0);variants['zero_revision']=bytes(x)
 x=bytearray(valid);struct.pack_into('<I',x,92,0);variants['zero_overlay_count']=bytes(x)
 x=bytearray(valid);struct.pack_into('<I',x,92,2);variants['wrong_overlay_count']=bytes(x)
 x=bytearray(valid);x[97]=2;variants['non_boolean_byte']=bytes(x)
 variants['truncated_overlay']=valid[:-1]
 x=bytearray(valid+b'X');struct.pack_into('<I',x,0,len(x)-4);variants['trailing_byte']=bytes(x)
 for name,raw in variants.items():
  p=subprocess.run([str(HERE/'cluster_worker.exe'),'--serve-binary',str(GRAPH),'2'],input=raw,capture_output=True,timeout=8)
  assert p.returncode and p.stderr and [f[:4] for f in frames(p.stdout)]==[b'RDY1'],name
  cases[name]=p.stderr.decode().strip()
 good=subprocess.run([str(HERE/'cluster_worker.exe'),'--serve-binary',str(GRAPH),'2'],input=valid+struct.pack('<I',4)+b'QUIT',capture_output=True,timeout=8)
 assert good.returncode==0;raw=frames(good.stdout);assert [r[:4] for r in raw]==[b'RDY1',b'RES2',b'BYE1']
 pending={1:[service.echo(job(1))]};decoded=service.decode_result(raw[1],pending,2,7,3);assert decoded['results'][0]['input_revision']==1
 bad=bytearray(raw[1]);struct.pack_into('<I',bad,68,2)
 try:service.decode_result(bytes(bad),pending,2,7,3);assert False
 except ValueError as exc:assert 'revision' in str(exc)
 try:service.decode_result(b'RES1'+raw[1][4:],pending,2,7,3);assert False
 except ValueError as exc:assert 'version' in str(exc)
 return dict(passed=True,rejected=cases,response_revision_checked=True,old_result_tag_rejected=True)
if __name__=='__main__':
 graph();result=dict(passed=True,identity=qualification.identity(),persistent=persistent(),wire=native_wire())
 (OUT/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(OUT)
