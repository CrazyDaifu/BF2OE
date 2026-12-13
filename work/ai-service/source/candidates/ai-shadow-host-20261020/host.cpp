#include "spatial_service.h"
#include "spatial_algorithm.h"
#include "shadow_consumer.h"
#include <iostream>
#include <stdexcept>
#include <memory>
#include <cstring>
#include <set>
#include <cmath>
#include <io.h>
#include <fcntl.h>
using namespace aispatial;

static void require(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
template<class T> static T readValue() {
 T v{}; std::cin.read(reinterpret_cast<char*>(&v),sizeof(v));
 require(bool(std::cin),"truncated input"); return v;
}
static std::wstring workerPath() {
 wchar_t path[32768]; const DWORD n=GetModuleFileNameW(nullptr,path,32768);
 require(n>0 && n<32768,"host module path");
 std::wstring value(path); return value.substr(0,value.find_last_of(L"\\/")+1)+L"spatial_worker.exe";
}
int wmain(int argc,wchar_t** argv) {
 try {
  require(argc==3,"usage: ai_shadow_host thread|process max_age_ms");
  const std::wstring mode(argv[1]); require(mode==L"thread" || mode==L"process","invalid mode");
  size_t consumed=0; const std::wstring ageText(argv[2]); const int age=std::stoi(ageText,&consumed);
  require(consumed==ageText.size() && age>=1 && age<=1000,"invalid diagnostic max age");
  require(_setmode(_fileno(stdin),_O_BINARY)!=-1,"binary stdin");
  char magic[8]; std::cin.read(magic,8);
  require(bool(std::cin) && std::memcmp(magic,"B2LIVE01",8)==0 && readValue<uint32_t>()==1,"input protocol");
  Service service; service.init(mode==L"thread"?Mode::Thread:Mode::Process,workerPath());
  ShadowConsumer consumer;
  auto current=std::make_unique<Snapshot>(); auto prior=std::make_unique<Snapshot>(); auto submitted=std::make_unique<Snapshot>(); auto result=std::make_unique<Result>();
  bool havePrior=false; uint32_t revision=0,frames=0,submits=0,busy=0,accepted=0,rejected=0;
  int64_t qpcFrequency; LARGE_INTEGER f; QueryPerformanceFrequency(&f); qpcFrequency=f.QuadPart;
  std::cout << "{\"record\":\"ready\",\"scope\":\"EXTERNAL_AI_SHADOW_HOST\",\"engine_apply_allowed\":false,\"service_session\":" << service.session() << "}" << std::endl;
  while(std::cin.peek()!=std::char_traits<char>::eof()) {
   *current={}; current->epoch=readValue<uint32_t>(); current->sequence=readValue<uint32_t>();
   current->entities=readValue<uint32_t>(); current->sourceScope=readValue<uint32_t>();
   current->captureStartNs=readValue<uint64_t>(); current->captureEndNs=readValue<uint64_t>();
   require(current->epoch && current->sequence && current->entities<=256 &&
           (current->sourceScope==1 || current->sourceScope==2) && current->captureEndNs>=current->captureStartNs,"batch header");
   if(havePrior) {
    require(current->epoch>=prior->epoch && (current->epoch!=prior->epoch || current->sequence>prior->sequence),"unordered batch");
    if(current->epoch==prior->epoch) require(current->sourceScope==prior->sourceScope &&
       current->captureStartNs>=prior->captureStartNs && current->captureEndNs>=prior->captureEndNs,"capture provenance changed");
   }
   current->bots=std::min(current->entities,BotCapacity);
   std::set<uint32_t> tokens;
   for(uint32_t n=0;n<current->entities;++n) {
    const uint32_t token=readValue<uint32_t>(), team=readValue<uint32_t>();
    const float x=readValue<float>(),z=readValue<float>();
    require(token && tokens.insert(token).second && (team==1 || team==2) &&
      std::isfinite(x) && std::isfinite(z) && std::abs(x)<=1000000.f && std::abs(z)<=1000000.f,"row identity/team/position");
    current->objects[n]={token,token,team,1,0,x,z};
    if(n<current->bots) current->actors[n]={token,token,team,1,x,z};
   }
   const bool same=havePrior && current->epoch==prior->epoch && current->entities==prior->entities &&
      current->bots==prior->bots && !std::memcmp(current->objects,prior->objects,current->entities*sizeof(Entity)) &&
      !std::memcmp(current->actors,prior->actors,current->bots*sizeof(Bot));
   if(!same) { require(revision!=UINT32_MAX,"scene revision exhausted"); ++revision; }
   current->sceneRevision=revision; current->service_session=service.session(); current->created=now();
   const Take take=service.try_take(*result,current->epoch);
   const char* decision="no_result";
   if(take==Take::Ready) {
    require(equal(*result,brute(*submitted)),"shadow result differs from same-batch oracle");
    const auto d=consumer.inspect(*result,*current,service.session(),now(),qpcFrequency*age/1000);
    decision=decision_name(d); if(d==Decision::DiagnosticAccepted) ++accepted; else ++rejected;
   } else if(take==Take::Stale) { consumer.cancel_pending(); decision="stale_epoch_or_session"; ++rejected; }
   else require(take!=Take::Dead,"worker died");
   const Submit status=service.try_submit(*current);
   require(status==Submit::Submitted || status==Submit::Busy,"worker rejected input or died");
   if(status==Submit::Submitted) {
    require(consumer.remember_submitted(*current,service.session())==Remember::Recorded,"consumer pending state"); *submitted=*current; ++submits;
   } else ++busy;
   ++frames; *prior=*current; havePrior=true;
   std::cout << "{\"record\":\"tick\",\"scope\":\"EXTERNAL_AI_SHADOW_HOST\",\"engine_apply_allowed\":false,\"epoch\":" << current->epoch
    << ",\"sequence\":" << current->sequence << ",\"observed_entities\":" << current->entities << ",\"source_scope\":" << current->sourceScope
    << ",\"capture_start_ns\":" << current->captureStartNs << ",\"capture_end_ns\":" << current->captureEndNs
    << ",\"submitted\":" << (status==Submit::Submitted?"true":"false") << ",\"decision\":\"" << decision << "\",\"result_sequence\":";
   if(take==Take::Ready) std::cout << result->sequence; else std::cout << "null";
   std::cout << ",\"same_batch_oracle\":" << (take==Take::Ready?"true":"null") << ",\"result_queries\":";
   if(take==Take::Ready) std::cout << result->bots; else std::cout << "null";
   std::cout << ",\"diagnostic_accepted_total\":" << accepted << ",\"rejected_total\":" << rejected << "}" << std::endl;
  }
  // No final drain: this host models a non-waiting consumer. Pending work is abandoned.
  consumer.cancel_pending(); service.shutdown();
  std::cout << "{\"record\":\"stopped\",\"scope\":\"EXTERNAL_AI_SHADOW_HOST\",\"engine_apply_allowed\":false,\"frames\":" << frames
   << ",\"submitted\":" << submits << ",\"busy\":" << busy << ",\"diagnostic_accepted\":" << accepted << ",\"rejected\":" << rejected << "}" << std::endl;
  return 0;
 } catch(const std::exception& e) { std::cerr << e.what() << std::endl; return 1; }
}
