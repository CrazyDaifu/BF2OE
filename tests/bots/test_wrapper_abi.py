"""Freestanding i386 ABI test of mechanically extracted production wrapper asm.
Uses GNU assembler, not MSVC payload linking; execute only generated fixture.
"""
from pathlib import Path
import re,subprocess,tempfile,struct
ROOT=Path(__file__).resolve().parents[2]
source=(ROOT/'work/native/custom_kit_p349/bot_candidate.hpp').read_text()
body=source.split('void CustomKitP349PlayerHistoryBoundaryHook(){__asm{',1)[1].split('}}',1)[0]
body=re.sub(r'\b([0-9][0-9A-Fa-f]*)h\b',r'0x\1',body)
helper=source[source.index('static SelectionHistory::Book'):source.index('extern "C" __declspec(dllexport,naked)')]
helper=helper.replace('static void __cdecl BotHistoryPlayerBoundary','extern "C" void BotHistoryPlayerBoundary')
cpp='#include "'+str(ROOT/'work/native/custom_kit_p349/selection_history.hpp')+'"\ntypedef unsigned int U;\n'+helper
# The native callee stub observes the original machine state at entry, then
# returns its own sentinel. It does not execute any BF2 instruction.
asm='''.intel_syntax noprefix
.section .wrapper,"ax"
.global Wrapper
Wrapper:
'''+body+'''
.section .native,"ax"
Native:
 pushfd
 pushad
 cmp dword ptr [esp],0x77777777
 jne fail
 cmp dword ptr [esp+4],0x66666666
 jne fail
 cmp dword ptr [esp+8],0x55555555
 jne fail
 cmp dword ptr [esp+16],0x22222222
 jne fail
 lea eax,arg
 cmp dword ptr [esp+20],eax
 jne fail
 lea eax,outslot
 cmp dword ptr [esp+24],eax
 jne fail
 cmp dword ptr [esp+28],0x11111111
 jne fail
 cmp dword ptr [esp+32],0x246
 jne fail
 mov eax,[savedsp]
 sub eax,4
 lea edx,[esp+36]
 cmp eax,edx
 jne fail
 lea eax,returned
 cmp dword ptr [esp+36],eax
 jne fail
 fxsave [afterfx]
 lea esi,beforefx
 lea edi,afterfx
 # Unicorn does not restore FIP in FXRSTOR (offset8..11). Compare all
 # other bytes, including FCW/FSW/FTW, x87 values, XMM0..7 and MXCSR.
 mov ecx,2
 cld
 repe cmpsd
 jne fail
 add esi,4
 add edi,4
 mov ecx,125
 repe cmpsd
 jne fail
 inc dword ptr [nativecalls]
 popad
 popfd
 mov eax,0x12345678
 ret
.section .text
.global _start
_start:
 fninit
 ldmxcsr [csr]
 fld1
 movdqu xmm0,[pattern]
 movdqu xmm1,[pattern]
 movdqu xmm7,[pattern]
 fxsave [beforefx]
 mov [savedsp],esp
 mov eax,0x11111111
 mov ebx,0x22222222
 lea ecx,outslot
 lea edx,arg
 mov ebp,0x55555555
 mov esi,0x66666666
 mov edi,0x77777777
 push 0x246
 popfd
 call Wrapper
returned:
 cmp eax,0x12345678
 jne fail
 cmp esp,[savedsp]
 jne fail
 cmp dword ptr [nativecalls],1
 jne fail
 mov eax,1
 xor ebx,ebx
 int 0x80
fail:
 mov eax,1
 mov ebx,1
 int 0x80
.section .data
.balign 16
pattern: .long 0x12345678,0x98765432,0x11223344,0x55667788
csr: .long 0x3f80
arg: .long 0xabcdef00
outslot: .long 0
savedsp: .long 0
nativecalls: .long 0
.balign 16
beforefx: .zero 512
afterfx: .zero 512
.section .note.GNU-stack,"",@progbits
'''
# Give each ABI assertion a distinct exit code for actionable failures.
checks=[]
def numbered(match):
 checks.append(len(checks)+1);return 'jne fail_'+str(checks[-1])
asm=re.sub(r'jne fail\b',numbered,asm)
asm+='\n.section .text\n'+''.join('fail_%d: mov ebx,%d\n mov eax,1\n int 0x80\n'%(n,n) for n in checks)
link='''ENTRY(_start)
SECTIONS {
 . = 0x4c5c10; .native : { *(.native) }
 . = 0x8049000; .text : { *(.text*) } .wrapper : { *(.wrapper) }
 . = ALIGN(0x1000); .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) }
 /DISCARD/ : { *(.eh_frame*) *(.comment) }
}
'''
with tempfile.TemporaryDirectory() as folder:
 p=Path(folder);(p/'helper.cpp').write_text(cpp);(p/'abi.S').write_text(asm);(p/'link.ld').write_text(link)
 subprocess.run(['g++','-m32','-O2','-std=c++11','-ffreestanding','-fno-pie','-fno-stack-protector','-fno-exceptions','-fno-rtti','-c',str(p/'helper.cpp'),'-o',str(p/'helper.o')],check=True)
 subprocess.run(['as','--32',str(p/'abi.S'),'-o',str(p/'abi.o')],check=True)
 subprocess.run(['ld','-m','elf_i386','-T',str(p/'link.ld'),str(p/'abi.o'),str(p/'helper.o'),'-o',str(p/'fixture')],check=True)
 # Execute the generated ELF32 only in Unicorn: this host has no IA32 loader.
 from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_INTR
 from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EAX, UC_X86_REG_EBX
 raw=(p/'fixture').read_bytes();entry,phoff=struct.unpack_from('<II',raw,24)
 phsize,phnum=struct.unpack_from('<HH',raw,42)
 u=Uc(UC_ARCH_X86,UC_MODE_32);mapped=set()
 for i in range(phnum):
  kind,offset,va,pa,filesz,memsz,flags,align=struct.unpack_from('<8I',raw,phoff+i*phsize)
  if kind!=1:continue
  for page in range(va&~4095,(va+memsz+4095)&~4095,4096):
   if page not in mapped:u.mem_map(page,4096);mapped.add(page)
  u.mem_write(va,raw[offset:offset+filesz])
 u.mem_map(0x20000000,0x10000);u.reg_write(UC_X86_REG_ESP,0x2000f000)
 exits=[]
 def interrupt(uc,number,user):
  assert number==0x80 and uc.reg_read(UC_X86_REG_EAX)==1
  exits.append(uc.reg_read(UC_X86_REG_EBX));uc.emu_stop()
 u.hook_add(UC_HOOK_INTR,interrupt);u.emu_start(entry,0,count=1000000)
 assert exits==[0],('ABI fixture failed',exits)
 print('PASS extracted production i386 asm + compiled production helper: original GPRs, flags, ESP/return address, x87/XMM/MXCSR preserved; native callee once; native return forwarded')
