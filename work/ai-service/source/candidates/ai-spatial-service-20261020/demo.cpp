#include "spatial_service.h"
#include "spatial_algorithm.h"
#include "shadow_consumer.h"
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <memory>
#include <limits>
#include <set>
#include <cmath>
using namespace aispatial;
static void check(bool ok,const char* m) { if (!ok) throw std::runtime_error(m); }
static std::wstring workerPath() {
 wchar_t p[32768]; check(GetModuleFileNameW(nullptr,p,32768) != 0,"module path");
 std::wstring path(p); return path.substr(0,path.find_last_of(L"\\/")+1)+L"spatial_worker.exe";
}
static void fixture(Snapshot& s,uint32_t seq) {
 s = {}; s.epoch = 1; s.sequence = seq; s.sceneRevision = seq; s.created = now(); s.entities = 256; s.bots = 64;
 for (uint32_t i=0;i<s.entities;++i) s.objects[i] = {1000+i,1,1+i%2,1,i%3==0?1u:0u,float((i*97)%1800)-900,float((i*131)%1800)-900};
 for (uint32_t i=0;i<s.bots;++i) s.actors[i] = {s.objects[i].id,1,s.objects[i].team,1,s.objects[i].x,s.objects[i].z};
}
static Take waitResult(Service& svc,Result& out,uint32_t epoch) {
 const ULONGLONG end = GetTickCount64()+5000;
 for (;;) { Take t = svc.try_take(out,epoch); if(t != Take::Empty) return t; check(GetTickCount64()<end,"driver timeout"); Sleep(1); }
}
static void selftest() {
 auto s=std::make_unique<Snapshot>(); auto r=std::make_unique<Result>(); SpatialCache cache;
 fixture(*s,1); check(equal(cache.compute(*s),brute(*s)),"grid oracle");
 auto first=cache.compute(*s); check(first.rebuilt==0,"geometry reused");
 s->objects[1].team=1; s->objects[2].included=0; s->objects[3].candidate_flag=1; s->objects[4].observation_token=2; s->objects[5].id=999;
 auto dynamic=cache.compute(*s); check(!dynamic.rebuilt && equal(dynamic,brute(*s)),"dynamic fields never cached");
 s->objects[1].x+=1; check(cache.compute(*s).rebuilt==1,"movement rebuild");
 s->epoch=2; check(cache.compute(*s).rebuilt==1,"epoch rebuild");
 s->objects[0].x=std::numeric_limits<float>::quiet_NaN(); check(equal(cache.compute(*s),brute(*s)),"invalid coordinates");
 for (Mode mode : {Mode::Thread,Mode::Process}) {
  Service svc; svc.init(mode,workerPath(),30); fixture(*s,1);
  const auto session=svc.session(); check(svc.try_submit(*s)==Submit::Submitted,"submit");
  check(svc.try_submit(*s)==Submit::Busy,"busy drops new batch");
  check(svc.try_take(*r,1)==Take::Empty,"cross-frame pending");
  check(waitResult(svc,*r,1)==Take::Ready,"completion"); s->service_session=session; check(equal(*r,brute(*s)),"batch oracle");
  s->sequence=2; check(svc.try_submit(*s)==Submit::Submitted,"second batch");
  r->sequence=999; check(waitResult(svc,*r,2)==Take::Stale && r->sequence==999,"old epoch discarded without output");
  check(svc.try_submit(*s)==Submit::Submitted,"pending before restart");
  svc.init(mode,workerPath(),0); check(svc.session()!=session,"restart session changes");
  check(svc.try_take(*r,1)==Take::Empty,"no old result after restart");
  check(svc.try_submit(*s)==Submit::Submitted && waitResult(svc,*r,1)==Take::Ready,"restart works");
  if(mode==Mode::Process) { svc.terminate_child_for_test(); check(svc.try_submit(*s)==Submit::Dead && svc.try_take(*r,1)==Take::Dead,"dead worker nonblocking"); }
  svc.shutdown(); check(svc.try_submit(*s)==Submit::Dead,"shutdown state");
 }
 std::cout << "{\"scope\":\"OFFLINE_NATIVE_SYNTHETIC\",\"tests\":\"passed\",\"thread\":true,\"process\":true,\"native_integration\":false}\n";
}
template<class T> static T read(std::ifstream& f) { T v{}; f.read(reinterpret_cast<char*>(&v),sizeof(v)); check(bool(f),"truncated wire"); return v; }
static void resultJson(const Result& r) {
 std::cout << "{\"session\":" << r.service_session << ",\"epoch\":" << r.epoch << ",\"sequence\":" << r.sequence << ",\"valid\":" << r.valid << ",\"source_scope\":" << r.sourceScope << ",\"capture_start_ns\":" << r.captureStartNs << ",\"capture_end_ns\":" << r.captureEndNs << ",\"same_batch_oracle\":true,\"queries\":[";
 for(uint32_t n=0;n<r.bots;++n) { const auto& a=r.neighbors[n]; if(n) std::cout << ",";
  std::cout << "{\"token\":" << a.observation_token << ",\"friendly\":" << a.friendly << ",\"enemy\":" << a.enemy << ",\"nearest_friendly\":" << a.friendTarget.observation_token << ",\"nearest_enemy\":" << a.enemyTarget.observation_token << "}";
 }
 std::cout << "]}";
}
static void stream(const wchar_t* path,Mode mode) {
 std::ifstream f(path,std::ios::binary); check(bool(f),"open wire"); char magic[8]; f.read(magic,8); check(bool(f) && std::string(magic,8)=="B2STRM01","wire magic");
 check(read<uint32_t>(f)==1,"wire version"); const uint32_t count=read<uint32_t>(f); check(count>0 && count<=10000,"batch limit");
 Service svc; svc.init(mode,workerPath(),10); auto s=std::make_unique<Snapshot>(); auto r=std::make_unique<Result>();
 auto pending=std::make_unique<Snapshot>();

 uint32_t submitted=0,busy=0,completed=0,stale=0,lastEpoch=0,lastSequence=0;
 std::cout << "{\"scope\":\"OFFLINE_PERSISTENT_STREAM\",\"native_integration\":false,\"mode\":\"" << (mode==Mode::Thread?"thread":"process") << "\",\"service_session\":" << svc.session() << ",\"batches\":[";
 for(uint32_t i=0;i<count;++i) {
  *s={}; s->epoch=read<uint32_t>(f); s->sequence=read<uint32_t>(f); s->entities=read<uint32_t>(f);
  uint32_t scope=read<uint32_t>(f); uint64_t start=read<uint64_t>(f),end=read<uint64_t>(f);
  check(s->entities<=256 && s->epoch && s->sequence && (scope==1 || scope==2) && end>=start,"batch header");
  check(s->epoch>=lastEpoch && (s->epoch!=lastEpoch || s->sequence>lastSequence),"nonmonotonic batch identity");
  std::set<uint32_t> tokens;
  s->captureStartNs=start; s->captureEndNs=end; s->sourceScope=scope;
  s->bots=std::min(s->entities,BotCapacity); s->sceneRevision=s->sequence; s->created=now();
  for(uint32_t n=0;n<s->entities;++n) {
   uint32_t token=read<uint32_t>(f),team=read<uint32_t>(f); float x=read<float>(f),z=read<float>(f);
   check(token && tokens.insert(token).second && (team==1 || team==2),"wire identity/team/duplicate");
   check(std::isfinite(x) && std::isfinite(z) && std::abs(x)<=1000000.f && std::abs(z)<=1000000.f,"wire coordinate");
   s->objects[n]={token,token,team,1,0,x,z}; if(n<s->bots) s->actors[n]={token,token,team,1,x,z};
  }
  Take t=svc.try_take(*r,s->epoch);
  if(t==Take::Ready) { check(equal(*r,brute(*pending)),"stream same-batch oracle"); ++completed; } else if(t==Take::Stale) ++stale; else check(t!=Take::Dead,"worker died");
  Submit status=svc.try_submit(*s); check(status==Submit::Submitted || status==Submit::Busy,"stream submit");
  if(status==Submit::Submitted) { ++submitted; *pending=*s; pending->service_session=svc.session(); } else ++busy;
  if(i) std::cout << ",";
  std::cout << "{\"epoch\":" << s->epoch << ",\"sequence\":" << s->sequence << ",\"source_scope\":" << scope << ",\"capture_start_ns\":" << start << ",\"capture_end_ns\":" << end << ",\"entities\":" << s->entities << ",\"submitted\":" << (status==Submit::Submitted?"true":"false") << ",\"completed_result\":";
  if(t==Take::Ready) resultJson(*r); else std::cout << "null";
  std::cout << "}";
  lastEpoch=s->epoch; lastSequence=s->sequence; Sleep(1); // Driver simulates frames; service callbacks never wait.
 }
 char extra; check(!f.read(&extra,1),"trailing wire bytes");
 bool finalReady=false;
 if(submitted>completed+stale) { Take t=waitResult(svc,*r,lastEpoch); if(t==Take::Ready) { check(equal(*r,brute(*pending)),"drained same-batch oracle"); ++completed; finalReady=true; } else if(t==Take::Stale) ++stale; else check(false,"final worker failed"); }
 std::cout << "],\"submitted\":" << submitted << ",\"busy_dropped\":" << busy << ",\"completed\":" << completed << ",\"stale_discarded\":" << stale << ",\"drained_result\":"; if(finalReady) resultJson(*r); else std::cout << "null"; std::cout << "}\n";
 check(submitted==completed+stale && submitted+busy==count,"stream accounting");
}
int wmain(int argc,wchar_t** argv) {
 try {
  if(argc==2 && std::wstring(argv[1])==L"--self-test") selftest();
  else if(argc==2 && std::wstring(argv[1])==L"--consumer-test") run_consumer_tests();
  else if(argc==4 && std::wstring(argv[1])==L"--stream") { std::wstring mode(argv[3]); check(mode==L"thread" || mode==L"process","mode"); stream(argv[2],mode==L"thread"?Mode::Thread:Mode::Process); }
  else throw std::runtime_error("usage: demo --self-test | --consumer-test | --stream wirepath thread|process");
  return 0;
 } catch(const std::exception& e) { std::cerr << e.what() << "\n"; return 1; }
}
