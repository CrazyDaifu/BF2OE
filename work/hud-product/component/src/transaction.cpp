#include "transaction.hpp"
#include "transaction_core.hpp"
#if !defined(_M_IX86)
#error Transaction implementation requires MSVC x86
#endif
namespace hudtx {
static Status s={};
static volatile LONG initGate=0, controlGate=0;
static HANDLE requestEvent=nullptr, workerHandle=nullptr;
static Op pending=Op::Install;
static Plan installedPlan={};
static bool Equal(const volatile BYTE* a,const volatile BYTE* b,DWORD n) {for(DWORD i=0;i<n;++i)if(a[i]!=b[i])return false;return true;}
static bool Quiet(bool frozen=false) {return InterlockedCompareExchange(s.counters.activeHooks,0,0)==0 && InterlockedCompareExchange(s.counters.cacheLive,0,0)==0 && (!frozen || InterlockedCompareExchange(s.counters.activeExports,0,0)==0);}
// Normal/expected access-fault path: no application heap, snapshots, thread
// creation, COM or dynamic imports. SEH runtime reachability needs binary audit;
// unknown exceptions are NOT claimed safe, recovered, or lock-free.
static_assert(EXCEPTION_ACCESS_VIOLATION==0xC0000005UL && EXCEPTION_IN_PAGE_ERROR==0xC0000006UL,"SEH code contract");
// Only a prepared worker enters this function, while loader owns suspension increments.
struct Backend {
 explicit Backend(const Plan& plan):p(plan),error(ERROR_SUCCESS),savedError(ERROR_SUCCESS) {}
 const Plan& p; DWORD old[kMaxPatches]; bool open[kMaxPatches]; DWORD error,savedError;
 void reset(unsigned i){old[i]=0;open[i]=false;}
 bool writable(unsigned i,bool first) {
  if(open[i])return true;
  DWORD prior=0;
  if(!VirtualProtect(p.patches[i].address,p.patches[i].length,PAGE_EXECUTE_READWRITE,&prior)){error=GetLastError();return false;}
  if(first)old[i]=prior;open[i]=true;return true;
 }
 bool write(unsigned i,bool install) {
  const Patch& q=p.patches[i];
  __try {for(DWORD j=0;j<q.length;++j)reinterpret_cast<volatile BYTE*>(q.address)[j]=(install?q.replacement:q.original)[j];return true;}
  __except(ExpectedMemoryAccessFault(GetExceptionCode()) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH){error=ERROR_NOACCESS;return false;}
 }
 bool restore(unsigned i) {
  DWORD ignored=0;
  if(!VirtualProtect(p.patches[i].address,p.patches[i].length,old[i],&ignored)){error=GetLastError();return false;}
  open[i]=false;return true;
 }
 bool flush(unsigned i) {
  if(!FlushInstructionCache(GetCurrentProcess(),p.patches[i].address,p.patches[i].length)){error=GetLastError();return false;}return true;
 }
 void preserveError(){savedError=error;}
};
static DWORD Frozen(bool install,bool& poisoned) {
 __try {
  if(!Quiet(true))return ERROR_BUSY;
  for(DWORD i=0;i<s.plan.count;++i) {
   const Patch& q=s.plan.patches[i];
   if(!Equal(q.address,install?q.original:q.replacement,q.length))return ERROR_REVISION_MISMATCH;
  }
 } __except(ExpectedMemoryAccessFault(GetExceptionCode()) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {return ERROR_NOACCESS;}
 Backend b(s.plan);
 return ExecutePatchSet(s.plan,install,b,poisoned)?ERROR_SUCCESS:b.savedError;
}
static DWORD WINAPI Worker(void*) {
 for(;;) {
  if(WaitForSingleObject(requestEvent,INFINITE)!=WAIT_OBJECT_0)return ERROR_INVALID_HANDLE;
  InterlockedExchange(&s.state,static_cast<LONG>(State::Prepared));
  SetEvent(s.ready);
  HANDLE choices[2]={s.cancel,s.go};
  DWORD w=WaitForMultipleObjects(2,choices,FALSE,INFINITE);
  bool poisoned=false;
  DWORD error=(w==WAIT_OBJECT_0+1)?Frozen(pending==Op::Install,poisoned):ERROR_CANCELLED;
  if(error==ERROR_SUCCESS) {
   InterlockedExchange(&s.installed,pending==Op::Install?1:0);
   // Authority is diagnostic admission only; corrective APPLY is never enabled here.
   InterlockedExchange(s.counters.authority,pending==Op::Install?1:0);
  }
  InterlockedExchange(&s.error,error);
  State end=poisoned?State::Poisoned:(error==ERROR_SUCCESS||error==ERROR_CANCELLED ? (s.installed?State::Installed:State::Idle):State::Error);
  InterlockedExchange(&s.state,static_cast<LONG>(end));
  InterlockedExchange(&s.completedEpoch,s.epoch);
  // Everything affecting target text/protection/counters has unwound before DONE.
  SetEvent(s.done);
  // Keep gate until loader acknowledges completion AFTER restoring its owned
  // suspension increments. Concurrent exported Start/Stop cannot reset DONE.
  if(WaitForSingleObject(s.ack,INFINITE)!=WAIT_OBJECT_0)return ERROR_INVALID_HANDLE;
  InterlockedExchange(&controlGate,0);
 }
}
static DWORD InitFailed(DWORD e) {
 HANDLE hs[6]={s.ready,s.go,s.done,s.cancel,s.ack,requestEvent};
 for(unsigned i=0;i<6;++i)if(hs[i])CloseHandle(hs[i]);
 s.ready=s.go=s.done=s.cancel=s.ack=requestEvent=nullptr;s.workerId=0;
 InterlockedExchange(&s.error,e);InterlockedExchange(&s.state,static_cast<LONG>(State::Error));
 InterlockedExchange(&initGate,0);return e;
}
DWORD Initialize(Counters c) {
 LONG init=InterlockedCompareExchange(&initGate,1,0);
 if(init!=0)return init==2?ERROR_SUCCESS:ERROR_BUSY;
 if(!c.activeHooks||!c.cacheLive||!c.authority||!c.activeExports)return InitFailed(ERROR_INVALID_PARAMETER);
 s.size=sizeof s; s.version=kVersion; s.counters=c;
 HANDLE* events[6]={&s.ready,&s.go,&s.done,&s.cancel,&s.ack,&requestEvent};
 for(unsigned i=0;i<6;++i) {
  *events[i]=CreateEventW(nullptr,i<5?TRUE:FALSE,FALSE,nullptr);
  if(!*events[i])return InitFailed(GetLastError());
 }
 HMODULE self=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&Initialize),&self))return InitFailed(GetLastError());
 workerHandle=CreateThread(nullptr,0,Worker,nullptr,0,&s.workerId);
 if(!workerHandle)return InitFailed(GetLastError()); // module stays pinned; safe retry
 InterlockedExchange(&s.state,static_cast<LONG>(State::Idle));
 InterlockedExchange(&initGate,2);return ERROR_SUCCESS;
}
static bool Valid(const Plan& p) {
 if(!p.count||p.count>kMaxPatches||!p.rangeCount||p.rangeCount>kMaxRanges)return false;
 for(DWORD i=0;i<p.rangeCount;++i)if(p.ranges[i].begin>=p.ranges[i].end)return false;
 for(DWORD i=0;i<p.count;++i) {
  const Patch& q=p.patches[i]; DWORD a=reinterpret_cast<DWORD>(q.address);
  if(q.length<5||q.length>8||a>MAXDWORD-q.length||(a>>12)!=((a+q.length-1)>>12))return false;
  MEMORY_BASIC_INFORMATION mbi={};
  if(!VirtualQuery(q.address,&mbi,sizeof mbi)||mbi.State!=MEM_COMMIT||(mbi.Protect&PAGE_GUARD))return false;
  if(!(mbi.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
  for(DWORD j=0;j<i;++j) {DWORD b=reinterpret_cast<DWORD>(p.patches[j].address);if(a<b+p.patches[j].length&&b<a+q.length)return false;}
  bool covered=false; for(DWORD j=0;j<p.rangeCount;++j)if(p.ranges[j].begin<=a && p.ranges[j].end>=a+q.length)covered=true;
  if(!covered)return false;
 }
 return true;
}
DWORD Prepare(Op op,const Plan* plan) {
 if(InterlockedCompareExchange(&initGate,2,2)!=2)return ERROR_NOT_READY;
 if(InterlockedCompareExchange(&controlGate,1,0)!=0)return ERROR_BUSY;
 DWORD e=ERROR_SUCCESS;
 if(s.state==static_cast<LONG>(State::Poisoned))e=ERROR_INVALID_STATE;
 else if(op!=Op::Install&&op!=Op::Remove)e=ERROR_INVALID_PARAMETER;
 else if(op==Op::Install && s.installed)e=ERROR_ALREADY_EXISTS;
 else if(op==Op::Remove && !s.installed)e=ERROR_NOT_FOUND;
 else {
  if(op==Op::Remove)InterlockedExchange(s.counters.authority,0);
  if(!Quiet())e=ERROR_BUSY;
  else if(op==Op::Install) {
   __try {if(!plan)e=ERROR_INVALID_PARAMETER;else installedPlan=*plan;}__except(EXCEPTION_EXECUTE_HANDLER){e=ERROR_NOACCESS;}
   if(!e&&!Valid(installedPlan))e=ERROR_INVALID_DATA;
  }
 }
 if(e){InterlockedExchange(&controlGate,0);return e;}
 s.plan=installedPlan;pending=op;
 ResetEvent(s.ready);ResetEvent(s.go);ResetEvent(s.done);ResetEvent(s.cancel);ResetEvent(s.ack);
 InterlockedExchange(&s.error,0);InterlockedIncrement(&s.epoch);
 InterlockedExchange(&s.state,static_cast<LONG>(State::Busy));
 if(!SetEvent(requestEvent)){e=GetLastError();InterlockedExchange(&s.state,static_cast<LONG>(State::Error));InterlockedExchange(&controlGate,0);}
 return e;
}
const Status* GetStatus(){return &s;}
}
