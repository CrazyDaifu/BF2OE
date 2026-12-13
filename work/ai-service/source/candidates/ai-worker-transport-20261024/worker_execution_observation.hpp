#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef NOGDI
#define NOGDI
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

// Observation only. Each slot has one compute-thread writer; callers inspect
// it only after the existing Pool completion barrier. No IPC or search input.
namespace worker_execution {
constexpr unsigned max_threads=4, max_processors=64, max_cpu_sets=256;
constexpr const char* prefix="BF2OE_WORKER_EXEC_V1 ";
struct Processor {uint16_t group=0;uint8_t number=0;uint64_t samples=0;};
struct Thread {
 uint32_t id=0;uint64_t jobs=0,active_batches=0,samples=0,unavailable=0,overflow=0;
 unsigned used=0;std::array<Processor,max_processors> processors{};
};
class Observation {
 unsigned count_;unsigned untracked_;std::array<Thread,max_threads> threads_{};
 bool affinity_ok_=false,cpu_sets_ok_=false,processor_api_=false;
 uint64_t process_mask_=0,system_mask_=0;uint32_t affinity_error_=0,cpu_sets_error_=0,cpu_sets_required_=0;
 std::array<uint32_t,max_cpu_sets> cpu_sets_{};
#ifdef _WIN32
 using CurrentProcessor=void(WINAPI*)(PPROCESSOR_NUMBER);
 using DefaultCpuSets=BOOL(WINAPI*)(HANDLE,PULONG,ULONG,PULONG);
 CurrentProcessor current_processor_=nullptr;
 template<class F> static F optional(HMODULE module,const char*name) noexcept {
  F result=nullptr;auto address=module?GetProcAddress(module,name):nullptr;
  static_assert(sizeof(result)==sizeof(address),"Windows function pointer shape");
  std::memcpy(&result,&address,sizeof(result));return result;
 }
#endif
public:
 explicit Observation(unsigned count) noexcept:count_(count>max_threads?max_threads:count),untracked_(count-count_) {
#ifdef _WIN32
  auto kernel=GetModuleHandleW(L"kernel32.dll");
  current_processor_=optional<CurrentProcessor>(kernel,"GetCurrentProcessorNumberEx");processor_api_=current_processor_!=nullptr;
  DWORD_PTR process=0,system=0;affinity_ok_=GetProcessAffinityMask(GetCurrentProcess(),&process,&system)!=FALSE;
  if(affinity_ok_){process_mask_=static_cast<uint64_t>(process);system_mask_=static_cast<uint64_t>(system);}else affinity_error_=GetLastError();
  auto sets=optional<DefaultCpuSets>(kernel,"GetProcessDefaultCpuSets");
  if(sets){ULONG needed=0;std::array<ULONG,max_cpu_sets> ids{};
   cpu_sets_ok_=sets(GetCurrentProcess(),ids.data(),max_cpu_sets,&needed)!=FALSE;cpu_sets_required_=needed;
   if(cpu_sets_ok_&&needed<=max_cpu_sets){for(unsigned i=0;i<needed;++i)cpu_sets_[i]=ids[i];}
   else {cpu_sets_ok_=false;cpu_sets_error_=needed>max_cpu_sets?ERROR_INSUFFICIENT_BUFFER:GetLastError();}
  }else cpu_sets_error_=ERROR_PROC_NOT_FOUND;
#endif
 }
 void record(unsigned slot,uint16_t group,uint8_t number) noexcept {
  if(slot>=count_)return;auto&t=threads_[slot];++t.samples;
  if(number>=64){++t.overflow;return;}
  for(unsigned i=0;i<t.used;++i)if(t.processors[i].group==group&&t.processors[i].number==number){++t.processors[i].samples;return;}
  if(t.used==max_processors){++t.overflow;return;}
  t.processors[t.used++]={group,number,1};
 }
 void job(unsigned slot,bool first_in_batch) noexcept {
  if(slot>=count_)return;auto&t=threads_[slot];++t.jobs;if(!first_in_batch)return;++t.active_batches;
#ifdef _WIN32
  if(!t.id)t.id=GetCurrentThreadId();
  if(current_processor_){PROCESSOR_NUMBER p{};current_processor_(&p);record(slot,p.Group,p.Number);return;}
#endif
  ++t.unavailable;
 }
 const Thread& thread(unsigned slot)const noexcept{return threads_[slot];}
 void emit(std::ostream&out,const char*lane,uint64_t generation,uint64_t completed_batches)const noexcept {
  // Normal QUIT only. Failure to format/write observation must not change exit.
  try {std::ostringstream s;s<<prefix<<"{\"schema\":1,\"samplePolicy\":\"first-job-per-active-thread-per-batch\",\"lane\":\""<<lane
    <<"\",\"graphGeneration\":"<<generation<<",\"completedBatches\":"<<completed_batches<<",\"configuredThreads\":"<<count_
    <<",\"untrackedThreadSlots\":"<<untracked_<<",\"processorApiAvailable\":"<<(processor_api_?"true":"false")
    <<",\"process\":{\"affinityAvailable\":"<<(affinity_ok_?"true":"false")<<",\"affinityError\":"<<affinity_error_
    <<",\"processMask\":\"0x"<<std::hex<<process_mask_<<"\",\"systemMask\":\"0x"<<system_mask_<<std::dec
    <<"\",\"defaultCpuSetsAvailable\":"<<(cpu_sets_ok_?"true":"false")<<",\"defaultCpuSetsError\":"<<cpu_sets_error_
    <<",\"defaultCpuSetsRequired\":"<<cpu_sets_required_<<",\"defaultCpuSetIds\":[";
   if(cpu_sets_ok_)for(unsigned i=0;i<cpu_sets_required_;++i){if(i)s<<',';s<<cpu_sets_[i];}s<<"]},\"threads\":[";
   for(unsigned i=0;i<count_;++i){if(i)s<<',';const auto&t=threads_[i];s<<"{\"slot\":"<<i<<",\"threadId\":"<<t.id<<",\"jobs\":"<<t.jobs
     <<",\"activeBatches\":"<<t.active_batches<<",\"processorSamples\":"<<t.samples<<",\"unavailable\":"<<t.unavailable
     <<",\"overflow\":"<<t.overflow<<",\"logicalProcessors\":[";
    for(unsigned k=0;k<t.used;++k){if(k)s<<',';const auto&p=t.processors[k];s<<"{\"group\":"<<p.group<<",\"number\":"<<unsigned(p.number)<<",\"samples\":"<<p.samples<<'}';}s<<"]}";
   }s<<"]}";const auto line=s.str();if(line.size()<=32768)out<<line<<'\n';
  }catch(...){}
 }
};
}
