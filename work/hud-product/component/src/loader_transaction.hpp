#pragma once
#include "transaction.hpp"
#include "cleanup_core.hpp"
#include <vector>
namespace hudtx {
// The same lock must remain held across preflight, remote LoadLibrary, prepare,
// every pending Poll, and final status inspection. Never abandon a pending session.
class PidLock {
 HANDLE handle_=nullptr; bool owned_=false;
public:
 PidLock()=default; PidLock(const PidLock&)=delete; PidLock& operator=(const PidLock&)=delete;
 ~PidLock(); DWORD Acquire(DWORD pid);
};
class FrozenSession {
 struct Thread {DWORD id,prior;HANDLE handle;};
 HANDLE worker_=nullptr,process_=nullptr,ready_=nullptr,go_=nullptr,done_=nullptr,cancel_=nullptr,ack_=nullptr;
 const Status* remote_=nullptr; DWORD pid_=0; LONG epoch_=0;
 std::vector<Thread> threads_; Status snapshot_={};
 CleanupState cleanup_; bool cleaning_=false;
 bool goIssued_=false,terminal_=false,poisoned_=false; DWORD result_=ERROR_NOT_READY;
 bool Read(const void*,void*,SIZE_T) const; DWORD SuspendStable(); DWORD CheckPCs(); DWORD ResumeOwned();
 struct CleanupBackend;
 DWORD Cleanup(DWORD timeoutMs); void ReleaseExited();
 DWORD Abort(DWORD); void CloseEvents();
public:
 FrozenSession()=default; FrozenSession(const FrozenSession&)=delete; FrozenSession& operator=(const FrozenSession&)=delete;
 // Destructor retains ownership through GO, resume/ACK retries and poisoned
 // recovery. Poisoned text is never resumed; wait for operator/process exit.
 ~FrozenSession();
 DWORD Begin(HANDLE process,DWORD pid,const Status* remoteStatus,DWORD readyTimeoutMs=5000);
 DWORD Poll(DWORD timeoutMs);
 bool pending() const {return !terminal_&&(goIssued_||cleaning_||poisoned_);}
 bool poisoned() const {return poisoned_;}
};
}
