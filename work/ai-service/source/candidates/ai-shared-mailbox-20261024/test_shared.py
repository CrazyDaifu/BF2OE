"""Short real named-mapping test; x86 target and x64 Python use different VA."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import time
import publisher_connection as publisher
import shared_mapping as mapping
import qualification

HERE=Path(__file__).resolve().parent
OUT=HERE/'fixture-results'/str(time.time_ns());OUT.mkdir(parents=True)
def packet(cookie,resource):
 b=bytearray(65536);struct.pack_into('<3I',b,0,0,cookie,resource);b[0x100:0x110]=bytes(range(16));b[0xC000:0xC040]=bytes(range(64));return bytes(b)

class Backing:
 def __init__(self,a,process):self.creation_ticks=a['creation_ticks'];self.process=process;self.calls=0
 def read(self,address,size):self.calls+=1;return b'R'*size
 def alive(self):return self.process.poll() is None
 def close(self):pass

def lane_test(variant):
 process=subprocess.Popen([str(HERE/'fixture_mapping.exe'),str(variant)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
 a=json.loads(process.stdout.readline());v=reader=connection=None
 try:
  v=mapping.SharedView(a,write=True);assert a['allocation_base']>=0x80000000 and v.address!=a['allocation_base']-4096
  backing=Backing(a,process);lazy=OUT/f'allocated-{variant}.json'
  reader=mapping.SharedProcessReader(backing,allocation_path=lazy)
  assert reader.read(0x20000,4)==b'RRRR' and backing.calls==1
  lazy.write_text(json.dumps(a),encoding='utf-8');assert reader.read(v.base,8)==b'BF2HSP01' and backing.calls==1
  assert reader.read(v.base-4,8) is None and backing.calls==1
  assert reader.read(0x20000,3)==b'RRR' and backing.calls==2
  connection=publisher.Connection(a,OUT/f'lane-{variant}',variant=variant)
  try:publisher.Connection(a,OUT/f'second-{variant}',variant=variant);assert False
  except RuntimeError as exc:assert 'another publisher' in str(exc)
  # Entire dirty slot must be overwritten; all bytes and the proof stay exact.
  slot0=v.base+0x410000;C.memset(v.pointer(slot0,65536),0xA5,65536);mapping.access.shared_store32(v.pointer(slot0,4),0)
  raw=packet(1,100);r=connection.call(1,0,1,raw);assert r['ok'] and v.read(slot0,65536)==struct.pack('<I',2)+raw[4:]
  mapping.access.shared_store32(v.pointer(slot0,4),4)
  replies=connection.call_many([dict(op=2,slot=0,cookie=1),dict(op=1,slot=0,cookie=2,packet=packet(2,200))])
  assert replies[0]['proof']==struct.pack('<I',4)+raw[4:] and replies[1]['ok']
  mapping.access.shared_store32(v.pointer(slot0,4),4);connection.call(2,0,2)
  # A middle semantic refusal must preserve the confirmed earlier/later writes.
  replies=connection.call_many([dict(op=1,slot=0,cookie=3,packet=packet(3,300)),dict(op=1,slot=1,cookie=4,packet=packet(4,300)),dict(op=1,slot=2,cookie=5,packet=packet(5,400))],raise_on_error=False)
  assert [r['ok'] for r in replies]==[True,False,True]
  for slot,cookie in ((0,3),(2,5)):
   mapping.access.shared_store32(v.pointer(v.base+0x410000+slot*65536,4),4);connection.call(2,slot,cookie)
  # Complete envelope validation prevents a valid first op executing when the
  # second packet is malformed; no PIN or slot side effects.
  try:connection.call_many([dict(op=1,slot=0,cookie=7,packet=packet(7,700)),dict(op=1,slot=1,cookie=8,packet=b'short')]);assert False
  except ValueError:pass
  assert v.word(slot0)==0 and v.word(v.base+0x48)==1
  # Fresh STOP gate, then native DONE. STOP op itself preserves the original
  # async-stop flag at +54; the owner sets the lifecycle STOP at +4c.
  connection.call(4);assert v.word(v.base+0x54)==1 and v.word(v.base+0x48)==1
  mapping.access.shared_store32(v.pointer(v.base+0x4c,4),1)
  rejected=connection.call(1,0,10,packet(10,900),allow_stop_rejection=True)
  assert not rejected['ok'] and rejected['state_changed'] is False and rejected['shared_io']['write_calls']==0
  connection.finish();assert v.word(v.base+0x48)==0
  counters=dict(connection.metrics);assert counters['remote_read_calls']==counters['remote_write_calls']==0 and counters['proof_wire_bytes']==0 and counters['proof_original_bytes']>0
  # Unmatched descriptor identity must refuse attachment, even if name and
  # old target address happen to be reused.
  wrong=dict(a,mapping_nonce=a['mapping_nonce']+1)
  try:mapping.SharedView(wrong);assert False
  except ValueError as exc:assert 'identity' in str(exc)
  process.communicate('EXIT\n',timeout=3);assert process.returncode==0
  assert mapping.access.shared_load32(v.address+12)==0 and reader.read(v.base,4) is None
  return dict(passed=True,variant=variant,target_base=a['allocation_base'],host_view=v.address,different_mapping_va=True,reader_metrics=reader.metrics,publisher_metrics=counters,dirty_slot_exact=True,partial_semantic_outcomes=[True,False,True],stop_pin_done=True,descriptor_identity_rejected=True,ready_cleared_after_target_unmap=True)
 finally:
  if connection is not None and not connection.closed:connection.abort_transport()
  if reader is not None:reader.close()
  if v is not None:v.close()
  if process.poll() is None:process.communicate('EXIT\n',timeout=3)

if __name__=='__main__':
 result=dict(passed=True,identity=qualification.identity(),lanes=[lane_test(v) for v in (26,29)])
 (OUT/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(OUT)
