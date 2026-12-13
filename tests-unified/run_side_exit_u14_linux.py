#!/usr/bin/env python3
"""Compile current production headers in a deterministic synthetic i386 fixture.
No game code/Windows ABI is executed. See side_exit_notes.md for limits.
"""
from pathlib import Path
import re,subprocess,tempfile,struct,sys,argparse
parser=argparse.ArgumentParser();parser.add_argument("--baseline-core",type=Path);parser.add_argument("--endpoint",action="store_true");parser.add_argument("--horizontal",action="store_true");args=parser.parse_args()
ROOT=Path(__file__).resolve().parents[1]; TEST=ROOT/'tests-unified'
shim=r'''
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall
#define __thiscall
static unsigned __readfsdword(unsigned){return 7;}
namespace std {
static int memcmp(const void*a,const void*b,unsigned n){auto x=(const unsigned char*)a;auto y=(const unsigned char*)b;while(n--){if(*x!=*y)return *x-*y;++x;++y;}return 0;}
static void* memcpy(void*d,const void*s,unsigned n){auto a=(unsigned char*)d;auto b=(const unsigned char*)s;while(n--)*a++=*b++;return d;}
static void* memset(void*d,int v,unsigned n){auto a=(unsigned char*)d;while(n--)*a++=(unsigned char)v;return d;}
static int strcmp(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;}
static float fabs(float x){return x<0?-x:x;}
__attribute__((noreturn)) static void exit(int code){asm volatile("int $0x80"::"a"(1),"b"(code):"memory");__builtin_unreachable();}
static void write(const char*s){unsigned n=0;while(s[n])++n;asm volatile("int $0x80"::"a"(4),"b"(1),"c"(s),"d"(n):"memory");}
static void number(unsigned n){char b[16];unsigned k=15;b[k]=0;do{b[--k]=char('0'+n%10);n/=10;}while(n);write(b+k);}
static void prefix(const char*& f){char b[2]={0,0};while(*f&&*f!='%'){b[0]=*f++;write(b);}if(*f=='%')f+=2;}
static void printf(const char*f,const char*s){prefix(f);write(s);write(f);}
static void printf(const char*f,unsigned n){prefix(f);number(n);write(f);}
}
extern "C" void* memcpy(void*d,const void*s,unsigned n){return std::memcpy(d,s,n);}
extern "C" void* memset(void*d,int v,unsigned n){return std::memset(d,v,n);}
'''
def expand(p,seen=None):
 if seen is None:seen=set()
 if p.resolve() in seen:return ""
 seen.add(p.resolve())
 s=p.read_text()
 if args.baseline_core and p.name in ('DefaultSidePresentation.h','UnifiedDisplayScope.h'):
  s=(args.baseline_core/p.name).read_text()
 if args.baseline_core and p.name=='side_exit_u14.cpp':
  marker='ck(DefaultSideDebug.sampled==count+3,"all three contributions use one exit state across clock tick");'
  s=s[:s.index(marker)+len(marker)]+'\n } return 0; }\n'
 def include(m):
  q=(p.parent/m[1]).resolve()
  return expand(q,seen)
 return re.sub(r'^#include "([^"]+)"\s*$',include,s,flags=re.M)
def adapt(s):
 s=re.sub(r'^#include <[^>]+>\s*','',s,flags=re.M).replace('#pragma once','')
 # GCC differs from MSVC for thiscall-to-fastcall adapter casts: explicitly
 # remove only the unused EDX placeholder in the fixture native callbacks.
 for name in ['fixturePlay','nativeBusy','query','nativeSwitch','nativeCommit','nativeFinished']:
  s=re.sub(r'('+name+r'\(void\*[^,]*),void\*,',r'\1,',s)
  s=re.sub(r'('+name+r'\(void\*[^,]*),void\*\)',r'\1)',s)
 s=re.sub(r'static float PoseSqrt\(float x\).*?return r;}',r'static float PoseSqrt(float x){float r;asm volatile("fsqrt":"=t"(r):"0"(x));return r;}',s,count=1,flags=re.S)
 s=re.sub(r'static float PoseSin\(float x\).*?return r;}',r'static float PoseSin(float x){float r;asm volatile("fsin":"=t"(r):"0"(x));return r;}',s,count=1,flags=re.S)
 s=re.sub(r'static float PoseAcos\(float x\).*?return r;}',r'static float PoseAcos(float x){if(x>1)x=1;if(x< -1)x=-1;float y=PoseSqrt(1-x*x),r;asm volatile("fpatan":"=t"(r):"0"(x),"u"(y):"st(1)");return r;}',s,count=1,flags=re.S)
 s=re.sub(r'extern "C" __declspec\(naked\) void\* EquipmentOriginalPlay\(\)\{.*?\n\}', 'extern "C" void* EquipmentOriginalPlay(){return 0;}',s,count=1,flags=re.S)
 s=re.sub(r'extern "C" __declspec\(naked\) void EquipmentSwitchGateHook\(\)\{.*?\n\}', '',s,count=1,flags=re.S)
 assert '__asm' not in s and '__declspec' not in s,'Unadapted native bridge/intrinsic'
 return shim+s+'\nextern "C" __attribute__((noreturn)) void _start(){std::exit(main());}\n'
def run_fixture(exe):
 # Emulate only our newly compiled freestanding fixture, never game code.
 try: from unicorn import Uc,UC_ARCH_X86,UC_MODE_32,UC_HOOK_INTR
 except ImportError:
  sys.path[:0]=['/tmp/u12-python-deps','/tmp/bf2oe495-python']
  from unicorn import Uc,UC_ARCH_X86,UC_MODE_32,UC_HOOK_INTR
 from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_FPCW
 b=exe.read_bytes();assert b[:5]==b'\x7fELF\x01';entry,phoff=struct.unpack_from('<II',b,24);phsize,phnum=struct.unpack_from('<HH',b,42)
 segments=[]
 for i in range(phnum):
  kind,off,va,pa,filesz,memsz,flags,align=struct.unpack_from('<8I',b,phoff+i*phsize)
  if kind==1:segments.append((off,va,filesz,memsz))
 lo=min(x[1] for x in segments)&~4095;hi=(max(x[1]+x[3] for x in segments)+4095)&~4095
 u=Uc(UC_ARCH_X86,UC_MODE_32);u.mem_map(lo,hi-lo)
 for off,va,filesz,memsz in segments:u.mem_write(va,b[off:off+filesz])
 u.mem_map(0x70000000,0x200000);u.reg_write(UC_X86_REG_ESP,0x701ffff0);u.reg_write(UC_X86_REG_FPCW,0x37f);status=[];outputs=[]
 def interrupt(uc,n,data):
  assert n==0x80,n
  call=uc.reg_read(UC_X86_REG_EAX)
  if call==1:status.append(uc.reg_read(UC_X86_REG_EBX));uc.emu_stop()
  elif call==4:
   text=bytes(uc.mem_read(uc.reg_read(UC_X86_REG_ECX),uc.reg_read(UC_X86_REG_EDX)));outputs.append(text.decode());print(text.decode(),end='',flush=True);uc.reg_write(UC_X86_REG_EAX,len(text))
  else:raise AssertionError(('unexpected syscall',call))
 u.hook_add(UC_HOOK_INTR,interrupt);u.emu_start(entry,0,count=100000000)
 assert status==([2] if args.baseline_core else [0]),('unexpected fixture status or instruction budget exhausted',status)
 if args.baseline_core:assert ''.join(outputs)=='FAIL all three contributions use one exit state across clock tick\n','Baseline failed for a different reason'

# Additional explicit MSVC/x87 and native-callback adapters for this fixture.
base_adapt=adapt
def adapt(source):
 # Current FOV consumes this existing enum before DefaultSide includes it.
 # Fix the historical fixture's declaration order, not the production headers.
 enum=re.search(r'enum WeaponProfileId \{.*?\};',source,re.S)
 if enum:source=enum[0]+'\n'+source[:enum.start()]+source[enum.end():]
 # The fixture's SlideP1 peripheral model now exposes the exact production
 # hand-equipment context resolver used by holster; no copied type table.
 shared=(ROOT/'work/native/action_core/SlideP1.h').read_text()
 shared=shared[shared.index('static void* animationContextFromComponent('):]
 shared=shared[:shared.index('static void addItemContext(')]
 source=source.replace('namespace SlideP1 {enum','namespace SlideP1 {'+shared+'enum')
 source=source.replace('__declspec(noinline)','')
 source=source.replace('original(void* instance,void*,void* output)','original(void* instance,void* output)')
 source=re.sub(r'__asm \{fld baseHalf.*?\n \}', 'asm volatile("fptan; fstp %%st(0)":"=t"(b):"0"(baseHalf)); asm volatile("fptan; fstp %%st(0)":"=t"(a):"0"(aimHalf));',source,flags=re.S)
 source=re.sub(r'__asm \{fld half.*?\n \}', 'float tangent;asm volatile("fptan; fstp %%st(0)":"=t"(tangent):"0"(half)); tangent/=magnification;asm volatile("fpatan":"=t"(result):"0"(1.f),"u"(tangent):"st(1)");result*=2;',source,flags=re.S)
 # Atomics are serial only in this single-thread synthetic fixture.
 source='static long _InterlockedExchange(volatile long*p,long v){long x=*p;*p=v;return x;}\nstatic long _InterlockedCompareExchange(volatile long*p,long v,long c){long x=*p;if(x==c)*p=v;return x;}\nstatic long _InterlockedIncrement(volatile long*p){return ++*p;}\n'+source
 source=source.replace('std::strstr(n,"tozoom")','fixtureContains(n,"tozoom")')
 source='static bool fixtureContains(const char*a,const char*b){for(;*a;++a){const char*x=a,*y=b;while(*y&&*x==*y){++x;++y;}if(!*y)return true;}return false;}\n'+source
 return base_adapt(source)
with tempfile.TemporaryDirectory(prefix='side-exit-u14-') as td:
 p=Path(td)/'side_exit_u14.cpp';p.write_text(adapt(expand(TEST/('side_horizontal_u14.cpp' if args.horizontal else 'side_endpoint_u14.cpp' if args.endpoint else 'side_exit_u14.cpp'))));exe=p.with_suffix('')
 subprocess.run(['g++','-m32','-std=c++11','-O1','-ffreestanding','-fno-exceptions','-fno-rtti','-fno-stack-protector','-fno-pie','-no-pie','-nostdlib','-Wl,-e,_start',str(p),'-o',str(exe)],check=True)
 run_fixture(exe)
print('EXPECTED PRE-FIX FAILURE reproduced.' if args.baseline_core else 'PASS: production side-exit helpers; synthetic callbacks and clocks, not gameplay validation.')
