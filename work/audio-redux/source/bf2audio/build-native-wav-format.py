"""Build isolated exact-input native WAV submission candidates. Never deploys."""
from pathlib import Path
import hashlib,json,struct
ROOT=Path(__file__).resolve().parent.parent
OUT=ROOT/'research/wav-native-format-poc'
SHA=lambda b:hashlib.sha256(b).hexdigest().upper()
ORIGINAL='F8F9AE26DC93C929745541EA587E978BB1122D0A093C212EDBE81A3116303D28'
BRIDGE='156109D8D2B2F8D5AC2AAC9F8FF50C07D4E0C701B1D37FE71F566970F597F392'
class Code:
 def __init__(self,rva):self.rva=rva;self.b=bytearray();self.labels={};self.fix=[]
 def emit(self,h):self.b.extend(bytes.fromhex(h))
 def u32(self,x):self.b.extend(struct.pack('<I',x&0xffffffff))
 def label(self,n):self.labels[n]=len(self.b)
 def relative(self,op,target):
  self.emit(op);self.fix.append((len(self.b),target));self.u32(0)
 def finish(self):
  for off,target in self.fix:
   dst=self.rva+self.labels[target] if isinstance(target,str) else target
   struct.pack_into('<i',self.b,off,dst-(self.rva+off+4))
  return self.b

def payload(rva):
 c=Code(rva)
 c.label('loader');c.emit('9c 60');c.relative('e8','format');c.emit('85 c0');c.relative('0f 84','legacy')
 c.emit('61 9d 8b 46 54 3b c1');c.relative('e9',0x1acc9)
 c.label('legacy');c.emit('61 9d 8b 46 54 3b c1');c.relative('e9',0x1ac29)
 c.label('upload');c.emit('9c 60');c.relative('e8','format');c.emit('85 c0');c.relative('0f 85','have_format')
 c.emit('8b 44 24 18 8d 84 00 01 11 00 00') # original ECX*2+MONO16
 c.label('have_format');c.emit('89 44 24 18 61 9d');c.relative('e9',0x1a7f7)
 # Integer-only mapper; ESI points to the resource. Caller saves GPR/flags.
 c.label('format');c.emit('8b 4e 5c 83 f9 01');c.relative('0f 82','unsupported')
 c.emit('83 f9 02');c.relative('0f 87','unsupported')
 c.emit('8b 56 58 8b 46 48 83 f8 01');c.relative('0f 84','pcm')
 c.emit('83 f8 03');c.relative('0f 84','float');c.relative('e9','unsupported')
 c.label('pcm');c.emit('83 fa 08');c.relative('0f 84','u8');c.emit('83 fa 10');c.relative('0f 84','i16')
 c.emit('83 fa 20');c.relative('0f 84','i32');c.relative('e9','unsupported')
 c.label('float');c.emit('83 fa 20');c.relative('0f 84','f32');c.emit('83 fa 40');c.relative('0f 84','f64');c.relative('e9','unsupported')
 for name,enum,stereo_step in [('u8',0x1100,2),('i16',0x1101,2),('i32',0x19db,1),('f32',0x10010,1),('f64',0x10012,1)]:
  c.label(name);c.emit('bf');c.u32(enum);c.emit('83 f9 02');c.relative('0f 85','validate');c.emit('83 c7');c.emit(f'{stereo_step:02x}');c.relative('e9','validate')
 c.label('validate');c.emit('8b da c1 eb 03 0f af d9 39 5e 64');c.relative('0f 85','unsupported')
 c.emit('83 7e 54 00');c.relative('0f 8e','unsupported')
 c.emit('83 7e 50 00');c.relative('0f 8e','unsupported')
 c.emit('83 7e 4c 00');c.relative('0f 84','unsupported')
 c.emit('8b 46 50 33 d2 f7 f3 85 d2');c.relative('0f 85','unsupported')
 c.emit('3b 46 60');c.relative('0f 85','unsupported');c.emit('8b c7 c3')
 c.label('unsupported');c.emit('33 c0 c3')
 return c.finish(),{k:hex(rva+v) for k,v in c.labels.items()}

def build(combined):
 src=ROOT/('research/disk-bridge-proxy/BF2Audio.bridge.dll' if combined else 'baselines/BF2Audio.dll')
 original=src.read_bytes();expected=BRIDGE if combined else ORIGINAL
 if SHA(original)!=expected:raise RuntimeError('Input identity differs: '+str(src))
 b=bytearray(original);pe=struct.unpack_from('<I',b,60)[0];op=pe+24;count=struct.unpack_from('<H',b,pe+6)[0];tab=op+struct.unpack_from('<H',b,pe+20)[0]
 sections=[struct.unpack_from('<8sIIIIIIHHI',b,tab+i*40) for i in range(count)]
 def off(r):
  for x in sections:
   if x[2]<=r<x[2]+x[3]:return x[4]+r-x[2]
  raise ValueError('Unbacked RVA')
 if combined:
  section=sections[-1];assert section[0].rstrip(b'\0')==b'.bf2br'
  start=(section[1]+15)&~15;rva=section[2]+start;raw=section[4]+start
 else:
  assert count==5;slot=tab+count*40;assert b[slot:slot+40]==bytes(40)
  rva=0x4d000;raw=0x4b000;assert len(b)==raw
 code,labels=payload(rva)
 if combined:
  assert start+len(code)<=section[3] and b[raw:raw+len(code)]==bytes(len(code))
  b[raw:raw+len(code)]=code;struct.pack_into('<I',b,tab+(count-1)*40+8,start+len(code))
 else:
  b.extend(code);b.extend(bytes(0x1000-len(code)))
  b[slot:slot+40]=struct.pack('<8sIIIIIIHHI',b'.bf2wav\0',len(code),rva,0x1000,raw,0,0,0,0,0x60000020)
  struct.pack_into('<H',b,pe+6,count+1);struct.pack_into('<I',b,op+4,struct.unpack_from('<I',b,op+4)[0]+0x1000);struct.pack_into('<I',b,op+56,0x4e000)
 for hook,pre,dst in [(0x1ac24,'8b 46 54 3b c1',int(labels['loader'],16)),(0x1a7f0,'8d 8c 09 01 11 00 00',int(labels['upload'],16))]:
  o=off(hook);pre=bytes.fromhex(pre);assert b[o:o+len(pre)]==pre
  b[o:o+len(pre)]=b'\xe9'+struct.pack('<i',dst-(hook+5))+b'\x90'*(len(pre)-5)
 # Existing imports/relocations and their directory addresses stay unchanged.
 assert b[op+96:op+96+16*8]==original[op+96:op+96+16*8]
 for x in sections:
  if x[0].rstrip(b'\0')==b'.reloc':assert b[x[4]:x[4]+x[3]]==original[x[4]:x[4]+x[3]]
 # Each contiguous changed preimage is sufficient for exact restoration.
 ranges=[];i=0
 while i<len(original):
  if original[i]==b[i]:i+=1;continue
  st=i
  while i<len(original) and original[i]!=b[i]:i+=1
  ranges.append({'offset':st,'original_hex':original[st:i].hex(),'patched_hex':b[st:i].hex()})
 name='BF2Audio.bridge-native-format.dll' if combined else 'BF2Audio.native-format.dll';OUT.mkdir(exist_ok=True)
 (OUT/name).write_bytes(b)
 m={'input_path':str(src),'input_sha256':expected,'input_bytes':len(original),'output_sha256':SHA(b),'output_bytes':len(b),'restore_ranges':ranges,'payload_bytes':len(code),'entrypoints_rva':labels,'hooks_rva':['0x1ac24 (5 bytes)','0x1a7f0 (7 bytes)'],'new_imports':0,'new_relocations':0,'code_permissions':'READ EXECUTE','formats':{'PCM_U8':['0x1100','0x1102'],'PCM_I16':['0x1101','0x1103'],'PCM_I32':['0x19db','0x19dc'],'IEEE_FLOAT32':['0x10010','0x10011'],'IEEE_FLOAT64':['0x10012','0x10013']},'scope':'WAV mono/stereo, tags 1 and 3, valid layout only; packed24/extensible/compressed/multichannel excluded','backend_requirement':'Exact project OpenAL Soft1.25.2 pair; provisional I32 enums are not generic provider compatibility','quality_effect':'Eligible WAV keeps original data/rate/channels at all quality levels; resource quality mask unchanged','status':'BUILT_STATIC_ONLY; NOT_EXECUTED; NOT_DEPLOYED'}
 m['required_pair']={
  'BF2OpenAL.dll':'7948EED1EC9FC9F8954C848F31034FE0C237D8C8A0873438929F3E1557E578A7' if combined else 'E3A30017ABA75094711DA121C2FE543242C8E06A6D059D942390792C37608BCD',
  'BF2OpenAL_EAXBase.dll':'11CEC0ED1E229CAE86371467B27490AF726237C28AAE24EE17AEBF06EE9C76EC' if combined else 'ED37B0E044F1F9E4541BEE857F80BDB6AF2907943019D7CD178B9D9F64A913FA'
 }
 (OUT/(name+'.json')).write_text(json.dumps(m,indent=2)+'\n');print(name,SHA(b),'payload',len(code))
if __name__=='__main__':build(False);build(True)
