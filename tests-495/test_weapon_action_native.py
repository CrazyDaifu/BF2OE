"""Source-derived i386 ABI leaf and real assembler patch builder, no product EXE.
Run with PYTHONPATH pointing at pefile/unicorn. Optional --evidence checks the
input research windows, but no original research files are modified.
"""
from pathlib import Path
import argparse, copy, gzip, hashlib, itertools, json, re, struct, subprocess, sys, tempfile
from types import SimpleNamespace
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import *
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'work/native'))
from weapon_action_patches import *

def main():
 parser=argparse.ArgumentParser();parser.add_argument('--evidence',type=Path);args=parser.parse_args()
 stock=gzip.decompress((ROOT/'work/inputs/stock-bf2-150.gz').read_bytes())
 assert hashlib.sha256(stock).hexdigest()=='2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257'
 pe=pefile.PE(data=stock);definition=json.loads((ROOT/'work/bf2-native/current-catalog-definition.json').read_text())
 registry=json.loads((ROOT/'work/bf2-native/settings-registry.json').read_text())
 contracts=json.loads((ROOT/'work/bf2-native/feature-contracts.json').read_text())
 # Assemble only the exact production inline-asm body into a temporary ELF
 # object and raw text leaf. This is NOT an MSVC/Windows product build.
 header=(ROOT/'work/native/action_core/WeaponActionNative.h').read_text()
 body=re.search(r'__asm\s*\{([^}]+)\}',header).group(1)
 body=re.sub(r'\b([0-9][0-9a-f]*)h\b',r'0x\1',body)
 with tempfile.TemporaryDirectory(prefix='weapon-leaf-') as tmp:
  folder=Path(tmp);asm=folder/'leaf.s';obj=folder/'leaf.o';binary=folder/'leaf.bin'
  asm.write_text('.intel_syntax noprefix\n.code32\n.text\n.global leaf\nleaf:\n'+body+'\n')
  subprocess.run(['as','--32',str(asm),'-o',str(obj)],check=True)
  subprocess.run(['objcopy','-O','binary','-j','.text',str(obj),str(binary)],check=True)
  leaf=binary.read_bytes()
 assert leaf==THUNK_BYTES
 assert THUNK_SYMBOL in [line.strip() for line in (ROOT/'work/native/payload.def').read_text().splitlines()]
 assert '#include "action_core/WeaponActionNative.h"' in (ROOT/'work/native/runtime.cpp').read_text()
 assert 'conditional.extend(apply_weapon_action_patches(data,pe,symbols,weapon_action_sites))' in (ROOT/'work/native/assemble.py').read_text()
 # Private extra raw section model only; never serialize it as a PE image.
 section=SimpleNamespace(VirtualAddress=(pe.OPTIONAL_HEADER.SizeOfImage+0xfff)&~0xfff,SizeOfRawData=0x1000,PointerToRawData=len(stock),Characteristics=0x60000020)
 class Image:
  OPTIONAL_HEADER=pe.OPTIONAL_HEADER
  sections=list(pe.sections)+[section]
  DIRECTORY_ENTRY_BASERELOC=pe.DIRECTORY_ENTRY_BASERELOC
  def get_offset_from_rva(self,rva):
   if section.VirtualAddress<=rva<section.VirtualAddress+section.SizeOfRawData:return section.PointerToRawData+rva-section.VirtualAddress
   return pe.get_offset_from_rva(rva)
 image=Image();target=0x400000+section.VirtualAddress
 original=bytearray(stock+leaf+bytes(0x1000-len(leaf)))
 data=bytearray(original);patches=apply_weapon_action_patches(data,image,{THUNK_SYMBOL:target},definition['OwnedSites'])
 groups=[p['Group'] for p in patches];assert len(set(groups))==4
 dispatch={x['group']:x['currentCv90Expression'] for x in registry['sharedDispatchExpressions']}
 fields={x['featureId']:x for x in registry['fields'] if x['featureId'] in groups}
 for group in groups:
  assert dispatch[group]=='s.'+fields[group]['currentProperty']
  assert fields[group]['default'] is True and contracts['Groups'][group]['Owners']==[group] and contracts['Dependencies'][group]==[]
  assert len([m for m in definition['Modules'] if m['Id']==group])==1
 # Actual builder-generated patches projected independently for all 16 states.
 for states in itertools.product((False,True),repeat=4):
  projected=bytearray(data)
  for patch,on in zip(patches,states):
   value=bytes.fromhex(patch['After' if on else 'Before']);off=patch['Offset'];projected[off:off+len(value)]=value
  expected=bytearray(original)
  for patch,on in zip(patches,states):
   if on:
    value=bytes.fromhex(patch['After']);expected[patch['Offset']:patch['Offset']+len(value)]=value
  assert projected==expected # all shared functions/other slots/relocations unchanged
  # Existing HIGHLOW relocates both ON and OFF absolute pointer, not the code.
  slot=image.get_offset_from_rva(HUD_SLOT-0x400000)
  pointer=struct.unpack_from('<I',projected,slot)[0]
  for delta in (0,0x100000,0x20000000):
   relocated=(pointer+delta)&0xffffffff
   assert relocated==((target if states[3] else HUD_ORIGINAL)+delta)&0xffffffff
 # Exercise the original PE HIGHLOW table, rather than just pointer arithmetic.
 relocation_cases=0
 for on,delta in itertools.product((False,True),(0x100000,0x20000000)):
  private=bytearray(stock);slot=pe.get_offset_from_rva(HUD_SLOT-0x400000)
  struct.pack_into('<I',private,slot,target if on else HUD_ORIGINAL)
  relocated_pe=pefile.PE(data=private)
  relocated_pe.relocate_image(0x400000+delta)
  assert struct.unpack('<I',relocated_pe.get_data(HUD_SLOT-0x400000,4))[0]==(target if on else HUD_ORIGINAL)+delta
  relocated_pe.close();relocation_cases+=1
 # Fail closed before ANY writes, including a late HUD mismatch.
 failures=0
 for kind in ('missing-export','bad-thunk','late-window','overlap','missing-reloc','not-executable'):
  damaged=bytearray(original);symbols={THUNK_SYMBOL:target};sites=copy.deepcopy(definition['OwnedSites']);img=Image()
  if kind=='missing-export':symbols={}
  elif kind=='bad-thunk':damaged[len(stock)]=0x90
  elif kind=='late-window':damaged[image.get_offset_from_rva(HUD_SLOT-0x400000)]=0
  elif kind=='overlap':sites.append(dict(Group='unrelated',Offset=patches[0]['Offset'],Length=1))
  elif kind=='missing-reloc':img.DIRECTORY_ENTRY_BASERELOC=[]
  elif kind=='not-executable':section.Characteristics=0x40000040
  snapshot=bytes(damaged)
  try:apply_weapon_action_patches(damaged,img,symbols,sites)
  except ValueError:failures+=1
  else:raise AssertionError(kind+' accepted')
  assert bytes(damaged)==snapshot
  section.Characteristics=0x60000020
 # Execute source-assembled thunk under all initial/requested byte combinations.
 regs=[UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP]
 cases=0
 for prior,value,flags in itertools.product((0,1,255),(0,1,255),(0x202,0x246,0x293)):
  u=Uc(UC_ARCH_X86,UC_MODE_32);u.mem_map(0x100000,0x10000)
  entry=0x100000;tpl=0x102000;sp=0x10f000;stop=0x101000
  u.mem_write(entry,leaf);u.mem_write(tpl,b'\x55'*0x110);u.mem_write(tpl+0x104,bytes([prior]));u.mem_write(sp,struct.pack('<II',stop,value))
  for i,r in enumerate(regs):u.reg_write(r,0x123400+i*0x100)
  u.reg_write(UC_X86_REG_ECX,tpl);u.reg_write(UC_X86_REG_ESP,sp);u.reg_write(UC_X86_REG_EFLAGS,flags);u.reg_write(UC_X86_REG_XMM0,0x123456789abcdef)
  watch=regs+[UC_X86_REG_EFLAGS,UC_X86_REG_XMM0,UC_X86_REG_FPCW,UC_X86_REG_FPSW,UC_X86_REG_FPTAG]
  before={r:u.reg_read(r) for r in watch};memory=bytearray(u.mem_read(tpl,0x110));memory[0x104]=0
  u.emu_start(entry,stop,count=4)
  assert all(u.reg_read(r)==v for r,v in before.items()) and u.reg_read(UC_X86_REG_ESP)==sp+8
  assert bytes(u.mem_read(tpl,0x110))==memory
  cases+=1
 windows=0
 if args.evidence:
  for name in ('recoil/selected-native-bytes.json','recoil/recoil-command-selected-windows.json','sprint/static_evidence.json','hud/native_evidence.json'):
   doc=json.loads((args.evidence/name).read_text());rows=doc['windows'];rows=rows.values() if isinstance(rows,dict) else rows
   for row in rows:
    va=row['va'];va=int(va,16) if isinstance(va,str) else va;raw=bytes.fromhex(row.get('bytes',row.get('hex','')))
    off=pe.get_offset_from_rva(va-0x400000);assert stock[off:off+len(raw)]==raw,(name,hex(va));windows+=1
 result=dict(status='PASS',scope='Source-derived GNU-as leaf and actual patch-builder in private memory; no Windows product build/game',canonicalSHA256=hashlib.sha256(stock).hexdigest(),patches=patches,sourceThunkHex=leaf.hex(),combinationProjections=16,rebaseDeltas=[0,0x100000,0x20000000],failClosedCases=failures,sourceThunkAbiCases=cases,actualPeRelocationCases=relocation_cases,exactEvidenceWindows=windows,originalResearchCoverageNotRecounted=True)
 out=ROOT/'tests-495/weapon_action_native_result.json';out.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()
