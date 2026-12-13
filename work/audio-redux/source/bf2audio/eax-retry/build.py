"""Exact DCC frontend patch: retry failed listener updates without sticky disable."""
from pathlib import Path
import hashlib,json,runpy,struct,shutil
import pefile
R=Path(__file__).resolve().parents[2]
Code=runpy.run_path(str(R/'bf2audio/build-native-wav-format.py'))['Code']
sha=lambda b:hashlib.sha256(b).hexdigest().upper()
align=lambda n,a:(n+a-1)&~(a-1)
def payload(rva):
 c=Code(rva)
 def base():
  c.emit('e8 00 00 00 00');pc=c.rva+len(c.b);c.emit('5b 81 eb');c.u32(pc)
 c.label('init')
 c.emit('c6 82 e0 00 00 00 01 c7 82 e4 00 00 00 00 00 00 00 c7 82 e8 00 00 00 00 00 00 00 c3')
 c.label('listener');c.emit('55 8b ec 53 56 8b f1');base()
 c.emit('80 bb 30 64 04 00 00');c.relative('0f 84','accepted')
 c.emit('80 7e 74 00');c.relative('0f 84','accepted')
 c.emit('8b 83 28 64 04 00 85 c0');c.relative('0f 84','failed')
 c.emit('6a 70 ff 75 08 6a 00 6a 01 8d 93 34 a8 03 00 52 ff d0 83 c4 14 85 c0 0f 94 c0 0f b6 c0');c.relative('e9','listener_done')
 c.label('accepted');c.emit('b8 01 00 00 00');c.relative('e9','listener_done')
 c.label('failed');c.emit('33 c0')
 c.label('listener_done');c.emit('5e 5b 5d c2 04 00')
 c.label('commit');c.emit('55 8b ec 53 56 57 8b f1 8b 7d 08');base()
 c.emit('80 be e0 00 00 00 00');c.relative('0f 84','done')
 # Only consume the new return contract for this exact OpenAL virtual method.
 c.emit('8b 07 8b 50 1c 8d 8b e0 14 01 00 3b d1');c.relative('0f 85','legacy')
 c.emit('80 be e8 00 00 00 00');c.relative('0f 84','submit')
 c.emit('ff 93 08 90 03 00 2b 86 e4 00 00 00 3d e8 03 00 00');c.relative('0f 82','done')
 c.label('submit');c.emit('8d 46 70 50 8b cf');c.relative('e8',0x114e0)
 c.emit('85 c0');c.relative('0f 85','success')
 c.emit('ff 93 08 90 03 00 89 86 e4 00 00 00 c6 86 e8 00 00 00 01');c.relative('e9','done')
 c.label('legacy');c.emit('8d 46 70 50 8b cf ff d2')
 c.label('success');c.emit('c6 86 e0 00 00 00 00 c6 86 e8 00 00 00 00')
 c.label('done');c.emit('5f 5e 5b 5d c2 04 00')
 labels={n:rva+v for n,v in c.labels.items()};return bytes(c.finish()),labels
def main(payload_builder=payload, prefix='bf2audio-eax-retry-', allocation=0xec, extra_specs=()):
 source=R/'releases/published/1.2.0/BF2AudioRedux/BF2Audio.dll';original=source.read_bytes()
 assert sha(original)=='DCC965F756630112BF0545D2E732668DD02568093D7A4B35AA139D22C2BCA870'
 old=pefile.PE(data=original);assert old.FILE_HEADER.Machine==0x14c
 b=bytearray(original);rva=align(max(s.VirtualAddress+max(s.Misc_VirtualSize,s.SizeOfRawData) for s in old.sections),old.OPTIONAL_HEADER.SectionAlignment)
 raw=align(len(b),old.OPTIONAL_HEADER.FileAlignment);code,labels=payload_builder(rva);rawsize=align(len(code),old.OPTIONAL_HEADER.FileAlignment)
 slot=old.sections[0].get_file_offset()+len(old.sections)*40
 assert slot+40<=min(s.PointerToRawData for s in old.sections if s.PointerToRawData) and b[slot:slot+40]==bytes(40)
 b.extend(bytes(raw-len(b))+code+bytes(rawsize-len(code)))
 b[slot:slot+40]=struct.pack('<8sIIIIIIHHI',b'.bf2eax',len(code),rva,rawsize,raw,0,0,0,0,0x60000020)
 fields=[(old.FILE_HEADER.get_field_absolute_offset('NumberOfSections'),'<H',len(old.sections)+1),(old.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfCode'),'<I',old.OPTIONAL_HEADER.SizeOfCode+rawsize),(old.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfImage'),'<I',align(rva+len(code),old.OPTIONAL_HEADER.SectionAlignment))]
 for at,fmt,value in fields:struct.pack_into(fmt,b,at,value)
 relocs=[e.rva for block in old.DIRECTORY_ENTRY_BASERELOC for e in block.entries if e.type==3]
 specs=[(0x4abf,bytes.fromhex('68 e4 00 00 00'),b'\x68'+struct.pack('<I',allocation),'grow_Reverb_private_state')]
 for site,pre,name,op in [(0x15088,bytes.fromhex('c6 82 e0 00 00 00 01'),'init',b'\xe8'),(0x114e0,bytes.fromhex('55 8b ec 80 3d'),'listener',b'\xe9'),(0x154a0,bytes.fromhex('55 8b ec 56 8b f1'),'commit',b'\xe9')]:
  post=op+struct.pack('<i',labels[name]-site-5)+b'\x90'*(len(pre)-5);specs.append((site,pre,post,name))
 for spec in extra_specs:
  site,pre,name=spec[:3];op=spec[3] if len(spec)==4 else b'\xe8'
  assert op in (b'\xe8',b'\xe9')
  specs.append((site,pre,op+struct.pack('<i',labels[name]-site-5)+b'\x90'*(len(pre)-5),name))
 expected=bytearray(original);patches=[]
 for site,pre,post,name in specs:
  at=old.get_offset_from_rva(site);assert original[at:at+len(pre)]==pre,name
  assert not any(site<t+4 and t<site+len(pre) for t in relocs),(name,'HIGHLOW overlap')
  b[at:at+len(post)]=post;expected[at:at+len(post)]=post
  patches.append(dict(rva=hex(site),pre=pre.hex(),post=post.hex(),purpose=name))
 expected[slot:slot+40]=b[slot:slot+40]
 for at,fmt,_ in fields:expected[at:at+struct.calcsize(fmt)]=b[at:at+struct.calcsize(fmt)]
 assert b[:len(original)]==expected
 new=pefile.PE(data=b)
 assert [(x.VirtualAddress,x.Size) for x in old.OPTIONAL_HEADER.DATA_DIRECTORY]==[(x.VirtualAddress,x.Size) for x in new.OPTIONAL_HEADER.DATA_DIRECTORY]
 # Constructor is directly called only by the resized allocation path.
 refs=[]
 import capstone
 md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32);md.detail=True
 for s in old.sections:
  if not s.Characteristics&0x20000000:continue
  for ins in md.disasm(s.get_data(),old.OPTIONAL_HEADER.ImageBase+s.VirtualAddress):
   if ins.mnemonic=='call' and ins.operands and ins.operands[0].type==capstone.x86.X86_OP_IMM and ins.operands[0].imm==old.OPTIONAL_HEADER.ImageBase+0x15070:refs.append(ins.address-old.OPTIONAL_HEADER.ImageBase)
 assert refs==[0x4ad2],refs
 # Also scan every executable byte for relative calls, independent of a linear
 # disassembler stopping at inline data; no constructor address table is used.
 rawrefs=[]
 for s in old.sections:
  if not s.Characteristics&0x20000000:continue
  data=s.get_data()
  for i in range(len(data)-4):
   if data[i]==0xe8 and s.VirtualAddress+i+5+struct.unpack_from('<i',data,i+1)[0]==0x15070:rawrefs.append(s.VirtualAddress+i)
 assert rawrefs==[0x4ad2],rawrefs
 pairs={'win7-near-bass':R/'artifacts/bf2audio-win7-hrtf-near-bass-1.25.2-candidate','formal-1.2.0':R/'releases/published/1.2.0/BF2AudioRedux'}
 required={'win7-near-bass':['55C83C65E22A17A38591A1EA79EF9C64932C6C8E49F1CA939365CC1675524C15','1BB45D148CAA589D9D2F8E49A89740A57CB8A774CFC296EF12E0592682173387'],'formal-1.2.0':['7EC23DE32295AAA9034CFF9D5FA4F12970B4BE61836E1E5D40E6089D2B58411E','ED37B0E044F1F9E4541BEE857F80BDB6AF2907943019D7CD178B9D9F64A913FA']}
 for kind,pair in pairs.items():
  out=R/'artifacts'/(prefix+kind+'-candidate');out.mkdir(exist_ok=True)
  (out/'BF2Audio.dll').write_bytes(b)
  for i,name in enumerate(['BF2OpenAL.dll','BF2OpenAL_EAXBase.dll']):
   data=(pair/name).read_bytes();assert sha(data)==required[kind][i];(out/name).write_bytes(data)
  info=dict(status='BUILT_STATIC_CHECKED_NOT_DEPLOYED',pair=kind,input_frontend_sha256=sha(original),files={n:dict(sha256=sha((out/n).read_bytes()),bytes=(out/n).stat().st_size) for n in ['BF2Audio.dll','BF2OpenAL.dll','BF2OpenAL_EAXBase.dll']},patches=patches,payload_rva=hex(rva),payload_bytes=len(code),labels={n:hex(v) for n,v in labels.items()},structure=dict(new_imports=0,new_relocations=0,directories_unchanged=True,constructor_direct_callers=[hex(v) for v in refs],reverb_bytes=allocation),game_files_changed=False)
  (out/'manifest.json').write_text(json.dumps(info,indent=2),encoding='utf-8')
  print(kind,info['files']['BF2Audio.dll']['sha256'],len(code))
if __name__=='__main__':main()
