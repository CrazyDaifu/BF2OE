"""Execute translated actual MASM adapters + native probe in Unicorn, NOT Windows.
Requires GNU binutils and unicorn; no game/module loading or patch installation.
Translation is deliberately narrow; Windows ml object/disassembly remains required.
"""
from pathlib import Path
import re, struct, subprocess, tempfile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP
ROOT=Path(__file__).parent

def translate(source):
    result=[]; param=None
    for line in source.splitlines():
        line=line.split(';')[0].strip()
        if not line: continue
        if line.startswith(('.', 'option ', 'EXTERN ', 'PUBLIC ', 'ASSUME ')) or line=='END': continue
        m=re.fullmatch(r'(\w+) MACRO (\w+)',line)
        if m:
            param=m[2];result.append('.macro '+m[1]+' '+param);continue
        if line=='ENDM': result.append('.endm');param=None;continue
        if line.endswith(' ENDP'): continue
        if line.endswith(' PROC'): line=line[:-5]+':'
        if line.endswith(' LABEL BYTE'): line=line[:-11]+':'
        line=re.sub(r'\b([0-9][0-9a-fA-F]*)h\b',lambda m:'0x'+m[1],line,flags=re.I)
        line=line.replace('OFFSET ', 'OFFSET FLAT:')
        # Portable boundary model only; native Windows fixture uses actual x86 TEB.
        line=line.replace('fs:[0x34]', '[MockLastError]')
        if param: line=re.sub(r'\b'+param+r'\b',lambda _: '\\'+param,line)
        result.append(line)
    return '\n'.join(result)

names4=['ProbeOutcome','CorrectiveCalls','AccountingCalls','LastErrorAfter','MockLastError','ProbeKind','ProbeResidue','HarnessStack','SeedMxcsr','CleanMxcsr','EntryCalls','ExitCalls','DrawCalls','NativeCalls','DrawArgsOK','HudStubActive','ContinueEntry','ContinueSibling','ContinueEpilogue','ContinueDrawEnd','ContinueSlow','ContinueUploadNull','ContinueUploadCopy','FastCalls','SlowCalls','UploadCalls','BranchTaken','ObserverOK']
arrays={'FakeStack':4096,'HarnessFx':512,'BeforeFx':512,'AfterFx':512,'DrawFx':512,'SeedXmm':128,'BeforeRegs':36,'AfterRegs':36,'Node':12,'Renderer':16,'FakeDevice':4,'Vtable':328,'Quad':256,'SeedControl':4}

def main():
 with tempfile.TemporaryDirectory() as td:
    d=Path(td)
    source='.intel_syntax noprefix\n.code32\n.text\n.global ProbeCase\n'
    source+='\n'.join(translate((ROOT/p).read_text()) for p in ('live_stubs.asm','native_probe.asm'))
    source+='\n.data\n'+ '\n'.join('.balign 16\n'+n+': .zero '+str(z) for n,z in [(n,4) for n in names4]+list(arrays.items()))+'\n'
    (d/'probe.s').write_text(source)
    subprocess.run(['as','--32',str(d/'probe.s'),'-o',str(d/'probe.o')],check=True)
    subprocess.run(['ld','-m','elf_i386','-Ttext=0x100000','-Tdata=0x110000','-e','ProbeCase',str(d/'probe.o'),'-o',str(d/'probe.elf')],check=True)
    subprocess.run(['objcopy','-O','binary',str(d/'probe.elf'),str(d/'probe.bin')],check=True)
    syms={line.split()[2]:int(line.split()[0],16) for line in subprocess.check_output(['nm','-n',str(d/'probe.elf')],text=True).splitlines() if len(line.split())==3}
    for case in range(6*16*9):
      outcome,residue,kind=case//144,(case//9)%16,case%9
      u=Uc(UC_ARCH_X86,UC_MODE_32);u.mem_map(0x100000,0x30000);u.mem_map(0x200000,0x10000)
      u.mem_write(0x100000,(d/'probe.bin').read_bytes())
      def setv(n,v): u.mem_write(syms[n],struct.pack('<I',v))
      def getv(n): return struct.unpack('<I',u.mem_read(syms[n],4))[0]
      def words(n): return list(struct.unpack('<9I',u.mem_read(syms[n],36)))
      for c,f in [('ContinueEntry','FinishEntry'),('ContinueSibling','FinishSibling'),('ContinueEpilogue','FinishEpilogue'),('ContinueDrawEnd','FinishDraw'),('ContinueSlow','FinishSlow'),('ContinueUploadNull','FinishUploadNull'),('ContinueUploadCopy','FinishUploadCopy')]:setv(c,syms[f])
      setv('ProbeOutcome',outcome);setv('MockLastError',0x12345678);setv('ProbeKind',kind);setv('ProbeResidue',residue);setv('SeedControl',0x027f);setv('SeedMxcsr',0x3f80);setv('CleanMxcsr',0x1f80)
      setv('Node',0x12345678);u.mem_write(syms['Node']+4,struct.pack('<I',int(kind==2)))
      setv('FakeDevice',syms['Vtable']);u.mem_write(syms['Vtable']+0x144,struct.pack('<I',syms['MockDraw']));u.mem_write(syms['Renderer']+12,struct.pack('<I',syms['FakeDevice']))
      u.mem_write(syms['Quad']+0x60,struct.pack('<I',6 if kind==4 else 21 if kind>=7 else 0))
      u.mem_write(syms['SeedXmm'],bytes((i*37+11)&255 for i in range(128)))
      u.reg_write(UC_X86_REG_ESP,0x208000);u.mem_write(0x208000,struct.pack('<I',0x120000))
      try:u.emu_start(syms['ProbeCase'],0x120000,count=4000)
      except Exception as error:raise RuntimeError((outcome,kind,residue,hex(u.reg_read(UC_X86_REG_EIP)))) from error
      assert u.reg_read(UC_X86_REG_EIP)==0x120000,(kind,residue,'did not return')
      before=words('BeforeRegs');after=words('AfterRegs');expected=before[:]
      if kind==0: expected[3]-=4;expected[5]=0x12345678;expected[6]=before[1]
      if kind in (1,2):expected[8]=(expected[8]&~0x8d5)|(0x44 if kind==1 else 0)
      if kind==3 and not outcome:expected[7]=0x8876086c;expected[6]=0xdead0033;expected[5]=0xdead0022;expected[8]=(expected[8]&~0xcd5)|(0xc93&0xcd5)
      if kind==3 and outcome:expected[7]=0 if outcome==1 else 0x8876086c
      if kind==4:expected[2]=0x12341234;expected[3]+=0x3c
      if kind in (5,6):expected[1]-=1;expected[8]=(expected[8]&~0x8d5)|(0x44 if kind==6 else 0)
      if kind in (7,8):
       expected[8]=(expected[8]&~0x8d5)|(0x44 if kind==7 else 4)
       if kind==8:expected[5]=21
      assert expected[:8]==after[:8],(kind,residue,'GPR/stack',expected,after)
      assert not ((expected[8]^after[8])&0xcd5),(kind,residue,'flags',hex(expected[8]),hex(after[8]))
      a=bytes(u.mem_read(syms['BeforeFx'],512));b=bytes(u.mem_read(syms['AfterFx'],512))
      # Unicorn 2.1.4 does not restore x87 FIP via FXRSTOR; native probe
      # checks bytes 6..31 in full. Exclude only FIP here, explicitly.
      ranges=[(0,5),(6,8),(12,32),(160,288)]+[(32+16*i,42+16*i) for i in range(8)]
      assert all(a[x:y]==b[x:y] for x,y in ranges),(kind,residue,'FX state',[(i,hex(x),hex(y)) for i,(x,y) in enumerate(zip(a,b)) if x!=y])
      assert getv('HudStubActive')==0
      for n,yes in [('EntryCalls',kind==0),('ExitCalls',kind in (1,2)),('DrawCalls',kind==3),('NativeCalls',kind==3 and not outcome),('CorrectiveCalls',kind==3 and 1<=outcome<=3),('AccountingCalls',kind==3),('FastCalls',kind==4),('SlowCalls',kind in (5,6)),('UploadCalls',kind in (7,8))]:assert getv(n)==int(yes),(kind,residue,n)
      if kind>=4:assert getv('ObserverOK')==1
      if kind>=5:assert getv('BranchTaken')==int(kind in (5,8))
      if kind in (5,6):assert struct.unpack('<I',u.mem_read(syms['Quad']+0x60,4))[0]==3
      if kind==3 and not outcome:assert getv('DrawArgsOK')==1
      if kind==3:assert getv('LastErrorAfter')==(0x12345678 if outcome else 0xface1234),('LastError',outcome,residue)
 print('PASS: 864 emulated actual-source cases (6 outcomes x 9 branches x 16 stack residues).')
 print('LastError TEB operand modeled as memory; native Windows fixture checks actual TEB. Not Windows MASM/native/game execution, SEH/unwind, pending/full x87, or live GPU validation. Unicorn FIP restore omitted; native probe checks it.')

if __name__=='__main__':main()
