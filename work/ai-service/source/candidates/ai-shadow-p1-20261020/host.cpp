#include "candidate_service.h"
#include "spatial_algorithm.h"
#include <iostream>
#include <stdexcept>
#include <memory>
#include <cstring>
#include <set>
#include <cmath>
#include <limits>
#include <io.h>
#include <fcntl.h>
using namespace aispatial;
static void require(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
template<class T> static T readValue() {
 T v{}; std::cin.read(reinterpret_cast<char*>(&v),sizeof(v)); require(bool(std::cin),"truncated input"); return v;
}
static std::wstring workerPath() {
 wchar_t path[32768]; DWORD n=GetModuleFileNameW(nullptr,path,32768); require(n>0 && n<32768,"module path");
 std::wstring s(path); return s.substr(0,s.find_last_of(L"\\/")+1)+L"candidate_worker.exe";
}
// Independent all-pairs expanded-radius bit oracle, including self rows just as
// the geometric broad phase specifies. This is diagnostic cost, not migration.
static uint64_t candidateOracle(const Snapshot& s,const aicandidates::CandidateSet& c) {
 require(c.valid==1 && c.service_session==s.service_session && c.epoch==s.epoch && c.sequence==s.sequence &&
   c.sceneRevision==s.sceneRevision && c.created==s.created && c.sourceScope==s.sourceScope &&
   c.captureStartNs==s.captureStartNs && c.captureEndNs==s.captureEndNs &&
   c.entities==s.entities && c.queries==s.bots && c.margin==8.0,"candidate binding");
 const double infinity=std::numeric_limits<double>::infinity();
 const double outer=std::nextafter(88.0,infinity), limit=std::nextafter(outer*outer,infinity);
 uint64_t count=0;
 for(uint32_t i=0;i<s.entities;++i) require(c.entitiesIdentity[i].id==s.objects[i].id &&
   c.entitiesIdentity[i].observation_token==s.objects[i].observation_token,"candidate entity identity");
 for(uint32_t b=0;b<BotCapacity;++b) {
  if(b<s.bots) require(c.queriesIdentity[b].id==s.actors[b].id &&
    c.queriesIdentity[b].observation_token==s.actors[b].observation_token,"candidate query identity");
  for(uint32_t i=0;i<EntityCapacity;++i) {
   bool expected=false;
   if(b<s.bots && i<s.entities) { double x=double(s.objects[i].x)-s.actors[b].x,z=double(s.objects[i].z)-s.actors[b].z; expected=x*x+z*z<=limit; }
   const bool actual=(c.bits[b][i/64]&(uint64_t(1)<<(i%64)))!=0;
   require(actual==expected,"expanded-radius candidate oracle"); count+=actual;
  }
 }
 return count;
}
int wmain(int argc,wchar_t** argv) {
 try {
  require(argc==3,"usage: ai_shadow_host_p1 thread|process max_age_ms");
  const std::wstring mode(argv[1]); require(mode==L"thread" || mode==L"process","invalid mode");
  size_t used=0; const std::wstring ageText(argv[2]); int age=std::stoi(ageText,&used);
  require(used==ageText.size() && age>=1 && age<=1000,"invalid max age");
  require(_setmode(_fileno(stdin),_O_BINARY)!=-1,"binary stdin");
  char magic[8]; std::cin.read(magic,8); require(bool(std::cin) && std::memcmp(magic,"B2LIVE01",8)==0 && readValue<uint32_t>()==1,"input protocol");
  aip1::CandidateService service; service.init(mode==L"thread"?Mode::Thread:Mode::Process,workerPath());
  auto current=std::make_unique<Snapshot>(), prior=std::make_unique<Snapshot>(), submitted=std::make_unique<Snapshot>();
  auto candidate=std::make_unique<aicandidates::CandidateSet>();
  bool havePrior=false,pending=false; uint32_t frames=0,submits=0,busy=0,refined=0,stale=0,expired=0;
  LARGE_INTEGER frequency; QueryPerformanceFrequency(&frequency);
  std::cout << "{\"record\":\"ready\",\"scope\":\"EXTERNAL_AI_CANDIDATE_SHADOW_HOST\",\"engine_apply_allowed\":false,\"margin\":8,\"service_session\":" << service.session() << "}" << std::endl;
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
   current->bots=std::min(current->entities,BotCapacity); std::set<uint32_t> tokens;
   for(uint32_t n=0;n<current->entities;++n) {
    uint32_t token=readValue<uint32_t>(),group=readValue<uint32_t>(); float x=readValue<float>(),z=readValue<float>();
    require(token && tokens.insert(token).second && (group==1 || group==2) && std::isfinite(x) && std::isfinite(z) &&
     std::abs(x)<=1000000.f && std::abs(z)<=1000000.f,"row identity/group/position");
    current->objects[n]={token,token,group,1,0,x,z}; if(n<current->bots) current->actors[n]={token,token,group,1,x,z};
   }
   current->sceneRevision=current->sequence; current->service_session=service.session(); current->created=now();
   aicandidates::Stats workerStats{},hostStats{};
   const Take take=service.try_take(*candidate,workerStats,current->epoch);
   const char* decision="no_result"; bool sameOracle=false,currentOracle=false; uint64_t candidates=0; uint32_t resultSequence=0,queries=0;
   double refineUs=0,oracleUs=0,candidateOracleUs=0;
   if(take==Take::Ready) {
    require(pending,"unexpected candidate result");
    const int64_t candidateStart=now(); candidates=candidateOracle(*submitted,*candidate);
    candidateOracleUs=double(now()-candidateStart)*1000000./double(frequency.QuadPart);
    sameOracle=true; resultSequence=candidate->sequence;
    const int64_t at=now();
    if(at<candidate->created || at-candidate->created>frequency.QuadPart*age/1000) { decision="Expired"; ++expired; }
    else {
     const int64_t refineStart=now();
     auto answer=std::make_unique<aicandidates::Refined>(aicandidates::refine(*submitted,*candidate,*current));
     refineUs=double(now()-refineStart)*1000000./double(frequency.QuadPart);
     require(answer->outcome!=aicandidates::Outcome::InvalidCurrent,"invalid refinement current");
     const int64_t oracleStart=now();
     require(aispatial::equal(answer->output,aispatial::brute(*current)),"current observation brute oracle");
     oracleUs=double(now()-oracleStart)*1000000./double(frequency.QuadPart);
     hostStats=answer->stats; currentOracle=true; queries=answer->output.bots; decision="RefinedDiagnostic"; ++refined;
    }
    pending=false;
   } else if(take==Take::Stale) { pending=false; decision="stale_epoch_or_session"; ++stale; }
   else require(take!=Take::Dead,"candidate worker died");
   const Submit status=service.try_submit(*current); require(status==Submit::Submitted || status==Submit::Busy,"candidate submit failed");
   if(status==Submit::Submitted) { require(!pending,"submission pending overwrite"); *submitted=*current; pending=true; ++submits; } else ++busy;
   ++frames; *prior=*current; havePrior=true;
   std::cout << "{\"record\":\"tick\",\"scope\":\"EXTERNAL_AI_CANDIDATE_SHADOW_HOST\",\"engine_apply_allowed\":false,\"epoch\":" << current->epoch
    << ",\"sequence\":" << current->sequence << ",\"observed_entities\":" << current->entities << ",\"source_scope\":" << current->sourceScope
    << ",\"capture_start_ns\":" << current->captureStartNs << ",\"capture_end_ns\":" << current->captureEndNs
    << ",\"submitted\":" << (status==Submit::Submitted?"true":"false") << ",\"decision\":\"" << decision << "\",\"result_sequence\":";
   if(take==Take::Ready) std::cout << resultSequence; else std::cout << "null";
   std::cout << ",\"same_batch_oracle\":" << (sameOracle?"true":"null") << ",\"current_observed_oracle\":" << (currentOracle?"true":"null")
    << ",\"candidate_margin\":8,\"worker_distance_tested\":" << workerStats.worker_distance_tested
    << ",\"worker_candidates\":" << candidates << ",\"host_distance_tested\":" << hostStats.distance_tested
    << ",\"bounds_checked\":" << hostStats.bounds_checked << ",\"repairs\":" << hostStats.repair
    << ",\"fast_bound_queries\":" << hostStats.fast_bound_queries << ",\"direct_candidate_visits\":" << hostStats.direct_candidate_visits
    << ",\"fallback_queries\":" << hostStats.fallback_queries << ",\"refined_queries\":" << queries
    << ",\"worker_build_wall_us\":" << double(workerStats.worker_ns)/1000.
    << ",\"refine_wall_us\":" << refineUs << ",\"current_oracle_wall_us\":" << oracleUs
    << ",\"candidate_oracle_wall_us\":" << candidateOracleUs
    << ",\"result_queries\":" << queries << "}" << std::endl;
  }
  service.shutdown();
  std::cout << "{\"record\":\"stopped\",\"scope\":\"EXTERNAL_AI_CANDIDATE_SHADOW_HOST\",\"engine_apply_allowed\":false,\"frames\":" << frames
   << ",\"submitted\":" << submits << ",\"busy\":" << busy << ",\"refined\":" << refined << ",\"stale\":" << stale << ",\"expired\":" << expired << "}" << std::endl;
  return 0;
 } catch(const std::exception& e) { std::cerr << e.what() << std::endl; return 1; }
}
