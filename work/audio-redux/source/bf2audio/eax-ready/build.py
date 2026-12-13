"""Event recovery with deferred readiness and verified native EAX init rearm."""
from pathlib import Path
import runpy
R=Path(__file__).resolve().parents[2]
builder=runpy.run_path(str(R/'bf2audio/eax-retry/build.py'));Code=builder['Code']

def payload(rva, diagnostic=None):
 c=Code(rva)
 def base():
  c.emit('e8 00 00 00 00');pc=c.rva+len(c.b);c.emit('5b 81 eb');c.u32(pc)
 def addr(label):
  c.emit('8d 83');at=len(c.b);c.u32(0);fixups.append((at,label))
 fixups=[]
 def trace(event,rev,dev=None,detail=None):
  if diagnostic is None:return
  # Event guards preserve flags and avoid even a helper call while disabled
  # or in the same wait/applied state. All state is private to this Reverb.
  skip='trace_skip_'+str(len(c.b));regs={'eax':0,'ecx':1,'edx':2,'ebx':3,'esi':6,'edi':7}
  c.emit('9c 83');c.emit(bytes([0xb8+regs[rev]]).hex());c.u32(0xec);c.emit('02');c.relative('0f 83',skip)
  if event>=4:
   c.emit('83');c.emit(bytes([0xb8+regs[rev]]).hex());c.u32(0xf0);c.emit(bytes([event]).hex());c.relative('0f 84',skip)
  c.emit('60')
  for reg in (detail,dev,rev):c.emit((bytes([0x50+regs[reg]]) if reg else b'\x6a\x00').hex())
  base();addr('diagnostic_strings');c.emit('50 53 6a');c.emit(bytes([event]).hex())
  # Preserve x87/SSE state as well as GPR/flags at the mid-function hooks.
  c.emit('8b ec 81 ec 10 02 00 00 83 e4 f0 0f ae 04 24')
  for off in (20,16,12,8,4,0):c.emit('ff 75');c.emit(bytes([off]).hex())
  c.relative('e8','diagnostic');c.emit('83 c4 18 0f ae 0c 24 8b e5 83 c4 18 61')
  c.label(skip);c.emit('9d')
 def done_if(op,reason):c.relative(op,'wait_'+str(reason) if diagnostic else 'done')
 c.label('init');c.emit('c6 82 e0 00 00 00 01 c7 82 e4 00 00 00 00 00 00 00 c7 82 e8 00 00 00 00 00 00 00')
 if diagnostic:c.emit('c7 82 ec 00 00 00 00 00 00 00')
 trace(1,'edx');c.emit('c3')
 c.label('loaded');c.emit('c6 83 e0 00 00 00 01 c7 83 e4 00 00 00 00 00 00 00 c7 83 e8 00 00 00 00 00 00 00')
 trace(2,'ebx');c.emit('c3')
 c.label('listener');c.emit('55 8b ec 53 56 8b f1');base()
 c.emit('80 bb 30 64 04 00 00');c.relative('0f 84','accepted')
 c.emit('80 7e 74 00');c.relative('0f 84','accepted')
 c.emit('8b 83 28 64 04 00 85 c0');c.relative('0f 84','deferred')
 c.emit('6a 70 ff 75 08 6a 00 6a 01 8d 93 34 a8 03 00 52 ff d0 83 c4 14')
 if diagnostic:c.emit('8b d0') # Raw EAXSet status travels in caller-volatile EDX.
 c.emit('85 c0 0f 94 c0 0f b6 c0');c.relative('e9','listener_done')
 c.label('accepted');c.emit('b8 01 00 00 00');c.relative('e9','listener_done')
 c.label('deferred');c.emit('b8 02 00 00 00')
 c.label('listener_done');c.emit('5e 5b 5d c2 04 00')
 c.label('commit');c.emit('55 8b ec 53 56 57 8b f1 8b 7d 08');base()
 c.emit('80 be e0 00 00 00 00');c.relative('0f 84','done')
 c.emit('8b 07 8b 50 1c 8d 8b e0 14 01 00 3b d1');c.relative('0f 85','legacy')
 c.emit('80 be e4 00 00 00 00');c.relative('0f 85','done')
 # Explicit off and unavailable callback are pending, not backend failure.
 c.emit('80 bb 30 64 04 00 00');done_if('0f 84',4)
 c.emit('80 7f 74 00');done_if('0f 84',5)
 c.emit('83 bb 28 64 04 00 00');done_if('0f 84',6)
 c.emit('8b 86 e8 00 00 00 85 c0');c.relative('0f 85','query')
 c.emit('8b 93 88 63 04 00 85 d2');done_if('0f 84',7)
 addr('context_name');c.emit('50 ff d2 83 c4 04 85 c0');done_if('0f 84',8)
 c.emit('89 86 e8 00 00 00')
 c.label('query');c.emit('ff d0 85 c0');done_if('0f 84',9)
 # Reject a different current context instead of publishing to another owner.
 c.emit('3b 47 34');done_if('0f 85',10)
 c.emit('8d 46 70 50 8b cf');c.relative('e8',0x114e0)
 c.emit('83 f8 02');done_if('0f 84',6)
 c.emit('85 c0');c.relative('0f 85','success')
 c.emit('c6 86 e4 00 00 00 01');trace(12,'esi','edi','edx');c.relative('e9','done')
 c.label('legacy');c.emit('8d 46 70 50 8b cf ff d2')
 if diagnostic:c.relative('e9','clear_state')
 c.label('success')
 if diagnostic and diagnostic.get('level_events'):
  # Classify only a successfully accepted working block, never a requested
  # level while waiting/blocked. Keep the native room value unchanged.
  c.emit('81 7e 7c f0 d8 ff ff');c.relative('0f 8e','applied_floor')
  trace(15,'esi','edi');c.relative('e9','clear_state')
  c.label('applied_floor');trace(14,'esi','edi')
 else:trace(11,'esi','edi')
 if diagnostic:c.label('clear_state')
 c.emit('c6 86 e0 00 00 00 00 c6 86 e4 00 00 00 00')
 if diagnostic:
  c.relative('e9','done')
  for reason in range(4,11):
   c.label('wait_'+str(reason));trace(reason,'esi','edi','eax' if reason==10 else None);c.relative('e9','done')
 c.label('done');c.emit('5f 5e 5b 5d c2 04 00')
 # Successful manager provider-open publication. Replay MOV and original JMP;
 # unlike inside device initialization, the owning manager is available here.
 c.label('audio_init');c.emit('89 46 2c 9c 60');base()
 # The event only rearms; commit performs readiness checks later. Requiring
 # readiness here would lose the event if initialization precedes readiness.
 c.emit('8b 54 24 1c 8b 02 8b 40 1c 8d 8b e0 14 01 00 3b c1');c.relative('0f 85','init_done')
 c.emit('8b 86 dc 01 00 00 85 c0');c.relative('0f 84','init_done')
 c.emit('c6 80 e0 00 00 00 01 c7 80 e4 00 00 00 00 00 00 00 c7 80 e8 00 00 00 00 00 00 00')
 trace(3,'eax','edx')
 c.label('init_done');c.emit('61 9d');c.relative('e9',0x5c2d)
 if diagnostic:
  while len(c.b)%16:c.emit('90')
  c.label('diagnostic_code');offset=len(c.b);c.b.extend(diagnostic['code']);c.labels['diagnostic']=offset+diagnostic['entry']
 c.label('code_end');c.label('context_name');c.b.extend(b'alcGetCurrentContext\0')
 if diagnostic:
  while len(c.b)%4:c.emit('00')
  c.label('diagnostic_strings');c.b.extend(diagnostic['strings'])
 for at,label in fixups:c.b[at:at+4]=(rva+c.labels[label]).to_bytes(4,'little')
 labels={n:rva+v for n,v in c.labels.items()};return bytes(c.finish()),labels

if __name__=='__main__':
 builder['main'](payload_builder=payload,prefix='bf2audio-eax-ready-',allocation=0xec,extra_specs=[
  (0x1546f,bytes.fromhex('c6 83 e0 00 00 00 01'),'loaded'),
  (0x5bec,bytes.fromhex('89 46 2c eb 3c'),'audio_init',b'\xe9')])
