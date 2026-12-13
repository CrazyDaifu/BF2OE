"""Real x86 helper/fixture allocation only. Never discovers or opens BF2."""
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import random
import struct
import subprocess
import time
import publisher_connection as wire
import qualification

HERE=Path(__file__).resolve().parent
OUT=HERE/'fixture-results'/str(time.time_ns());OUT.mkdir(parents=True)
kernel=ctypes.WinDLL('kernel32',use_last_error=True)
kernel.OpenProcess.argtypes=(wintypes.DWORD,wintypes.BOOL,wintypes.DWORD);kernel.OpenProcess.restype=wintypes.HANDLE
kernel.ReadProcessMemory.argtypes=(wintypes.HANDLE,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t));kernel.ReadProcessMemory.restype=wintypes.BOOL
kernel.WriteProcessMemory.argtypes=kernel.ReadProcessMemory.argtypes;kernel.WriteProcessMemory.restype=wintypes.BOOL
kernel.CloseHandle.argtypes=(wintypes.HANDLE,)

class Fixture:
 def __init__(self,lane):
  self.lane=lane;self.variant=26 if lane=='local' else 29
  self.process=subprocess.Popen([str(HERE/'fixture_allocation.exe'),str(self.variant)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
  self.allocation=json.loads(self.process.stdout.readline());assert self.allocation['allocation_base']>=0x80000000
  self.handle=kernel.OpenProcess(0x38,False,self.allocation['pid']);assert self.handle
  self.base=self.allocation['allocation_base']
 def read(self,offset,size):
  out=ctypes.create_string_buffer(size);got=ctypes.c_size_t();assert kernel.ReadProcessMemory(self.handle,self.base+offset,out,size,ctypes.byref(got)) and got.value==size
  return out.raw
 def write(self,offset,data):
  got=ctypes.c_size_t();assert kernel.WriteProcessMemory(self.handle,self.base+offset,data,len(data),ctypes.byref(got)) and got.value==len(data)
 def word(self,offset,value=None):
  if value is None:return struct.unpack('<I',self.read(offset,4))[0]
  self.write(offset,struct.pack('<I',value))
 def slot(self,index):return 0x410000+index*0x10000
 def connect(self,name):return wire.Connection(self.allocation,OUT/(self.lane+'-'+name),exe=HERE/self.lane/'observer_timed.exe',variant=self.variant)
 def close(self):
  kernel.CloseHandle(self.handle);self.process.communicate('EXIT\n',timeout=3);assert self.process.returncode==0

def packet(cookie,resource,kind=0):
 raw=bytearray(0x10000);struct.pack_into('<3I',raw,0,0,cookie,resource)
 for i in range(4,0x10000//4):
  if kind==1 or (kind==0 and (i<128 or 4096<i<4300 or 15000<i<15500)) or (kind==2 and i%2):
   struct.pack_into('<I',raw,i*4,((i+1)*15485863)&0xFFFFFFFF)
 return bytes(raw)

def normal(lane):
 f=Fixture(lane);c=f.connect('normal');raws=[packet(i+1,100+i,i%3) for i in range(8)]
 try:
  responses=c.call_many([dict(op=1,slot=i,cookie=i+1,packet=raws[i]) for i in range(8)])
  assert len(responses)==8 and all(x['ok'] for x in responses)
  expected=[]
  for i,raw in enumerate(raws):
   assert f.read(f.slot(i),0x10000)==struct.pack('<I',2)+raw[4:]
   f.word(f.slot(i),4);expected.append(f.read(f.slot(i),0x10000))
  responses=c.call_many([dict(op=2,slot=i,cookie=i+1) for i in range(8)])
  assert [x['proof'] for x in responses]==expected and all(f.word(f.slot(i))==0 for i in range(8))
  # A successful harvest may be followed by publish to the same slot in one batch.
  c.call(1,0,40,packet(40,500));f.word(f.slot(0),4)
  r=c.call_many([dict(op=2,slot=0,cookie=40),dict(op=1,slot=0,cookie=41,packet=packet(41,501))])
  assert len(r[0]['proof'])==0x10000 and r[1]['ok'];f.word(f.slot(0),4);c.call(2,0,41)
  result=c.finish();assert result['publisher_done'] and f.word(0x48)==0
  return dict(passed=True,base=f.base,metrics=c.metrics)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def semantic(lane):
 f=Fixture(lane);c=f.connect('semantic')
 try:
  try:c.call_many([dict(op=1,slot=0,cookie=1,packet=packet(1,100)),dict(op=1,slot=1,cookie=2,packet=packet(2,100)),dict(op=1,slot=2,cookie=3,packet=packet(3,200))]);assert False
  except wire.BatchOperationError as exc:
   assert exc.failed_indexes==(1,) and exc.unknown_from is None and [r['ok'] for r in exc.responses]==[True,False,True]
  assert not c.broken and [f.word(f.slot(i)) for i in range(3)]==[2,0,2]
  f.word(f.slot(0),4);f.word(f.slot(2),4)
  try:c.call_many([dict(op=2,slot=0,cookie=1),dict(op=2,slot=1,cookie=999),dict(op=2,slot=2,cookie=3)]);assert False
  except wire.BatchOperationError as exc:
   assert len(exc.responses[0]['proof'])==len(exc.responses[2]['proof'])==0x10000 and exc.failed_indexes==(1,)
  assert [f.word(f.slot(i)) for i in range(3)]==[0,0,0]
  # STOP remains a separate original owner flag, never implicit DONE.
  assert c.call(4)['ok'] and f.word(0x54)==1 and f.word(0x48)==1
  f.word(12,0);f.word(0x4C,1)
  r=c.call_many([dict(op=1,slot=0,cookie=10,packet=packet(10,700),allow_stop_rejection=True),dict(op=1,slot=1,cookie=11,packet=packet(11,701),allow_stop_rejection=True)])
  assert all(not x['ok'] and x['state_changed'] is False for x in r)
  c.finish();assert f.word(0x48)==0
  return dict(passed=True,metrics=c.metrics)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def envelope(lane):
 f=Fixture(lane);c=f.connect('envelope')
 try:
  # Valid first publish followed by corrupt second encoded packet: predecode
  # means no operation executes, owner exits, and pin is retained.
  encoded=c.codec.encode(packet(1,100))
  body=struct.pack('<4s3I',b'PWB2',1,2,0)+struct.pack('<5I',0,1,0,1,len(encoded))+encoded+struct.pack('<5I',1,1,1,2,16)+b'bad!'+bytes(12)
  c.process.stdin.write(struct.pack('<I',len(body))+body);c.process.stdin.flush();c.process.wait(timeout=3)
  assert c.process.returncode!=0 and f.word(f.slot(0))==0 and f.word(0x48)==1
  return dict(passed=True,pin_retained=True,first_operation_not_executed=True)
 finally:c.abort_transport();f.close()

def uncertain_prefix(lane):
 f=Fixture(lane);c=f.connect('uncertain-prefix')
 try:
  original=c._receive;counter=0
  def lose_response():
   nonlocal counter
   counter+=1
   if counter==2:raise OSError('artificial receive loss after first validated reply')
   return original()
  c._receive=lose_response
  try:c.call_many([dict(op=1,slot=0,cookie=1,packet=packet(1,100)),dict(op=1,slot=1,cookie=2,packet=packet(2,101))]);assert False
  except wire.BatchTransportError as exc:
   assert len(exc.responses)==1 and exc.responses[0]['ok'] and exc.unknown_from==1 and c.broken
  try:c.call(3);assert False
  except RuntimeError:pass
  assert f.word(0x48)==1
  return dict(passed=True,artificial_client_response_loss=True,validated_prefix=1,unknown_from=1,pin_retained=True)
 finally:c.abort_transport();f.close()

def lease(lane):
 f=Fixture(lane);c=f.connect('lease')
 try:
  try:f.connect('second-lease');assert False
  except RuntimeError:pass
  assert f.word(0x48)==1;c.finish();return dict(passed=True)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def bounds(lane):
 f=Fixture(lane);c=f.connect('bounds')
 try:
  for operations in ([],[dict(op=4)]*17,[dict(op=3),dict(op=4)]):
   try:c.call_many(operations);assert False
   except ValueError:pass
  assert c.metrics['calls']==0 and f.word(0x48)==1
  # Maximum 16-item batch: per-slot publish followed by intentionally failed
  # duplicate. All 16 semantic outcomes remain explicit and ordered.
  operations=[]
  for i in range(8):
   item=dict(op=1,slot=i,cookie=i+1,packet=packet(i+1,100+i));operations.extend([item,item])
  r=c.call_many(operations,raise_on_error=False)
  assert [x['ok'] for x in r]==[True,False]*8 and c.metrics['max_batch']==16
  for i in range(8):f.word(f.slot(i),4)
  c.call_many([dict(op=2,slot=i,cookie=i+1) for i in range(8)]);c.finish()
  return dict(passed=True,max_batch=16,invalid_requests_sent=0)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def codec_test():
 c=wire.Codec();rng=random.Random(2216)
 shapes=[bytes(0x10000),bytes([255])*0x10000,packet(1,4,0),packet(2,5,1),packet(3,6,2),bytes(65535)+b'\x80']
 for density in (.0001,.001,.01,.05,.2,.5):
  raw=bytearray(0x10000)
  for i in range(0x4000):
   if rng.random()<density:struct.pack_into('<I',raw,4*i,rng.randrange(1,2**32))
  shapes.append(bytes(raw))
 modes=set()
 for raw in shapes:
  encoded=c.encode(raw);assert c.decode(encoded)==raw;modes.add(struct.unpack_from('<I',encoded,8)[0])
 bad=[b'',b'X'*16,struct.pack('<4s3I',b'PWB2',65536,4,0),struct.pack('<4s3I',b'PWB2',65536,3,65537),struct.pack('<4s3I',b'PWB2',65536,1,1)+struct.pack('<2I',65532,8)+bytes(8),struct.pack('<4s3I',b'PWB2',65536,2,0)+b'\x01'+bytes(2047)]
 for encoded in bad:
  try:c.decode(encoded);assert False
  except ValueError:pass
 assert modes=={1,2,3}
 return dict(passed=True,shapes=len(shapes),malformed=len(bad),modes=sorted(modes))

if __name__=='__main__':
 result=dict(identity=qualification.identity(),codec=codec_test(),lanes={})
 for lane in ('local','cluster'):
  result['lanes'][lane]={name:fn(lane) for name,fn in [('normal',normal),('semantic',semantic),('envelope',envelope),('uncertain_prefix',uncertain_prefix),('lease',lease),('bounds',bounds)]}
 result['passed']=True;(OUT/'RESULT.json').write_text(json.dumps(result,indent=2));print(OUT)
