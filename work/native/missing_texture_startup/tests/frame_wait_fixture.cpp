#include "../frame_wait.hpp"
#include <cstdio>
#include <cmath>
#include <limits>
#include <cassert>
#include <initializer_list>
#include <algorithm>
#include <vector>
#undef assert
#define assert(value) do { if(!(value)){std::printf("FAILED line %d: %s\n",__LINE__,#value);std::fflush(stdout);ExitProcess(1);} }while(false)
using namespace bf2oe_frame_wait;
static unsigned calls=0,setCalls=0,waitCalls=0,closeCalls=0;static bool createWorks=true,setWorks=true,waitWorks=true;
static LONGLONG dueSeen=0;static DWORD createFlags=0;
static HANDLE WINAPI createFake(LPSECURITY_ATTRIBUTES,LPCWSTR,DWORD flags,DWORD access){++calls;createFlags=flags;assert(access==(SYNCHRONIZE|TIMER_MODIFY_STATE));return createWorks?reinterpret_cast<HANDLE>(4):nullptr;}
static BOOL WINAPI setFake(HANDLE,const LARGE_INTEGER* due,LONG period,PTIMERAPCROUTINE callback,LPVOID arg,BOOL resume){++setCalls;dueSeen=due->QuadPart;assert(!period&&!callback&&!arg&&!resume);return setWorks;}
static DWORD WINAPI waitFake(HANDLE,DWORD timeout){++waitCalls;assert(timeout==100);return waitWorks?WAIT_OBJECT_0:WAIT_FAILED;}
static BOOL WINAPI closeFake(HANDLE){++closeCalls;return TRUE;}
static DWORD flagsBefore=0,flagsAfter=0;static unsigned bodyCalls=0;static void* frameSeen=nullptr;
static unsigned badMxcsr=0x1f80;static DWORD lastError=0;
__declspec(naked) static void __cdecl mutate(const void*) {
 __asm {
  mov eax,[esp+4]
  mov frameSeen,eax
  inc bodyCalls
  fninit
  fld1
  ldmxcsr badMxcsr
  pxor xmm0,xmm0
  pxor xmm1,xmm1
  pxor xmm2,xmm2
  pxor xmm3,xmm3
  pxor xmm4,xmm4
  pxor xmm5,xmm5
  pxor xmm6,xmm6
  pxor xmm7,xmm7
  mov eax,12345678h
  mov ecx,87654321h
  mov edx,11223344h
  mov fs:[34h],eax
  clc
  ret
 }
}
__declspec(naked) static unsigned __cdecl probe(void*) {
 __asm {
  push ebp
  push ebx
  push esi
  push edi
  mov ebp,[esp+20]
  mov eax,1234567h
  mov ecx,2345678h
  mov edx,3456789h
  mov ebx,456789ah
  mov esi,56789abh
  mov edi,6789abch
  stc
  std
  pushfd
  pop flagsBefore
  call thunk
  pushfd
  pop flagsAfter
  cld
  cmp eax,1234567h
  jne bad
  cmp ecx,2345678h
  jne bad
  cmp edx,3456789h
  jne bad
  cmp ebx,456789ah
  jne bad
  cmp esi,56789abh
  jne bad
  cmp edi,6789abch
  jne bad
  cmp ebp,[esp+20]
  jne bad
  mov eax,1
  jmp done
 bad:
  xor eax,eax
 done:
  pop edi
  pop esi
  pop ebx
  pop ebp
  ret
 }
}
static double now(){LARGE_INTEGER value,freq;QueryPerformanceCounter(&value);QueryPerformanceFrequency(&freq);return double(value.QuadPart)/double(freq.QuadPart);}
static double threadCpu(){FILETIME c,e,k,u;assert(GetThreadTimes(GetCurrentThread(),&c,&e,&k,&u));ULARGE_INTEGER a,b;a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return double(a.QuadPart+b.QuadPart)/10000000.;}
static void bench(bool efficient,Waiter& timer,double period){const double cpu=threadCpu(),start=now();std::vector<double> late;
 const unsigned iterations=unsigned(2.0/period);
 for(unsigned i=0;i<iterations;++i){const double deadline=now()+period;if(efficient)timer.pause(deadline-now());while(now()<deadline){}late.push_back((now()-deadline)*1000000);}
 const double wall=now()-start,used=threadCpu()-cpu;std::sort(late.begin(),late.end());double sum=0;for(double v:late)sum+=v;
 std::printf("BENCH model=%s periodMs=%.1f wall=%.6f cpu=%.6f meanOvershootUs=%.2f p95OvershootUs=%.2f maxOvershootUs=%.2f\n",efficient?"highres+native-tail":"busy",period*1000,wall,used,sum/late.size(),late[late.size()*95/100],late.back());
}
static DWORD fakeThread=9;static bool protectWorks=true;static unsigned protectCalls=0,flushCalls=0;
static DWORD WINAPI threadFake(){return fakeThread;}
static BOOL WINAPI protectFake(LPVOID,SIZE_T n,DWORD,PDWORD old){assert(n==8);++protectCalls;*old=PAGE_EXECUTE_READ;return protectWorks;}
static BOOL WINAPI flushFake(HANDLE,LPCVOID,SIZE_T n){assert(n==8);++flushCalls;return TRUE;}
static HANDLE WINAPI processFake(){return reinterpret_cast<HANDLE>(-1);}
static double fakeNow=10;
__declspec(naked) static double __cdecl getterFake(){
 __asm {
  fld qword ptr [fakeNow]
  ret
 }
}
static void assistCases(Api api){
 state=State{};state.waiter.api=api;state.waiter.timer=reinterpret_cast<HANDLE>(4);state.installed=true;state.ownerThread=9;
 DWORD table[7]{};table[6]=reinterpret_cast<DWORD>(&getterFake);void* manager=table;void* slot=&manager;
 state.managerSlot=&slot;state.expectedGetter=reinterpret_cast<Now>(&getterFake);
 BYTE frame[64]{};double deadline=10.01;std::memcpy(frame+32,&deadline,8);
 auto call=[&](){const auto old=setCalls;assist(frame+40);return setCalls-old;};
 assert(call()==1);fakeThread=10;assert(call()==0);fakeThread=9;
 const auto expected=state.expectedGetter;state.expectedGetter=nullptr;assert(call()==0);state.expectedGetter=expected;
 slot=nullptr;assert(call()==0);slot=&manager;
 fakeNow=std::numeric_limits<double>::quiet_NaN();assert(call()==0);fakeNow=10;
 deadline=10.0002;std::memcpy(frame+32,&deadline,8);assert(call()==0);
 deadline=std::numeric_limits<double>::infinity();std::memcpy(frame+32,&deadline,8);assert(call()==0);
 state.installed=false;state.waiter.timer=nullptr;state=State{};
}
static void installCases(Api api){
 BYTE* base=static_cast<BYTE*>(VirtualAlloc(nullptr,65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));assert(base);
 // Pinned native CBAF..CBE8: producer, once-only entry and native tail. Only
 // the absolute timer-manager operand is relocated for this owned image.
 static const BYTE native[]={0xdd,0x45,0xf8,0xdc,0x65,0xf0,0xdc,0x45,0xe8,0xdd,0x5d,0xf8,0xdd,0x45,0xe8,0xdc,0x5d,0xf8,0xdf,0xe0,0xf6,0xc4,0x05,0x7a,0x20,
  0xeb,0x06,0x8d,0x9b,0,0,0,0,0x8b,0x0d,0xb8,0xe2,0x99,0,0x8b,0x11,0xff,0x52,0x18,0xdd,0x55,0xe8,0xdc,0x5d,0xf8,0xdf,0xe0,0xf6,0xc4,0x05,0x7b,0xe8};
 std::memcpy(base+0xcbaf,native,sizeof(native));const DWORD slot=reinterpret_cast<DWORD>(base+0x59e2b8);std::memcpy(base+0xcbd2,&slot,4);
 assert(compatible(base));base[0xcbaf]^=1;assert(!install(base,api));base[0xcbaf]^=1;
 createWorks=false;assert(!install(base,api));assert(same(base+0xcbc8,original(),8));createWorks=true;
 const auto closed=closeCalls;protectWorks=false;assert(!install(base,api)&&closeCalls==closed+1);protectWorks=true;
 assert(install(base,api));assert(state.installed&&base[0xcbc8]==0xe8&&base[0xcbcd]==0x90&&base[0xcbcf]==0x90);
 DWORD displacement=0;std::memcpy(&displacement,base+0xcbc9,4);assert(reinterpret_cast<DWORD>(base+0xcbcd)+displacement==reinterpret_cast<DWORD>(&thunk));
 const auto protectedBefore=protectCalls;assert(!install(base,api)&&protectCalls==protectedBefore);
 fakeThread=10;finish();assert(state.installed);fakeThread=9;
 protectWorks=false;finish();assert(state.installed);protectWorks=true;
 base[0xcbc8]=0x90;finish();assert(state.installed&&state.waiter.timer);std::memcpy(base+0xcbc8,state.patch,8);
 finish();assert(!state.installed&&!state.waiter.timer&&same(base+0xcbc8,original(),8));assert(flushCalls>=2);
 const auto closedAfter=closeCalls;finish();assert(closeCalls==closedAfter);assert(VirtualFree(base,0,MEM_RELEASE));state=State{};
}
int main(int argc,char** argv){
 LONGLONG ticks=777;assert(!sleepTicks(0,ticks)&&ticks==777);
 for(double value:{-.1,.0002,.0008,.00125,std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})assert(!sleepTicks(value,ticks));
 assert(sleepTicks(.002,ticks)&&ticks>=-12001&&ticks<=-11999);assert(sleepTicks(2,ticks)&&ticks==-500000);
 Api fake{createFake,setFake,waitFake,closeFake};Waiter w;createWorks=false;assert(!w.open(fake)&&calls==1&&createFlags==2);assert(!w.pause(.01)&&!setCalls&&!waitCalls);w.close();assert(!closeCalls);
 createWorks=true;assert(w.open(fake)&&calls==2);assert(!w.pause(.0002)&&!setCalls);assert(w.pause(.002)&&dueSeen<0&&setCalls==1&&waitCalls==1);
 setWorks=false;assert(!w.pause(.002)&&setCalls==2&&waitCalls==1);setWorks=true;waitWorks=false;assert(!w.pause(.002)&&waitCalls==2);w.close();w.close();assert(closeCalls==1);
 waitWorks=true;fake.thread=threadFake;fake.protect=protectFake;fake.flush=flushFake;fake.process=processFake;assistCases(fake);installCases(fake);
 alignas(16) unsigned char before[512]{},after[512]{},originalFx[512]{};
 alignas(16) DWORD patterns[32];for(unsigned i=0;i<32;++i)patterns[i]=0x10203040u+i*0x01010101u;
 unsigned seededMxcsr=0x5f80;unsigned short seededCw=0x077f;
 int frame=7;body=mutate;SetLastError(0x3456789a);
 __asm {
  fxsave [originalFx]
  ldmxcsr seededMxcsr
  fldcw seededCw
  movdqu xmm0,[patterns]
  movdqu xmm1,[patterns+10h]
  movdqu xmm2,[patterns+20h]
  movdqu xmm3,[patterns+30h]
  movdqu xmm4,[patterns+40h]
  movdqu xmm5,[patterns+50h]
  movdqu xmm6,[patterns+60h]
  movdqu xmm7,[patterns+70h]
  fld1
  fldpi
  fxsave [before]
 }
 assert(probe(&frame));
 __asm {
  fxsave [after]
  fxrstor [originalFx]
 }
 lastError=GetLastError();assert(!std::memcmp(before,after,512));assert(lastError==0x3456789a&&bodyCalls==1&&frameSeen==&frame&&flagsBefore==flagsAfter);
 Waiter actual;const bool available=actual.open(resolve(GetModuleHandleW(L"kernel32.dll"),GetProcAddress));
 std::printf("PASS policy/API failures/unsupported no-coarse retry; current owner/getter/finite; install/finish/patch/foreign owner/changed entry; naked once-only thunk GP/flags/FX/LastError/borrowed EBP; highres=%d\n",int(available));
 if(available&&argc>1&&!std::strcmp(argv[1],"--benchmark")){for(double period:{.002,.010}){bench(false,actual,period);bench(true,actual,period);}}actual.close();return 0;
}
