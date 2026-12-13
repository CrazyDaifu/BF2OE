#pragma once
#include "FinitePoseResidual.h"

// Product prototype, not a new native ABI. Real owner references are held by
// the engine bridge using ActionOwnerSession; this header stores facts only.
namespace PostBlendMotion {
enum TimeDomain {UnknownTime=0,ObserverTime=1,ReceivedContextDelta=2,VerifiedNativeTime=3};
enum VelocityQuality {NoVelocity=0,IntervalEstimate=1,ExactInstantaneous=2};
enum CommitQuality {NotCommitted=0,LocalHierarchyCommitted=1,VerifiedRenderConsumed=2};
enum Reason {Okay=0,OwnerInvalid=1,OwnerChanged=2,GenerationChanged=3,Reentrant=4,
 NativeFailed=5,NoFreshUpdate=6,NonpositiveTime=7,InvalidPose=8,UnknownEdgeMotion=9,
 EdgeTimeMismatch=10,UncommittedOutgoing=11,RestoreFailed=12,HierarchyFailed=13,
 PassMismatch=14,FrameStillOpen=15,UnknownNativeMotion=16,ChartChanged=17};
struct Identity {u32 actor,weapon,actorId,weaponId,actorProxy,weaponProxy,component,context,skeleton,pose,definition,thread,ownerEpoch;};
struct Sample {Identity owner;PoseMatrix pose;double time;u32 domain,generation,updateSerial,chart,ownerLive;};
struct MotionFact {Sample sample;FinitePose::Vec3 linear,angular;u32 quality,commit,commitSerial;};
struct History {Sample native;MotionFact local,render;u32 nativeValid,localValid,renderValid;};
struct Frame {Sample native;MotionFact nativeMotion,candidate;u32 open,valid,pass,wroteRoot,candidateObserved;};
struct Edge {MotionFact outgoing;u32 open,valid,serial,depth,oldGeneration;};
struct Active {FinitePose::State kernel;Identity owner;double began;u32 generation,domain,chart,valid;};
struct Counters {u32 prepared,localCommitted,renderCommitted,estimated,exactBegun,exactApplied,blocked,canceled,restored;};
struct State {Identity owner;History history;Frame frame;Edge edge;Active active;Counters counters;u32 bound,generation,nextEdge,forwardDepth,serial,lastReason;};
struct EdgeToken {u32 entered,serial,depth;};
static bool Same(const Identity& a,const Identity& b){
 return a.actor==b.actor&&a.weapon==b.weapon&&a.actorId==b.actorId&&a.weaponId==b.weaponId&&a.actorProxy==b.actorProxy&&a.weaponProxy==b.weaponProxy&&
  a.component==b.component&&a.context==b.context&&a.skeleton==b.skeleton&&a.pose==b.pose&&a.definition==b.definition&&a.thread==b.thread&&a.ownerEpoch==b.ownerEpoch;
}
static bool TimeFinite(double t){union Bits{double d;unsigned long long u;}b;b.d=t;return (b.u&0x7ff0000000000000ull)!=0x7ff0000000000000ull;}
static bool Valid(const Sample& s){return s.ownerLive&&s.owner.actor&&s.owner.weapon&&s.owner.actorProxy&&s.owner.weaponProxy&&s.owner.component&&s.owner.context&&s.owner.skeleton&&s.owner.pose&&s.owner.definition&&s.owner.thread&&s.owner.ownerEpoch&&s.generation&&s.chart&&TimeFinite(s.time)&&PoseRigid(s.pose);}
// Preserve an open frame's restoration obligation even when its owner/edge is
// invalid. Its caller still owns and must restore the exact original root slot.
static void Invalidate(State& s,Reason reason){
 s.history.nativeValid=s.history.localValid=s.history.renderValid=0;s.active.valid=0;s.edge.valid=0;s.frame.valid=0;
 s.lastReason=reason;++s.counters.canceled;
}
static bool Bind(State& s,const Sample& sample){
 if(!Valid(sample)){Invalidate(s,sample.ownerLive?InvalidPose:OwnerInvalid);return false;}
 if(!s.bound||!Same(s.owner,sample.owner)){
  Invalidate(s,OwnerChanged);s.owner=sample.owner;s.bound=1;s.generation=sample.generation;
 }
 return true;
}
static bool Estimate(const Sample& previous,const Sample& current,MotionFact& out){
 if(!Valid(previous)||!Valid(current)||!Same(previous.owner,current.owner)||previous.generation!=current.generation||
    previous.domain!=current.domain||previous.domain==UnknownTime||previous.chart!=current.chart||current.updateSerial<=previous.updateSerial||!(current.time>previous.time))return false;
 double interval=current.time-previous.time;if(!TimeFinite(interval)||interval<=0||interval>1)return false;
 float dt=(float)interval;if(!(dt>0)||!FinitePose::Finite(dt))return false;
 PoseQuat oldQ=PoseFromMatrix(previous.pose),newQ=PoseFromMatrix(current.pose);
 FinitePose::Vec3 rotation;
 if(!FinitePose::LogSO3(PoseUnit(FinitePose::Mul(newQ,FinitePose::Inverse(oldQ))),rotation))return false;
 MotionFact result={0};result.sample=current;result.quality=IntervalEstimate;
 result.linear=FinitePose::Scale(FinitePose::Sub(FinitePose::Position(current.pose),FinitePose::Position(previous.pose)),1/dt);
 result.angular=FinitePose::Scale(rotation,1/dt);
 if(!FinitePose::Finite(result.linear)||!FinitePose::Finite(result.angular))return false;
 out=result;return true;
}
static bool Exact(const MotionFact& m){return Valid(m.sample)&&m.sample.domain==VerifiedNativeTime&&m.quality==ExactInstantaneous&&FinitePose::Finite(m.linear)&&FinitePose::Finite(m.angular);}
static bool SamePose(const PoseMatrix& a,const PoseMatrix& b){for(u32 i=0;i<16;++i)if(a.a[i]!=b.a[i])return false;return true;}
static FinitePose::Motion KernelMotion(const MotionFact& m){FinitePose::Motion result={0};result.pose=m.sample.pose;result.linear=m.linear;result.spatialAngular=m.angular;result.velocityKnown=Exact(m)?FinitePose::RequiredVelocity:0;return result;}
static EdgeToken BeforeNativePlay(State& s,const MotionFact& outgoing){
 EdgeToken token={1,++s.nextEdge,++s.forwardDepth};
 // An unfinished local frame is not a rendered outgoing edge.
 if(s.frame.open){Invalidate(s,FrameStillOpen);return token;}
 if(token.depth>1){Invalidate(s,Reentrant);return token;}
 s.edge.open=1;s.edge.serial=token.serial;s.edge.depth=token.depth;s.edge.oldGeneration=s.generation;s.edge.valid=0;
 if(!s.bound||!Same(s.owner,outgoing.sample.owner)||!outgoing.sample.ownerLive){s.lastReason=OwnerInvalid;return token;}
 if(!Exact(outgoing)){s.lastReason=UnknownEdgeMotion;return token;}
 if(outgoing.commit!=VerifiedRenderConsumed||!outgoing.commitSerial||!s.history.renderValid||outgoing.commitSerial!=s.history.render.commitSerial||
    outgoing.sample.time!=s.history.render.sample.time||!SamePose(outgoing.sample.pose,s.history.render.sample.pose)){
  s.lastReason=UncommittedOutgoing;return token;
 }
 if(outgoing.sample.generation!=s.generation){s.lastReason=GenerationChanged;return token;}
 s.edge.outgoing=outgoing;s.edge.valid=1;return token;
}
static bool AfterNativePlay(State& s,const EdgeToken& token,bool nativeReturnedSuccess,const Sample& currentOwner){
 if(!token.entered||token.depth!=s.forwardDepth){Invalidate(s,Reentrant);return false;}
 --s.forwardDepth;
 // A failed Play may already have cleared the native list (priority>9000).
 // Advance our observed generation and invalidate; do not resurrect history.
 if(!nativeReturnedSuccess||!Valid(currentOwner)||!s.bound||!Same(s.owner,currentOwner.owner)){
  ++s.generation;Invalidate(s,!nativeReturnedSuccess?NativeFailed:OwnerChanged);s.edge.open=0;return false;
 }
 if(token.depth>1||s.edge.serial!=token.serial||!s.edge.open){++s.generation;Invalidate(s,Reentrant);return false;}
 ++s.generation;s.active.valid=0;s.history.nativeValid=s.history.localValid=s.history.renderValid=0;s.edge.open=0;
 return s.edge.valid!=0;
}
static bool BeginExactIncoming(State& s,const MotionFact& incoming,float duration){
 if(!s.edge.valid||!Exact(incoming)||!s.bound||!Same(s.owner,incoming.sample.owner)||incoming.sample.generation!=s.generation){s.lastReason=UnknownNativeMotion;++s.counters.blocked;return false;}
 const MotionFact& outgoing=s.edge.outgoing;
 if(outgoing.sample.time!=incoming.sample.time||outgoing.sample.domain!=incoming.sample.domain){s.lastReason=EdgeTimeMismatch;++s.counters.blocked;s.edge.valid=0;return false;}
 if(outgoing.sample.chart!=incoming.sample.chart){s.lastReason=ChartChanged;++s.counters.blocked;s.edge.valid=0;return false;}
 Active next={0};FinitePose::Motion oldMotion=KernelMotion(outgoing),newMotion=KernelMotion(incoming);
 if(!FinitePose::Begin(next.kernel,oldMotion,newMotion,duration)){s.lastReason=InvalidPose;s.edge.valid=0;return false;}
 next.owner=s.owner;next.began=incoming.sample.time;next.generation=s.generation;next.domain=incoming.sample.domain;next.chart=incoming.sample.chart;next.valid=1;
 s.active=next;s.edge.valid=0;++s.counters.exactBegun;return true;
}
// Called at post-blend, before any Root1 writer. Exact native motion must be
// supplied explicitly; ordinary two-update differences remain estimates.
static bool Prepare(State& s,const Sample& native,u32 pass,const MotionFact* exactNative=0){
 if(s.frame.open){Invalidate(s,Reentrant);return false;}
 if(s.forwardDepth){Invalidate(s,Reentrant);return false;}
 if(!pass||!Bind(s,native))return false;
 if(native.generation!=s.generation){Invalidate(s,GenerationChanged);s.generation=native.generation;}
 Frame frame={0};frame.native=native;frame.candidate.sample=native;frame.pass=pass;frame.open=frame.valid=1;
 if(exactNative&&Exact(*exactNative)&&Same(exactNative->sample.owner,native.owner)&&exactNative->sample.generation==native.generation&&
    exactNative->sample.domain==native.domain&&exactNative->sample.updateSerial==native.updateSerial&&SamePose(exactNative->sample.pose,native.pose)&&
    exactNative->sample.chart==native.chart&&exactNative->sample.time==native.time){frame.candidate=*exactNative;frame.candidate.commit=NotCommitted;frame.candidate.commitSerial=0;}
 else if(s.history.nativeValid&&Estimate(s.history.native,native,frame.candidate))++s.counters.estimated;
 frame.nativeMotion=frame.candidate;
 if(s.active.valid){
  if(!Same(s.active.owner,native.owner)||s.active.generation!=native.generation||s.active.chart!=native.chart||s.active.domain!=native.domain){Invalidate(s,GenerationChanged);}
  else if(!Exact(frame.candidate)){s.active.valid=0;s.lastReason=UnknownNativeMotion;++s.counters.blocked;}
  else {
   double elapsed=native.time-s.active.began;FinitePose::Motion shown;
   if(!TimeFinite(elapsed)||elapsed<0||!FinitePose::Evaluate(s.active.kernel,KernelMotion(frame.candidate),(float)elapsed,shown)){s.active.valid=0;s.lastReason=NonpositiveTime;}
   else {frame.candidate.sample.pose=shown.pose;frame.candidate.linear=shown.linear;frame.candidate.angular=shown.spatialAngular;++s.counters.exactApplied;}
  }
 }
 s.frame=frame;++s.counters.prepared;return true;
}
static bool NoteRootWrite(State& s,u32 pass){if(!s.frame.open||s.frame.pass!=pass||!s.frame.valid)return false;s.frame.wroteRoot=1;return true;}
static bool ObserveCandidate(State& s,u32 pass,const PoseMatrix& actualLocalRelative){
 if(!s.frame.open||!s.frame.valid||s.frame.pass!=pass||!PoseRigid(actualLocalRelative))return false;
 if(!SamePose(actualLocalRelative,s.frame.candidate.sample.pose)){
  // A downstream limiter or an existing gameplay writer changed the pose.
  // The kernel's previous analytic velocities no longer describe this result.
  s.frame.candidate.sample.pose=actualLocalRelative;s.frame.candidate.quality=NoVelocity;
 }
 s.frame.candidateObserved=1;
 return true;
}
static bool FinishLocal(State& s,const Sample& current,u32 pass,bool hierarchyReturned,bool restored){
 if(!s.frame.open||s.frame.pass!=pass){s.lastReason=PassMismatch;return false;}
 // Invalidate already retired this frame and recorded its failure.
 // The matching hierarchy still owes closure, not a second cancellation.
 if(!s.frame.valid){s.frame.open=s.frame.wroteRoot=0;return false;}
 Frame frame=s.frame;s.frame.open=s.frame.wroteRoot=0;
 bool okay=frame.valid&&hierarchyReturned&&(!frame.wroteRoot||(restored&&frame.candidateObserved))&&Valid(current)&&Same(current.owner,frame.native.owner)&&
  current.generation==frame.native.generation&&current.updateSerial==frame.native.updateSerial&&!s.forwardDepth;
 if(!okay){Invalidate(s,!hierarchyReturned?HierarchyFailed:frame.wroteRoot&&!restored?RestoreFailed:OwnerChanged);return false;}
 if(frame.wroteRoot)++s.counters.restored;
 s.history.native=frame.native;s.history.nativeValid=1;
 // A computed candidate not written into the hierarchy is not consumed.
 // Retain the actual native state in that case, never the unused smoother.
 MotionFact consumed=frame.wroteRoot?frame.candidate:frame.nativeMotion;
 consumed.commit=LocalHierarchyCommitted;consumed.commitSerial=++s.serial;s.history.local=consumed;s.history.localValid=1;
 ++s.counters.localCommitted;return true;
}
// Only an actual renderer consumer proof may promote local history. C3
// observation does not call this, because that proof is currently missing.
static bool ConfirmRender(State& s,const Sample& consumed,u32 localSerial){
 if(!Valid(consumed)||!s.history.localValid||!Same(s.history.local.sample.owner,consumed.owner)||localSerial!=s.history.local.commitSerial||consumed.generation!=s.generation||
    s.history.local.sample.generation!=consumed.generation||s.history.local.sample.updateSerial!=consumed.updateSerial||
    s.history.local.sample.time!=consumed.time||s.history.local.sample.domain!=consumed.domain||s.history.local.sample.chart!=consumed.chart||
    !SamePose(s.history.local.sample.pose,consumed.pose))return false;
 s.history.render=s.history.local;s.history.render.commit=VerifiedRenderConsumed;s.history.renderValid=1;++s.counters.renderCommitted;return true;
}
}
