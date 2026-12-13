#include "shadow_consumer.h"
#include <cmath>
namespace aispatial {
static bool coordinate(float x,float z) {
 return std::isfinite(x) && std::isfinite(z) && std::abs(x)<=1000000.f && std::abs(z)<=1000000.f;
}
static bool snapshot_valid(const Snapshot& s) {
 if(!s.epoch || !s.sequence || s.entities>EntityCapacity || s.bots>BotCapacity || s.created<=0 ||
    s.captureEndNs<s.captureStartNs || (s.sourceScope!=1 && s.sourceScope!=2)) return false;
 for(uint32_t i=0;i<s.entities;++i) {
  const auto& a=s.objects[i];
  if(!a.id || !a.observation_token || (a.team!=1 && a.team!=2) || a.included>1 || a.candidate_flag>1 || !coordinate(a.x,a.z)) return false;
 }
 for(uint32_t i=0;i<s.bots;++i) {
  const auto& a=s.actors[i];
  if(!a.id || !a.observation_token || (a.team!=1 && a.team!=2) || a.included>1 || !coordinate(a.x,a.z)) return false;
 }
 return true;
}
const char* decision_name(Decision d) {
 switch(d) {
#define NAME(x) case Decision::x: return #x
 NAME(DiagnosticAccepted); NAME(NoPending); NAME(AlreadyConsumed); NAME(Session); NAME(Epoch); NAME(Sequence);
 NAME(InvalidSnapshot); NAME(InvalidResult); NAME(Metadata); NAME(Future); NAME(Expired); NAME(Membership);
 NAME(Team); NAME(Position); NAME(Attributes); NAME(SceneRevision); NAME(QueryIdentity); NAME(TargetIdentity); NAME(Counts);
#undef NAME
 }
 return "Unknown";
}
Remember ShadowConsumer::remember_submitted(const Snapshot& s,uint64_t session) {
 if(occupied) return Remember::Busy;
 if(!session || !snapshot_valid(s)) return Remember::Invalid;
 if(hasConsumed && session==consumedSession && s.epoch==consumedEpoch && s.sequence<=consumedSequence) return Remember::ReusedBatch;
 pending=s; pending.service_session=session; occupied=true; return Remember::Recorded;
}
static bool target_valid(const Nearest& t,const Snapshot& s,const Bot& query,bool friendly) {
 if(!t.id) return !t.observation_token && !t.index && t.distanceSquared==0.;
 if(t.index>=s.entities || !t.observation_token || !std::isfinite(t.distanceSquared) || t.distanceSquared<0. || t.distanceSquared>RadiusSquared) return false;
 const auto& e=s.objects[t.index];
 return e.id==t.id && e.observation_token==t.observation_token && e.included==1 &&
   !(e.id==query.id && e.observation_token==query.observation_token) && ((e.team==query.team)==friendly);
}
Decision ShadowConsumer::inspect(const Result& r,const Snapshot& current,uint64_t session,int64_t at,int64_t maxAge) {
 if(!occupied) {
  if(hasConsumed && r.service_session==consumedSession && r.epoch==consumedEpoch && r.sequence==consumedSequence) return Decision::AlreadyConsumed;
  return Decision::NoPending;
 }
 // Foreign results never evict a valid pending submission.
 if(!session || r.service_session!=pending.service_session || session!=pending.service_session) return Decision::Session;
 if(r.epoch!=pending.epoch) return Decision::Epoch;
 if(r.sequence!=pending.sequence) return Decision::Sequence;
 occupied=false; hasConsumed=true; consumedSession=r.service_session; consumedEpoch=r.epoch; consumedSequence=r.sequence;
 // This batch is now terminal, whether accepted or rejected below.
 if(!snapshot_valid(current)) return Decision::InvalidSnapshot;
 if(current.epoch!=pending.epoch) return Decision::Epoch;
 if(current.sequence<pending.sequence) return Decision::Sequence;
 if(r.valid!=1 || r.bots!=pending.bots || r.bots>BotCapacity) return Decision::InvalidResult;
 if(r.sceneRevision!=pending.sceneRevision || r.created!=pending.created || r.sourceScope!=pending.sourceScope ||
    r.captureStartNs!=pending.captureStartNs || r.captureEndNs!=pending.captureEndNs) return Decision::Metadata;
 if(maxAge<0 || at<0 || at<r.created) return Decision::Future;
 if(at-r.created>maxAge) return Decision::Expired;
 if(current.entities!=pending.entities || current.bots!=pending.bots) return Decision::Membership;
 for(uint32_t i=0;i<pending.entities;++i) {
  const auto& a=pending.objects[i]; const auto& b=current.objects[i];
  if(a.id!=b.id || a.observation_token!=b.observation_token || a.included!=b.included) return Decision::Membership;
  if(a.team!=b.team) return Decision::Team;
  if(a.x!=b.x || a.z!=b.z) return Decision::Position;
  if(a.candidate_flag!=b.candidate_flag) return Decision::Attributes;
 }
 for(uint32_t i=0;i<pending.bots;++i) {
  const auto& a=pending.actors[i]; const auto& b=current.actors[i];
  if(a.id!=b.id || a.observation_token!=b.observation_token || a.included!=b.included) return Decision::Membership;
  if(a.team!=b.team) return Decision::Team;
  if(a.x!=b.x || a.z!=b.z) return Decision::Position;
 }
 if(current.sceneRevision!=pending.sceneRevision) return Decision::SceneRevision;
 uint32_t friendly[3]{},labeled[3]{};
 for(uint32_t i=0;i<pending.entities;++i) { const auto& e=pending.objects[i]; if(e.included) { ++friendly[e.team]; if(e.candidate_flag) ++labeled[e.team]; } }
 for(uint32_t i=0;i<pending.bots;++i) {
  const auto& q=pending.actors[i]; const auto& n=r.neighbors[i];
  if(n.actor!=q.id || n.observation_token!=q.observation_token || n.team!=q.team || n.valid!=q.included) return Decision::QueryIdentity;
  if(!target_valid(n.friendTarget,pending,q,true) || !target_valid(n.enemyTarget,pending,q,false)) return Decision::TargetIdentity;
  if(n.friendly>friendly[q.team] || n.enemy>friendly[3-q.team] || n.candidates>n.friendly || n.candidates>labeled[q.team] ||
     (n.friendly==0)!=(n.friendTarget.id==0) || (n.enemy==0)!=(n.enemyTarget.id==0)) return Decision::Counts;
  if(!n.valid && (n.friendly || n.enemy || n.candidates || n.friendTarget.id || n.enemyTarget.id)) return Decision::Counts;
 }
 return Decision::DiagnosticAccepted;
}
}
