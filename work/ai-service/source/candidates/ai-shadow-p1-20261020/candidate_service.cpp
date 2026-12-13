#include "candidate_service.h"
#include "spatial_algorithm.h"
#include <thread>
#include <stdexcept>
#include <cstring>
namespace aip1 {
using namespace aispatial;
using aicandidates::CandidateSet;
constexpr uint32_t Magic = 0x53504335, Protocol = 1;
struct Shared {
 uint32_t magic, protocol, bytes, delay;
 uint64_t session;
 volatile LONG state, stopRequested, exited;
 Snapshot input; CandidateSet output; aicandidates::Stats stats;
};
static LONG state(Shared* p) { return InterlockedCompareExchange(&p->state, 0, 0); }
static void require(bool b, const char* m) { if (!b) throw std::runtime_error(m); }
static void worker(Shared* p, HANDLE wake, HANDLE stop) {
 if (p->magic != Magic || p->protocol != Protocol || p->bytes != sizeof(Shared)) return;
 try {
  HANDLE events[] = {stop, wake};
  for (;;) {
   DWORD w = WaitForMultipleObjects(2, events, FALSE, INFINITE);
   if (w != WAIT_OBJECT_0 + 1 || InterlockedCompareExchange(&p->stopRequested,0,0)) break;
   if (InterlockedCompareExchange(&p->state,2,1) != 1) continue;
   if (p->delay && WaitForSingleObject(stop,p->delay) == WAIT_OBJECT_0) break;
   p->stats = {}; p->output = aicandidates::build(p->input,8.0,&p->stats);
   InterlockedExchange(&p->state,3);
  }
 } catch (...) { /* Host observes exited; no silent fallback computation. */ }
 InterlockedExchange(&p->exited,1);
}
struct CandidateService::Impl {
 HANDLE mapping = nullptr, wake = nullptr, stop = nullptr, process = nullptr, job = nullptr;
 Shared* p = nullptr; std::thread thread;
 bool alive() const {
  return p && !InterlockedCompareExchange(&p->exited,0,0) &&
   (!process || WaitForSingleObject(process,0) == WAIT_TIMEOUT);
 }
 ~Impl() {
  if (p) InterlockedExchange(&p->stopRequested,1);
  if (stop) SetEvent(stop);
  if (thread.joinable()) thread.join();
  if (process) {
   if (WaitForSingleObject(process,2000) == WAIT_TIMEOUT) {
    TerminateProcess(process,2); WaitForSingleObject(process,2000);
   }
   CloseHandle(process);
  }
  if (job) CloseHandle(job);
  if (p) UnmapViewOfFile(p);
  if (mapping) CloseHandle(mapping);
  if (wake) CloseHandle(wake);
  if (stop) CloseHandle(stop);
 }
};
CandidateService::CandidateService() = default;
CandidateService::~CandidateService() = default;
void CandidateService::shutdown() { impl.reset(); }
uint64_t CandidateService::session() const { return impl ? impl->p->session : 0; }
void CandidateService::init(Mode mode, const std::wstring& executable, uint32_t delay) {
 shutdown(); auto q = std::make_unique<Impl>();
 // Counter is process-local; PID plus QPC plus counter identifies named service objects.
 alignas(8) static volatile LONG64 serial = 0;
 const uint64_t token = uint64_t(InterlockedIncrement64(&serial));
 const std::wstring base = L"Local\\BF2AICandidates_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(now()) + L"_" + std::to_wstring(token);
 q->mapping = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),(base+L"_map").c_str());
 require(q->mapping != nullptr && GetLastError() != ERROR_ALREADY_EXISTS,"create unique mapping");
 q->p = static_cast<Shared*>(MapViewOfFile(q->mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared))); require(q->p != nullptr,"map view");
 ZeroMemory(q->p,sizeof(Shared)); q->p->magic = Magic; q->p->protocol = Protocol; q->p->bytes = sizeof(Shared); q->p->delay = delay; q->p->session = token;
 q->wake = CreateEventW(nullptr,FALSE,FALSE,(base+L"_wake").c_str());
 q->stop = CreateEventW(nullptr,TRUE,FALSE,(base+L"_stop").c_str()); require(q->wake && q->stop,"events");
 if (mode == Mode::Thread) q->thread = std::thread(worker,q->p,q->wake,q->stop);
 else {
  require(!executable.empty(),"worker executable required");
  q->job = CreateJobObjectW(nullptr,nullptr); require(q->job != nullptr,"create worker job");
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  require(SetInformationJobObject(q->job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) != 0,"configure worker lifetime job");
  std::wstring cmd = L"\"" + executable + L"\" --worker " + base;
  STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
  require(CreateProcessW(executable.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW | CREATE_SUSPENDED,nullptr,nullptr,&si,&pi) != 0,"spawn worker");
  q->process = pi.hProcess;
  // Child cannot execute before job membership. Failure tears down only this child.
  const bool assigned = AssignProcessToJobObject(q->job,q->process) != 0;
  const DWORD resumed = assigned ? ResumeThread(pi.hThread) : DWORD(-1);
  CloseHandle(pi.hThread);
  require(assigned,"assign worker lifetime job");
  require(resumed != DWORD(-1),"resume worker");
 }
 impl = std::move(q);
}
Submit CandidateService::try_submit(const Snapshot& s) {
 if (!impl || !impl->alive()) return Submit::Dead;
 if (s.entities > EntityCapacity || s.bots > BotCapacity || !s.epoch || !s.sequence) return Submit::Invalid;
 if (state(impl->p) != 0) return Submit::Busy;
 impl->p->input = s; impl->p->input.service_session = session();
 InterlockedExchange(&impl->p->state,1);
 if (!SetEvent(impl->wake)) { InterlockedExchange(&impl->p->exited,1); return Submit::Dead; }
 return Submit::Submitted;
}
Take CandidateService::try_take(CandidateSet& out, aicandidates::Stats& stats, uint32_t epoch) {
 if (!impl || !impl->alive()) return Take::Dead;
 if (state(impl->p) != 3) return Take::Empty;
 // A stale batch still releases the one slot; the caller receives no stale output.
 const bool stale = impl->p->output.service_session != session() || impl->p->output.epoch != epoch;
 if (!stale) { out = impl->p->output; stats = impl->p->stats; }
 InterlockedExchange(&impl->p->state,0);
 return stale ? Take::Stale : Take::Ready;
}
void CandidateService::terminate_child_for_test() {
 require(impl && impl->process,"process fixture only");
 require(TerminateProcess(impl->process,7) != 0 && WaitForSingleObject(impl->process,2000) == WAIT_OBJECT_0,"terminate own worker");
}
int worker_main(const std::wstring& base) {
 HANDLE m = OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,(base+L"_map").c_str()); if (!m) return 2;
 auto p = static_cast<Shared*>(MapViewOfFile(m,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
 HANDLE wake = OpenEventW(SYNCHRONIZE,FALSE,(base+L"_wake").c_str());
 HANDLE stop = OpenEventW(SYNCHRONIZE,FALSE,(base+L"_stop").c_str());
 int code = 0;
 if (!p || !wake || !stop) code = 3;
 else { worker(p,wake,stop); }
 if (p) UnmapViewOfFile(p); if (wake) CloseHandle(wake); if (stop) CloseHandle(stop); CloseHandle(m); return code;
}
}
