#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstring>

// Optional assistance for the one verified BF2 frame-limit wait. The native
// deadline, timer, comparison and final spin remain at their original PCs.
namespace bf2oe_frame_wait {
constexpr double TailSeconds=0.0008,MinimumRemainingSeconds=0.00125,MaxSleepSeconds=0.050;
inline bool finite(double value)noexcept {
 std::uint64_t bits=0;std::memcpy(&bits,&value,8);
 return (bits&0x7ff0000000000000ull)!=0x7ff0000000000000ull;
}
inline bool sleepTicks(double remaining,LONGLONG& ticks)noexcept {
 if(!finite(remaining)||remaining<=MinimumRemainingSeconds)return false;
 double seconds=remaining-TailSeconds;if(seconds>MaxSleepSeconds)seconds=MaxSleepSeconds;
 const double scaled=seconds*10000000.0;
 // At most 500000 ticks; x87 FISTP avoids a freestanding _ftol2_sse import.
 // Its possible one-tick rounding error is 100ns, inside the retained tail.
 LONGLONG count=0;
 __asm {
  fld qword ptr [scaled]
  fistp qword ptr [count]
 }
 if(count<=0)return false;ticks=-count;return true;
}
struct Api {
 using Create=HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES,LPCWSTR,DWORD,DWORD);
 using Set=BOOL(WINAPI*)(HANDLE,const LARGE_INTEGER*,LONG,PTIMERAPCROUTINE,LPVOID,BOOL);
 using Wait=DWORD(WINAPI*)(HANDLE,DWORD);using Close=BOOL(WINAPI*)(HANDLE);
 using Thread=DWORD(WINAPI*)();
 using Protect=BOOL(WINAPI*)(LPVOID,SIZE_T,DWORD,PDWORD);
 using Flush=BOOL(WINAPI*)(HANDLE,LPCVOID,SIZE_T);
 using Process=HANDLE(WINAPI*)();
 Create create=nullptr;Set set=nullptr;Wait wait=nullptr;Close close=nullptr;
 Thread thread=nullptr;Protect protect=nullptr;Flush flush=nullptr;Process process=nullptr;
 bool ready()const noexcept{return create&&set&&wait&&close;}
};
struct Waiter {
 Api api{};HANDLE timer=nullptr;
 bool open(Api value)noexcept {
  if(timer||!value.ready())return false;api=value;
  timer=api.create(nullptr,nullptr,2,SYNCHRONIZE|TIMER_MODIFY_STATE);
  return timer!=nullptr; // No coarse-timer retry on unsupported Windows.
 }
 bool pause(double remaining)noexcept {
  LONGLONG ticks=0;if(!timer||!sleepTicks(remaining,ticks))return false;
  LARGE_INTEGER due;due.QuadPart=ticks;
  return api.set(timer,&due,0,nullptr,nullptr,FALSE)&&api.wait(timer,100)==WAIT_OBJECT_0;
 }
 void close()noexcept {if(timer){api.close(timer);timer=nullptr;}}
};
using Resolve=FARPROC(WINAPI*)(HMODULE,LPCSTR);
inline Api resolve(HMODULE kernel,Resolve procedure)noexcept {
 Api a;if(!kernel||!procedure)return a;
 a.create=reinterpret_cast<Api::Create>(procedure(kernel,"CreateWaitableTimerExW"));
 a.set=reinterpret_cast<Api::Set>(procedure(kernel,"SetWaitableTimer"));
 a.wait=reinterpret_cast<Api::Wait>(procedure(kernel,"WaitForSingleObject"));
 a.close=reinterpret_cast<Api::Close>(procedure(kernel,"CloseHandle"));
 a.thread=reinterpret_cast<Api::Thread>(procedure(kernel,"GetCurrentThreadId"));
 a.protect=reinterpret_cast<Api::Protect>(procedure(kernel,"VirtualProtect"));
 a.flush=reinterpret_cast<Api::Flush>(procedure(kernel,"FlushInstructionCache"));
 a.process=reinterpret_cast<Api::Process>(procedure(kernel,"GetCurrentProcess"));return a;
}
using Now=double(__thiscall*)(void*);
struct State {
 Waiter waiter{};DWORD ownerThread=0;void** managerSlot=nullptr;Now expectedGetter=nullptr;
 BYTE* site=nullptr;BYTE patch[8]{};bool installed=false;
};
static State state;
using Body=void(__cdecl*)(const void*);
static Body body=nullptr;
static void __cdecl assist(const void* frame)noexcept {
 if(!frame||!state.installed||state.waiter.api.thread()!=state.ownerThread)return;
 // The original loop is about to call this same getter. A different timer
 // implementation retains its original loop rather than mixing clock units.
 void* manager=*state.managerSlot;if(!manager)return;
 auto* table=*reinterpret_cast<DWORD**>(manager);if(!table)return;
 const auto getter=reinterpret_cast<Now>(table[6]);if(getter!=state.expectedGetter)return;
 double deadline=0;std::memcpy(&deadline,static_cast<const BYTE*>(frame)-8,8);
 if(!finite(deadline))return;
 const double now=getter(manager);if(!finite(now))return;
 state.waiter.pause(deadline-now);
}
__declspec(naked) static void __cdecl thunk() {
 __asm {
  pushfd
  pushad
  mov esi,esp
  sub esp,220h
  and esp,0fffffff0h
  fxsave [esp]
  fninit
  mov dword ptr [esp+200h],1f80h
  ldmxcsr dword ptr [esp+200h]
  cld
  mov eax,fs:[34h]
  push eax
  push esi
  push dword ptr [esi+8]
  call dword ptr [body]
  add esp,4
  pop esi
  pop eax
  mov fs:[34h],eax
  fxrstor [esp]
  mov esp,esi
  popad
  popfd
  ret
 }
}
inline const BYTE* original()noexcept {
 static const BYTE bytes[8]={0xeb,0x06,0x8d,0x9b,0x00,0x00,0x00,0x00};return bytes;
}
inline bool same(const BYTE* current,const BYTE* expected,unsigned count)noexcept {
 const volatile BYTE* source=current;
 for(unsigned i=0;i<count;++i)if(source[i]!=expected[i])return false;
 return true;
}
inline bool compatible(BYTE* base)noexcept {
 // Match the borrowed frame's deadline producer and the unchanged native tail,
 // including its relocated timer-manager slot. The 8-byte entry alone is not
 // a sufficient contract for a modified executable.
 static const BYTE before[]={0xdd,0x45,0xf8,0xdc,0x65,0xf0,0xdc,0x45,0xe8,0xdd,0x5d,0xf8,
  0xdd,0x45,0xe8,0xdc,0x5d,0xf8,0xdf,0xe0,0xf6,0xc4,0x05,0x7a,0x20};
 static const BYTE tail[]={0x8b,0x11,0xff,0x52,0x18,0xdd,0x55,0xe8,0xdc,0x5d,0xf8,
  0xdf,0xe0,0xf6,0xc4,0x05,0x7b,0xe8};
 DWORD slot=0;std::memcpy(&slot,base+0xcbd2,4);
 return same(base+0xcbaf,before,sizeof(before))&&
  same(base+0xcbc8,original(),8)&&base[0xcbd0]==0x8b&&base[0xcbd1]==0x0d&&
  slot==reinterpret_cast<DWORD>(base+0x59e2b8)&&same(base+0xcbd6,tail,sizeof(tail));
}
inline bool install(BYTE* base,Api api)noexcept {
 if(state.installed||!base||!api.thread||!api.protect||!api.flush||!api.process)return false;
 BYTE* const site=base+0xcbc8;
 if(!compatible(base))return false;
 if(!state.waiter.open(api))return false;
 state.ownerThread=api.thread();state.managerSlot=reinterpret_cast<void**>(base+0x59e2b8);
 state.expectedGetter=reinterpret_cast<Now>(base+0x330f0);state.site=site;body=&assist;
 state.patch[0]=0xe8;
 const DWORD displacement=reinterpret_cast<DWORD>(&thunk)-reinterpret_cast<DWORD>(site+5);
 std::memcpy(state.patch+1,&displacement,4);state.patch[5]=state.patch[6]=state.patch[7]=0x90;
 DWORD before=0;
 if(!api.protect(site,8,PAGE_EXECUTE_READWRITE,&before)){
  state.waiter.close();state.site=nullptr;return false;
 }
 state.installed=true;std::memcpy(site,state.patch,8);
 DWORD ignored=0;api.protect(site,8,before,&ignored);api.flush(api.process(),site,8);
 return true; // Permanent main-image thunk remains valid even on flush failure.
}
inline void finish()noexcept {
 if(!state.installed){state.waiter.close();return;}
 const auto& api=state.waiter.api;
 // Called after original WinMain returns, on the same owner thread. If an
 // external writer changed the site, keep storage/API lifetime until exit.
 if(api.thread()!=state.ownerThread||!same(state.site,state.patch,8))return;
 DWORD before=0;if(!api.protect(state.site,8,PAGE_EXECUTE_READWRITE,&before))return;
 std::memcpy(state.site,original(),8);DWORD ignored=0;
 api.protect(state.site,8,before,&ignored);api.flush(api.process(),state.site,8);
 state.installed=false;state.waiter.close();state.site=nullptr;
}
}
