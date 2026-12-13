#include "spatial_candidates.h"
#include <cmath>
#include <limits>
#include <chrono>
#include <cstring>
#include <algorithm>
#include <intrin.h>
namespace aicandidates {
using namespace aispatial;
static uint64_t clockNs() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
static bool position(float x,float z) { return std::isfinite(x)&&std::isfinite(z)&&std::abs(x)<=1000000.f&&std::abs(z)<=1000000.f; }
static bool entityUsable(const Entity& e) { return e.id&&e.observation_token&&e.included==1&&(e.team==1||e.team==2)&&position(e.x,e.z); }
static bool queryUsable(const Bot& e) { return e.id&&e.observation_token&&e.included==1&&(e.team==1||e.team==2)&&position(e.x,e.z); }
static bool same(Identity a,Identity b) { return a.id==b.id&&a.observation_token==b.observation_token; }
static Identity identity(const Entity& e) { return {e.id,e.observation_token}; }
static Identity identity(const Bot& e) { return {e.id,e.observation_token}; }
constexpr uint32_t Slots=4096;
struct Index {
 Identity keys[Slots]; uint32_t values[Slots]; uint32_t capacity;
 explicit Index(uint32_t count):capacity(4) {
  while(capacity<count*2) capacity*=2;
  std::fill_n(keys,capacity,Identity{});
 }
 uint32_t hash(Identity k) const { return ((k.id*0x9e3779b9u)^(k.observation_token*0x85ebca6bu))&(capacity-1); }
 bool insert(Identity key,uint32_t value,Stats* stats) {
  if(!key.id||!key.observation_token) return false;
  uint32_t h=hash(key);
  for(uint32_t n=0;n<capacity;++n,h=(h+1)&(capacity-1)) {
   if(stats) ++stats->identity_probes;
   if(!keys[h].id) { keys[h]=key; values[h]=value; return true; }
   if(same(keys[h],key)) return false;
  }
  return false;
 }
 int find(Identity key,Stats& stats) const {
  uint32_t h=hash(key);
  for(uint32_t n=0;n<capacity;++n,h=(h+1)&(capacity-1)) {
   ++stats.identity_probes;
   if(!keys[h].id) return -1;
   if(same(keys[h],key)) return static_cast<int>(values[h]);
  }
  return -1;
 }
};
static bool validate(const Snapshot& s,Stats* stats=nullptr) {
 if(s.entities>EntityCapacity||s.bots>BotCapacity) return false;
 Index entities(s.entities),queries(s.bots);
 for(uint32_t n=0;n<s.entities;++n) { const auto& e=s.objects[n];
  if(!position(e.x,e.z)||!entities.insert(identity(e),n,stats)) return false;
 }
 for(uint32_t n=0;n<s.bots;++n) { const auto& e=s.actors[n];
  if(!position(e.x,e.z)||!queries.insert(identity(e),n,stats)) return false;
 }
 return true;
}
static Result header(const Snapshot& s) {
 Result r{}; r.service_session=s.service_session; r.captureStartNs=s.captureStartNs; r.captureEndNs=s.captureEndNs;
 r.sourceScope=s.sourceScope; r.epoch=s.epoch; r.sequence=s.sequence; r.sceneRevision=s.sceneRevision; r.created=s.created;
 r.bots=s.bots; r.valid=1; return r;
}
static Neighbors queryHeader(const Bot& q) {
 Neighbors n{}; n.actor=q.id; n.observation_token=q.observation_token; n.team=q.team; n.valid=queryUsable(q)?1u:0u; return n;
}
static void consider(Neighbors& n,const Bot& q,const Entity& e,uint32_t index,double d2) {
 if(d2>RadiusSquared) return;
 auto& t=e.team==q.team?n.friendTarget:n.enemyTarget;
 if(e.team==q.team) { ++n.friendly; if(e.candidate_flag==1) ++n.candidates; } else ++n.enemy;
 if(!t.id||d2<t.distanceSquared||(d2==t.distanceSquared&&(e.id<t.id||(e.id==t.id&&index<t.index)))) t={e.id,e.observation_token,index,d2};
}
static bool self(const Bot& q,const Entity& e) { return q.id==e.id&&q.observation_token==e.observation_token; }
Result brute(const Snapshot& s) {
 Result r{}; if(!validate(s)) return r; r=header(s);
 for(uint32_t b=0;b<s.bots;++b) {
  const auto& q=s.actors[b]; auto& n=r.neighbors[b]; n=queryHeader(q); if(!n.valid) continue;
  for(uint32_t i=0;i<s.entities;++i) { const auto& e=s.objects[i]; if(!entityUsable(e)||self(q,e)) continue;
   const double dx=double(e.x)-q.x,dz=double(e.z)-q.z; consider(n,q,e,i,dx*dx+dz*dz);
  }
 }
 return r;
}
CandidateSet build(const Snapshot& s,double margin,Stats* stats) {
 CandidateSet c{}; if(stats) *stats={}; const uint64_t started=clockNs();
 if(!std::isfinite(margin)||margin<0.||margin>1000000.||!validate(s,stats)) return c;
 c.service_session=s.service_session; c.captureStartNs=s.captureStartNs; c.captureEndNs=s.captureEndNs;
 c.sourceScope=s.sourceScope; c.epoch=s.epoch; c.sequence=s.sequence; c.sceneRevision=s.sceneRevision;
 c.created=s.created; c.entities=s.entities; c.queries=s.bots; c.margin=margin; c.valid=1;
 for(uint32_t i=0;i<s.entities;++i) c.entitiesIdentity[i]=identity(s.objects[i]);
 // Outward rounding is conservative: extra candidates are harmless.
 const double infinity=std::numeric_limits<double>::infinity();
 const double outer=std::nextafter(Radius+margin,infinity),outer2=std::nextafter(outer*outer,infinity);
 for(uint32_t b=0;b<s.bots;++b) {
  c.queriesIdentity[b]=identity(s.actors[b]);
  for(uint32_t i=0;i<s.entities;++i) { const auto& e=s.objects[i]; const auto& q=s.actors[b];
   const double dx=double(e.x)-q.x,dz=double(e.z)-q.z; if(stats) ++stats->worker_distance_tested;
   if(dx*dx+dz*dz<=outer2) c.bits[b][i/64]|=uint64_t(1)<<(i%64);
  }
 }
 if(stats) stats->worker_ns=clockNs()-started;
 return c;
}
static bool binding(const Snapshot& s,const CandidateSet& c) {
 if(c.valid!=1||!std::isfinite(c.margin)||c.margin<0.||c.margin>1000000.||c.entities!=s.entities||c.queries!=s.bots||
    c.service_session!=s.service_session||c.epoch!=s.epoch||c.sequence!=s.sequence||c.sceneRevision!=s.sceneRevision||c.created!=s.created||
    c.captureStartNs!=s.captureStartNs||c.captureEndNs!=s.captureEndNs||c.sourceScope!=s.sourceScope) return false;
 for(uint32_t i=0;i<s.entities;++i) if(!same(c.entitiesIdentity[i],identity(s.objects[i]))) return false;
 for(uint32_t i=0;i<s.bots;++i) if(!same(c.queriesIdentity[i],identity(s.actors[i]))) return false;
 return true;
}
static double displacement(float ax,float az,float bx,float bz) {
 const double dx=double(ax)-bx,dz=double(az)-bz;
 if(dx==0.&&dz==0.) return 0.;
 return std::nextafter(std::hypot(dx,dz),std::numeric_limits<double>::infinity());
}
Refined refine(const Snapshot& old,const CandidateSet& c,const Snapshot& current) {
 Refined r{}; uint64_t stage=clockNs(); if(!validate(current,&r.stats)) return r;
 r.output=header(current);
 bool reuse=validate(old,&r.stats)&&binding(old,c)&&old.service_session==current.service_session&&old.epoch==current.epoch;
 r.stats.validation_ns=clockNs()-stage;
 if(!reuse) {
  stage=clockNs(); r.output=brute(current); r.outcome=Outcome::BruteFallback;
  for(uint32_t b=0;b<current.bots;++b) if(queryUsable(current.actors[b])) {
   ++r.stats.fallback_queries;
   for(uint32_t i=0;i<current.entities;++i) if(entityUsable(current.objects[i])&&!self(current.actors[b],current.objects[i])) ++r.stats.distance_tested;
  }
  r.stats.query_ns=clockNs()-stage; return r;
 }
 r.outcome=Outcome::Refined; stage=clockNs();
 Index entityIndex(old.entities),queryIndex(old.bots);
 for(uint32_t i=0;i<old.entities;++i) entityIndex.insert(identity(old.objects[i]),i,&r.stats);
 for(uint32_t i=0;i<old.bots;++i) queryIndex.insert(identity(old.actors[i]),i,&r.stats);
 int mapped[EntityCapacity],oldToCurrent[EntityCapacity]; double de[EntityCapacity];
 uint32_t newIndices[EntityCapacity],newCount=0,sharedUsable=0;
 std::fill_n(oldToCurrent,old.entities,-1);
 for(uint32_t i=0;i<current.entities;++i) {
  mapped[i]=entityIndex.find(identity(current.objects[i]),r.stats);
  if(mapped[i]>=0) { oldToCurrent[mapped[i]]=static_cast<int>(i); if(entityUsable(current.objects[i])) ++sharedUsable; }
  else if(entityUsable(current.objects[i])) newIndices[newCount++]=i;
 }
 r.stats.mapping_ns=clockNs()-stage; stage=clockNs();
 double maxDe=0.;
 for(uint32_t i=0;i<current.entities;++i) {
  if(mapped[i]>=0) { const auto& a=old.objects[mapped[i]]; const auto& b=current.objects[i];
   de[i]=displacement(a.x,a.z,b.x,b.z); maxDe=std::max(maxDe,de[i]); ++r.stats.displacement_tested;
  }
 }
 r.stats.displacement_ns=clockNs()-stage; stage=clockNs();
 for(uint32_t b=0;b<current.bots;++b) {
  const auto& q=current.actors[b]; auto& n=r.output.neighbors[b]; n=queryHeader(q); if(!n.valid) continue;
  const int qb=queryIndex.find(identity(q),r.stats); double dq=0.;
  if(qb>=0) { const auto& a=old.actors[qb]; dq=displacement(a.x,a.z,q.x,q.z); ++r.stats.displacement_tested; }
  const bool fallback=qb<0||dq>c.margin;
  if(fallback) ++r.stats.fallback_queries;
  const double allBound=std::nextafter(dq+maxDe,std::numeric_limits<double>::infinity());
  if(!fallback && allBound<=c.margin) {
   ++r.stats.fast_bound_queries;
   uint32_t candidateUsable=0;
   for(uint32_t w=0;w<(old.entities+63)/64;++w) {
    for(uint32_t half=0;half<2;++half) {
     uint32_t mask=static_cast<uint32_t>(c.bits[qb][w]>>(half*32));
     while(mask) {
      unsigned long bit; _BitScanForward(&bit,mask); mask&=mask-1;
      const uint32_t oi=w*64+half*32+bit; ++r.stats.direct_candidate_visits;
      if(oi>=old.entities || oldToCurrent[oi]<0) continue;
      const uint32_t i=static_cast<uint32_t>(oldToCurrent[oi]); const auto& e=current.objects[i];
      if(!entityUsable(e)||self(q,e)) continue;
      ++candidateUsable; ++r.stats.candidate; ++r.stats.distance_tested;
      const double dx=double(e.x)-q.x,dz=double(e.z)-q.z; consider(n,q,e,i,dx*dx+dz*dz);
     }
    }
   }
   const int selfOld=entityIndex.find(identity(q),r.stats);
   const bool sharedSelf=selfOld>=0 && oldToCurrent[selfOld]>=0 && entityUsable(current.objects[oldToCurrent[selfOld]]);
   r.stats.skipped+=sharedUsable-candidateUsable-(sharedSelf?1u:0u);
   for(uint32_t j=0;j<newCount;++j) {
    const uint32_t i=newIndices[j]; const auto& e=current.objects[i]; if(self(q,e)) continue;
    ++r.stats.new_token; ++r.stats.repair; ++r.stats.distance_tested;
    const double dx=double(e.x)-q.x,dz=double(e.z)-q.z; consider(n,q,e,i,dx*dx+dz*dz);
   }
   continue;
  }
  for(uint32_t i=0;i<current.entities;++i) {
   const auto& e=current.objects[i]; if(!entityUsable(e)||self(q,e)) continue;
   bool exact=fallback;
   if(!fallback) {
    const int oi=mapped[i];
    if(oi<0) { exact=true; ++r.stats.new_token; ++r.stats.repair; }
    else {
     ++r.stats.bounds_checked;
     const bool bit=(c.bits[qb][uint32_t(oi)/64]>>(uint32_t(oi)%64)&1)!=0;
     if(bit) { exact=true; ++r.stats.candidate; }
     else {
      const double sum=std::nextafter(dq+de[i],std::numeric_limits<double>::infinity());
      if(sum>c.margin) { exact=true; ++r.stats.repair; } else ++r.stats.skipped;
     }
    }
   }
   if(exact) { ++r.stats.distance_tested; const double dx=double(e.x)-q.x,dz=double(e.z)-q.z; consider(n,q,e,i,dx*dx+dz*dz); }
  }
 }
 r.stats.query_ns=clockNs()-stage;
 return r;
}
static bool nearestEqual(const Nearest& a,const Nearest& b) { return a.id==b.id&&a.observation_token==b.observation_token&&a.index==b.index&&a.distanceSquared==b.distanceSquared; }
bool equal(const Result& a,const Result& b) {
 if(a.service_session!=b.service_session||a.epoch!=b.epoch||a.sequence!=b.sequence||a.sceneRevision!=b.sceneRevision||a.created!=b.created||a.captureStartNs!=b.captureStartNs||a.captureEndNs!=b.captureEndNs||a.sourceScope!=b.sourceScope||a.valid!=b.valid||a.bots!=b.bots) return false;
 for(uint32_t i=0;i<a.bots;++i) { const auto& x=a.neighbors[i]; const auto& y=b.neighbors[i];
  if(x.actor!=y.actor||x.observation_token!=y.observation_token||x.team!=y.team||x.valid!=y.valid||x.friendly!=y.friendly||x.enemy!=y.enemy||x.candidates!=y.candidates||!nearestEqual(x.friendTarget,y.friendTarget)||!nearestEqual(x.enemyTarget,y.enemyTarget)) return false;
 }
 return true;
}
}
