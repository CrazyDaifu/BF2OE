#include "spatial_candidates.h"
#include "../ai-spatial-service-20261020/spatial_algorithm.h"
#include <memory>
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <limits>
#include <type_traits>
using namespace aicandidates;
using namespace aispatial;
static void check(bool b,const char* m) { if(!b) throw std::runtime_error(m); }
static uint32_t random(uint32_t& r) { r^=r<<13; r^=r>>17; r^=r<<5; return r; }
int aicandidates::run_tests() {
 static_assert(std::is_trivially_copyable<CandidateSet>::value,"shared-memory DTO");
 auto old=std::make_unique<Snapshot>(); auto current=std::make_unique<Snapshot>(); auto c=std::make_unique<CandidateSet>();
 int tests=0; uint64_t skipped=0,repairs=0,fallbacks=0,fast=0,visits=0;
 auto reset=[&] {
  *old={}; old->service_session=4; old->epoch=2; old->sequence=1; old->sceneRevision=1; old->created=1000;
  old->captureStartNs=100; old->captureEndNs=200; old->sourceScope=2; old->entities=4; old->bots=1;
  old->objects[0]={1,11,1,1,0,0,0}; old->objects[1]={2,22,1,1,1,80,0}; old->objects[2]={3,33,2,1,0,88,0}; old->objects[3]={4,44,2,1,0,1000,0};
  old->actors[0]={1,11,1,1,0,0}; *current=*old; current->sequence=2; current->sceneRevision=2; current->created=1100;
  *c=build(*old,8.);
 };
 auto compare=[&](const char* name) {
  auto got=refine(*old,*c,*current); auto wanted=aispatial::brute(*current);
  check(aispatial::equal(got.output,wanted),name); check(aicandidates::equal(got.output,aicandidates::brute(*current)),"independent oracle agreement");
  fast+=got.stats.fast_bound_queries; visits+=got.stats.direct_candidate_visits; skipped+=got.stats.skipped; repairs+=got.stats.repair; fallbacks+=got.stats.fallback_queries; ++tests; return got;
 };
 reset(); auto same=compare("static"); check(same.stats.skipped>0,"far entity skipped"); check(same.stats.fast_bound_queries==1 && same.stats.bounds_checked==0 && same.stats.direct_candidate_visits>0,"static fast bound uses bit visits");
 reset(); current->objects[1].x=std::nextafter(80.f,0.f); compare("just inside R");
 reset(); current->objects[1].x=std::nextafter(80.f,100.f); compare("just outside R");
 reset(); current->objects[2].x=80; compare("outer margin boundary inward");
 reset(); old->objects[2].x=std::nextafter(88.f,100.f); *c=build(*old,8); current->objects[2].x=80; check(compare("just outside outer boundary repairs").stats.repair>0,"outside repair counted");
 reset(); old->objects[2].x=90; *c=build(*old,8); current->actors[0].x=4; current->objects[2].x=84; check(compare("combined displacement crosses margin").stats.repair>0,"combined repair");
 reset(); current->actors[0].x=4; current->objects[2].x=84; compare("sum displacement exactly margin");
 reset(); current->actors[0].x=10; check(compare("fast query fallback").stats.fallback_queries==1,"fast query full fallback");
 reset(); current->actors[0].observation_token=99; check(compare("new query token fallback").stats.fallback_queries==1,"new query fallback counted");
 reset(); current->bots=2; current->actors[1]={77,777,2,1,1000,0}; check(compare("new query appended").stats.fallback_queries==1,"new query appended fallback");
 reset(); current->objects[3]={5,55,2,1,0,1,0}; check(compare("new entity token repairs").stats.new_token==1,"new entity repair counted");
 reset(); current->objects[3].observation_token=45; current->objects[3].x=2; compare("entity observation restarted");
 reset(); current->entities=3; compare("entity disappeared");
 reset(); std::swap(current->objects[0],current->objects[3]); compare("entity reorder");
 reset(); current->objects[1].team=2; current->objects[1].candidate_flag=0; compare("team label dynamic");
 reset(); old->objects[1].included=0; *c=build(*old,8); current->objects[1].included=1; compare("inclusion changed keeps geometry superset");
 reset(); current->actors[0].included=0; compare("query excluded");
 reset(); current->objects[0].x=1; compare("self token excluded despite position");
 reset(); old->objects[1].x=10; old->objects[2]={2,23,1,1,0,-10,0}; *current=*old; *c=build(*old,8); compare("same id tie current index"); std::swap(current->objects[1],current->objects[2]); compare("tie after reorder");
 reset(); old->bots=2; old->actors[1]={3,33,2,1,88,0}; *current=*old; std::swap(current->actors[0],current->actors[1]); *c=build(*old,8); compare("query reorder");
 reset(); for(uint32_t i=0;i<old->entities;++i) old->objects[i].x+=900000.f; old->actors[0].x+=900000.f; *current=*old; current->objects[2].x-=8; *c=build(*old,8); compare("large-coordinate boundary");
 reset(); old->entities=0; *current=*old; *c=build(*old,8); compare("empty observed entity collection");
 reset(); old->bots=0; *current=*old; *c=build(*old,8); compare("empty observed query collection");
 reset(); current->service_session=5; check(compare("session changed full fallback").outcome==Outcome::BruteFallback,"session fallback state");
 reset(); current->epoch=3; check(compare("epoch changed full fallback").outcome==Outcome::BruteFallback,"epoch fallback state");
 reset(); c->sequence=99; check(compare("candidate batch mismatch").outcome==Outcome::BruteFallback,"batch fallback state");
 reset(); *c=build(*old,-1); check(compare("invalid margin fallback").outcome==Outcome::BruteFallback,"margin fallback state");
 reset(); *c=build(*old,0); compare("zero margin conservative");
 reset(); current->objects[1]=current->objects[2]; check(refine(*old,*c,*current).outcome==Outcome::InvalidCurrent,"duplicate current rejected"); ++tests;
 uint32_t rng=0x31415926;
 for(uint32_t trial=0;trial<300;++trial) {
  reset(); old->entities=128; old->bots=32;
  for(uint32_t i=0;i<old->entities;++i) old->objects[i]={i+1,100+i,1+i%2,1,i%3?0u:1u,float(random(rng)%4000)-2000,float(random(rng)%4000)-2000};
  for(uint32_t i=0;i<old->bots;++i) { const auto& e=old->objects[i]; old->actors[i]={e.id,e.observation_token,e.team,1,e.x,e.z}; }
  *current=*old; current->sequence=2;
  for(uint32_t i=0;i<current->entities;++i) {
   auto& e=current->objects[i]; const float scale=i%19==0?50.f:.25f;
   e.x+=(float(random(rng)%100)-50)*scale; e.z+=(float(random(rng)%100)-50)*scale;
   if(i%23==0) e.observation_token+=10000; if(i%29==0) e.included=0; if(i%17==0) e.team=3-e.team;
  }
  for(uint32_t i=0;i<current->bots;++i) { current->actors[i].x+=float(random(rng)%10)-5; if(i%11==0) current->actors[i].observation_token+=10000; }
  *c=build(*old,8); compare("random dynamic observations");
 }
 check(skipped>0&&repairs>0&&fallbacks>0&&fast>0&&visits>0,"all repair and direct-bit paths exercised");
 std::cout << "{\"scope\":\"OFFLINE_CANDIDATE_GEOMETRY\",\"passed\":" << tests << ",\"candidate_set_bytes\":" << sizeof(CandidateSet) << ",\"skipped\":" << skipped << ",\"repairs\":" << repairs << ",\"fallback_queries\":" << fallbacks << ",\"fast_bound_queries\":" << fast << ",\"direct_candidate_visits\":" << visits << ",\"native_cpu_migrated\":false}\n";
 return tests;
}
int main() { try { run_tests(); return 0; } catch(const std::exception& e) { std::cerr << e.what() << "\n"; return 1; } }
