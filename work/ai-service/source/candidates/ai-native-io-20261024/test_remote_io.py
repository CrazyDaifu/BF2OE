"""Actual x86 private allocations. Does not discover or open any game."""
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import struct
import time
import publisher_connection as wire
import qualification
import test_transport as fixture

HERE=Path(__file__).resolve().parent
OUT=HERE/'fixture-results'/(str(time.time_ns())+'-io');OUT.mkdir(parents=True)
kernel=fixture.kernel
kernel.VirtualProtectEx.argtypes=(wintypes.HANDLE,ctypes.c_void_p,ctypes.c_size_t,wintypes.DWORD,ctypes.POINTER(wintypes.DWORD))
kernel.VirtualProtectEx.restype=wintypes.BOOL

def connection(f,name,baseline=False):
 return wire.Connection(f.allocation,OUT/(f.lane+'-'+name),exe=HERE/('baseline' if baseline else '.')/f.lane/'observer_timed.exe',variant=f.variant)

def exact_dirty_and_count(lane,baseline=False):
 f=fixture.Fixture(lane);c=connection(f,'baseline' if baseline else 'coalesced',baseline)
 try:
  packets=[fixture.packet(i+1,0x1000+i,i%3) for i in range(8)]
  # Includes old nonzero payload and output bytes in every location. No shadow
  # or zero-tail assumption is permitted on first publish or reuse.
  for i in range(8):f.write(f.slot(i),bytes([0xA5+i])*65536);f.word(f.slot(i),0)
  responses=c.call_many([dict(op=1,slot=i,cookie=i+1,packet=packets[i]) for i in range(8)])
  for i,raw in enumerate(packets):
   assert f.read(f.slot(i),65536)==struct.pack('<I',2)+raw[4:]
   f.word(f.slot(i),4)
  replies=c.call_many([dict(op=2,slot=i,cookie=i+1) for i in range(8)])
  for i,r in enumerate(replies):assert r['proof']==struct.pack('<I',4)+packets[i][4:]
  first=dict(c.metrics)
  # Deliberately dirty a recycled slot outside the previous packet's used
  # regions. Full-slot publication must erase those bytes exactly again.
  f.write(f.slot(0)+0x8000,b'\xCC'*4096)
  replacement=fixture.packet(70,0x5000,0);r=c.call(1,0,70,replacement)
  assert f.read(f.slot(0),65536)==struct.pack('<I',2)+replacement[4:]
  f.word(f.slot(0),5);r=c.call(2,0,70)
  assert r['proof']==struct.pack('<I',5)+replacement[4:]
  c.finish()
  return dict(passed=True,base=f.base,first_8_pairs=first,publication_read_calls=[x['remote_io']['read_calls'] for x in responses],harvest_read_calls=[x['remote_io']['read_calls'] for x in replies],recycled_dirty_slot_exact=True)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def changed_gates(lane):
 f=fixture.Fixture(lane);c=connection(f,'gates')
 try:
  checks=[]
  # Alter after READY, not before attaching. Every operation must refresh all
  # identities and control gates. Errors remain explicit, no writes occur.
  for offset in (8,20,24,32,12,28,0x44,0x48,0x4C):
   original=f.word(offset);f.word(offset,0 if original else 1)
   response=c.call_many([dict(op=1,slot=0,cookie=1,packet=fixture.packet(1,55))],raise_on_error=False)[0]
   assert response['ok'] is False and f.word(f.slot(0))==0 and response['remote_io']['write_calls']==0
   checks.append(dict(offset=offset,error=response['error'],remote_io=response['remote_io']))
   f.word(offset,original)
  c.finish();return dict(passed=True,checks=checks)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def read_fault_then_resume(lane):
 f=fixture.Fixture(lane);c=connection(f,'fault');old=wintypes.DWORD()
 try:
  # Preserve the allocation's exact extent while making both the identity and
  # after-state RPM fail. The failed request is counted, never called success.
  assert kernel.VirtualProtectEx(f.handle,f.base,0x490000,1,ctypes.byref(old))
  r=c.call_many([dict(op=1,slot=0,cookie=1,packet=fixture.packet(1,55))],raise_on_error=False)[0]
  ignored=wintypes.DWORD();assert kernel.VirtualProtectEx(f.handle,f.base,0x490000,old.value,ctypes.byref(ignored))
  assert r['ok'] is False and 'ReadProcessMemory' in r['error'] and r['state_after'] is None
  assert r['remote_io']['read_calls']==2 and r['remote_io']['write_calls']==0 and f.word(0x48)==1 and f.word(f.slot(0))==0
  c.call(1,0,2,fixture.packet(2,56));f.word(f.slot(0),4);c.call(2,0,2);c.finish()
  return dict(passed=True,failed_response=r,pin_retained_until_explicit_done=True)
 finally:
  if not c.closed:c.abort_transport()
  f.close()

def main():
 result=dict(identity=qualification.identity(),lanes={})
 for lane in ('local','cluster'):
  old=exact_dirty_and_count(lane,True);new=exact_dirty_and_count(lane)
  a=old['first_8_pairs'];b=new['first_8_pairs']
  assert a['remote_write_calls']==b['remote_write_calls'] and a['remote_write_requested_bytes']==b['remote_write_requested_bytes']
  assert a['proof_original_bytes']==b['proof_original_bytes']==8*65536
  assert b['remote_read_calls']<a['remote_read_calls'] and new['publication_read_calls']==[14]*8 and new['harvest_read_calls']==[10]*8
  result['lanes'][lane]=dict(baseline=old,coalesced=new,gates=changed_gates(lane),read_fault=read_fault_then_resume(lane),read_calls_saved=a['remote_read_calls']-b['remote_read_calls'])
 result['passed']=True;(OUT/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(OUT)
if __name__=='__main__':main()
