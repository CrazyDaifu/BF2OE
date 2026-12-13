#include "loader_transaction.hpp"
#include <tlhelp32.h>
#include <cstdio>
#if !defined(_M_IX86)
#error Loader must be x86
#endif
namespace hudtx {
PidLock::~PidLock(){if(owned_)ReleaseMutex(handle_);if(handle_)CloseHandle(handle_);}
DWORD PidLock::Acquire(DWORD pid) {
 if(handle_||!pid)return ERROR_INVALID_PARAMETER;
 wchar_t name[80];swprintf_s(name,L"Global\\HudDiagnosticTransaction-%lu",pid);
 handle_=CreateMutexW(nullptr,FALSE,name);if(!handle_)return GetLastError();
 DWORD w=WaitForSingleObject(handle_,0);
 if(w==WAIT_OBJECT_0){owned_=true;return ERROR_SUCCESS;}
 // Abandoned ownership signals an uncertain prior operation: do NOT blindly retry.
 if(w==WAIT_ABANDONED){ReleaseMutex(handle_);return ERROR_RECOVERY_FAILURE;}
 return w==WAIT_TIMEOUT?ERROR_BUSY:GetLastError();
}
bool FrozenSession::Read(const void* p,void* out,SIZE_T n) const {SIZE_T got=0;return ReadProcessMemory(process_,p,out,n,&got)&&got==n;}
void FrozenSession::CloseEvents(){HANDLE hs[5]={ready_,go_,done_,cancel_,ack_};for(auto h:hs)if(h)CloseHandle(h);ready_=go_=done_=cancel_=ack_=nullptr;}
DWORD FrozenSession::ResumeOwned(){
 DWORD result=ERROR_SUCCESS;
 for(size_t i=threads_.size();i>0;--i){
  Thread& t=threads_[i-1];
  if(WaitForSingleObject(t.handle,0)==WAIT_OBJECT_0){CloseHandle(t.handle);threads_.erase(threads_.begin()+(i-1));continue;}
  if(ResumeThread(t.handle)==DWORD(-1)) {
   DWORD error=GetLastError();
   if(WaitForSingleObject(t.handle,0)!=WAIT_OBJECT_0){result=error;continue;}
  }
  CloseHandle(t.handle);threads_.erase(threads_.begin()+(i-1));
 }
 return result;
}
DWORD FrozenSession::SuspendStable() {
 // Stable snapshot while every non-worker thread is suspended. A hostile third-party
 // remote thread creator is outside this protocol; concurrent local target creators
 // are suspended too. Bounded churn causes cancellation, never a partial install.
 for(unsigned pass=0;pass<32;++pass) {
  HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)return GetLastError();
  THREADENTRY32 e={};e.dwSize=sizeof e;bool added=false;DWORD error=ERROR_SUCCESS;
  if(!Thread32First(snap,&e)){error=GetLastError();CloseHandle(snap);return error;}
  do {
   if(e.th32OwnerProcessID!=pid_||e.th32ThreadID==snapshot_.workerId)continue;
   bool found=false;for(const auto& t:threads_)if(t.id==e.th32ThreadID&&WaitForSingleObject(t.handle,0)!=WAIT_OBJECT_0){found=true;break;}if(found)continue;
   if(threads_.size()>=4096){error=ERROR_TOO_MANY_THREADS;break;}
   HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|SYNCHRONIZE|THREAD_QUERY_INFORMATION,FALSE,e.th32ThreadID);
   if(!h){error=GetLastError();break;}
   if(GetProcessIdOfThread(h)!=pid_){CloseHandle(h);error=ERROR_INVALID_THREAD_ID;break;}
   DWORD prior=SuspendThread(h);
   if(prior==DWORD(-1)){error=GetLastError();CloseHandle(h);break;}
   threads_.push_back({e.th32ThreadID,prior,h});added=true;
  }while(Thread32Next(snap,&e));
  if(!error&&GetLastError()!=ERROR_NO_MORE_FILES)error=GetLastError();CloseHandle(snap);
  if(error)return error;if(!added)return ERROR_SUCCESS;
 }
 return ERROR_BUSY;
}
DWORD FrozenSession::CheckPCs() {
 for(const auto& t:threads_) {
  if(WaitForSingleObject(t.handle,0)==WAIT_OBJECT_0)continue;
  CONTEXT c={};c.ContextFlags=CONTEXT_CONTROL;
  if(!GetThreadContext(t.handle,&c))return GetLastError();
  for(DWORD i=0;i<snapshot_.plan.rangeCount;++i) {const auto& r=snapshot_.plan.ranges[i];if(c.Eip>=r.begin&&c.Eip<r.end)return ERROR_BUSY;}
 }
 LONG active=-1,cache=-1,exports=-1;
 if(!Read(const_cast<const LONG*>(snapshot_.counters.activeHooks),&active,sizeof active)||!Read(const_cast<const LONG*>(snapshot_.counters.cacheLive),&cache,sizeof cache))return ERROR_READ_FAULT;
 if(!Read(const_cast<const LONG*>(snapshot_.counters.activeExports),&exports,sizeof exports))return ERROR_READ_FAULT;
 return active||cache||exports?ERROR_BUSY:ERROR_SUCCESS;
}
void FrozenSession::ReleaseExited() {
 for(const auto& t:threads_)CloseHandle(t.handle);threads_.clear();
 result_=ERROR_PROCESS_ABORTED;
}
struct FrozenSession::CleanupBackend {
 FrozenSession& s;
 bool processExited(){return WaitForSingleObject(s.process_,0)==WAIT_OBJECT_0;}
 void releaseExited(){s.ReleaseExited();}
 bool event(HANDLE& local,HANDLE remote) {
  if(!local && !DuplicateHandle(s.process_,remote,GetCurrentProcess(),&local,EVENT_MODIFY_STATE|SYNCHRONIZE,FALSE,0))return false;
  return SetEvent(local)!=FALSE;
 }
 bool cancel(){return event(s.cancel_,s.snapshot_.cancel);}
 bool resumeOwned(){return s.ResumeOwned()==ERROR_SUCCESS&&s.threads_.empty();}
 bool ack(){return event(s.ack_,s.snapshot_.ack);}
};
DWORD FrozenSession::Cleanup(DWORD timeout) {
 CleanupBackend b={*this};
 if(AdvanceCleanup(cleanup_,b)){terminal_=true;cleaning_=false;return result_;}
 // Failed resume/cancel/ACK is pending cleanup, NOT terminal. Keep every remaining
 // owned handle and the caller's PID mutex. Sleep only on the process-exit handle.
 if(timeout)WaitForSingleObject(process_,timeout==INFINITE?1000:timeout);
 if(AdvanceCleanup(cleanup_,b)){terminal_=true;cleaning_=false;return result_;}
 return ERROR_IO_PENDING;
}
DWORD FrozenSession::Abort(DWORD error) {
 // GO was not issued. Resume is safe even if CANCEL signaling needs retries;
 // terminal status nevertheless requires cancellation and ACK cleanup to finish.
 result_=error;cleaning_=true;
 cleanup_.cancelPending=snapshot_.cancel!=nullptr;
 cleanup_.ackPending=snapshot_.ack!=nullptr;
 return Cleanup(0);
}
DWORD FrozenSession::Begin(HANDLE process,DWORD pid,const Status* address,DWORD timeout) {
 if(process_||!process||!pid||!address||pid==GetCurrentProcessId())return ERROR_INVALID_PARAMETER;
 process_=process;pid_=pid;remote_=address;
 if(GetProcessId(process_)!=pid_)return ERROR_INVALID_PARAMETER;
 BOOL ownWow=FALSE,targetWow=FALSE;
 if(!IsWow64Process(GetCurrentProcess(),&ownWow)||!IsWow64Process(process_,&targetWow))return GetLastError();
 if(ownWow!=targetWow)return ERROR_BAD_EXE_FORMAT;
 if(!Read(remote_,&snapshot_,sizeof snapshot_))return ERROR_READ_FAULT;
 if(snapshot_.size!=sizeof(Status)||snapshot_.version!=kVersion||!snapshot_.workerId||snapshot_.epoch<=snapshot_.completedEpoch)return ERROR_INVALID_DATA;
 epoch_=snapshot_.epoch;
 worker_=OpenThread(SYNCHRONIZE|THREAD_QUERY_INFORMATION,FALSE,snapshot_.workerId);
 if(!worker_||GetProcessIdOfThread(worker_)!=pid_)return Abort(ERROR_INVALID_THREAD_ID);
 HANDLE src[5]={snapshot_.cancel,snapshot_.ack,snapshot_.ready,snapshot_.go,snapshot_.done};HANDLE* dst[5]={&cancel_,&ack_,&ready_,&go_,&done_};
 for(unsigned i=0;i<5;++i)if(!DuplicateHandle(process_,src[i],GetCurrentProcess(),dst[i],EVENT_MODIFY_STATE|SYNCHRONIZE,FALSE,0))return Abort(GetLastError());
 DWORD w=WaitForSingleObject(ready_,timeout);if(w!=WAIT_OBJECT_0)return Abort(w==WAIT_TIMEOUT?ERROR_TIMEOUT:GetLastError());
 if(!Read(remote_,&snapshot_,sizeof snapshot_))return Abort(ERROR_READ_FAULT);
 if(snapshot_.epoch!=epoch_||snapshot_.state!=static_cast<LONG>(State::Prepared)||snapshot_.plan.count==0||snapshot_.plan.count>kMaxPatches||snapshot_.plan.rangeCount==0||snapshot_.plan.rangeCount>kMaxRanges)return Abort(ERROR_INVALID_DATA);
 try {threads_.reserve(4096);} catch(...) {return Abort(ERROR_NOT_ENOUGH_MEMORY);} // loader-local only
 DWORD e=SuspendStable();if(e)return Abort(e);
 e=CheckPCs();if(e)return Abort(e);
 Status verify={};if(!Read(remote_,&verify,sizeof verify)||verify.epoch!=epoch_||verify.state!=static_cast<LONG>(State::Prepared))return Abort(ERROR_INVALID_STATE);
 if(!SetEvent(go_))return Abort(GetLastError());
 goIssued_=true;
 return Poll(0);
}
DWORD FrozenSession::Poll(DWORD timeout) {
 if(terminal_)return result_;
 if(cleaning_)return Cleanup(timeout);
 if(poisoned_) {
  // Durable recovery owner: neither discard handles nor release PID mutex while
  // target lives. Operator may end the target; this code never force-exits it.
  if(WaitForSingleObject(process_,timeout)==WAIT_OBJECT_0){ReleaseExited();terminal_=true;return result_;}
  return ERROR_IO_PENDING;
 }
 if(!goIssued_)return ERROR_NOT_READY;
 HANDLE waits[3]={done_,process_,worker_};
 DWORD w=WaitForMultipleObjects(3,waits,FALSE,timeout);Status current={};
 if(w==WAIT_OBJECT_0+1){ReleaseExited();terminal_=true;return result_;}
 bool read=Read(remote_,&current,sizeof current);
 // A timeout does NOT mean "nothing written". Retain ownership until matching
 // completion; terminal data are re-read after epoch publication (RPM can tear).
 if(!read||current.completedEpoch!=epoch_) {
  if(w==WAIT_OBJECT_0+2){poisoned_=true;result_=ERROR_RECOVERY_FAILURE;}
  return ERROR_IO_PENDING;
 }
 if(!Read(remote_,&current,sizeof current)||current.completedEpoch!=epoch_)return ERROR_IO_PENDING;
 if(current.state==static_cast<LONG>(State::Prepared)||current.state==static_cast<LONG>(State::Busy))return ERROR_IO_PENDING;
 poisoned_=current.state==static_cast<LONG>(State::Poisoned);
 result_=static_cast<DWORD>(current.error);
 if(poisoned_){result_=ERROR_RECOVERY_FAILURE;return ERROR_IO_PENDING;}
 cleaning_=true;cleanup_.ackPending=true;
 return Cleanup(0);
}
FrozenSession::~FrozenSession() {
 // Run normally polls to terminal. Early scope exit must preserve the same owner
 // lifecycle, including cleanup failure and poisoned process-level recovery.
 while(pending())Poll(INFINITE);
 CloseEvents();if(worker_)CloseHandle(worker_);
}
}
