#pragma once
#include <stdint.h>
#include <limits.h>
// Production state machine: no platform dependencies, allocation, native writes,
// D3D calls or retained object ownership. All addresses are copied 32-bit values.
namespace hud_batch {
using U=uint32_t;
static constexpr U Capacity=0x6000, Stride=44, SampleCapacity=64;
enum Reason : U { Ok, InvalidObservation, SessionFault, UnknownPrefix, CoverageGap,
 MixedProducer, InvalidPacket, LockFailed, UploadUnproven, TicketMissing,
 TicketMismatch, UnlockFailed, NotOrdinary, DrawMismatch, OwnerChanged,
 StreamUnproven, WrongProducerAxis, MathUnproven, Stopped, GuiScopeUnproven, ReasonCount };
// Explicit contracts; generic coverage is NEVER geometry or tick authority.
enum class BatchPolicy : U { SinglePictureDiagnostic, WholeBatchOwnedSameTarget, CompleteBatchProvenance };
enum Event : U { FastCommit, SlowCommit, UploadAttempt, FinalDraw, FaultEvent };
struct Identity {
 U producerToken=0,manager=0,controller=0,fieldIndex=0;
 uint64_t scopeSerial=0;
 U renderer=0,device=0;
 U cameraToken=0,canvasWidthBits=0,canvasHeightBits=0,mode=0,axis=0;
};
struct Production {
 U quad=0,thread=0,count=0,packet=0,delta=0;
 // valid certifies successful reads, exact ordinary class/current drawer,
 // capture==0, readiness/skip flags, healthy paired scope acquisition.
 // eligible is a FRESH strict structural single-Picture producer inspection.
 // Exact evidenced field-axis mapping is checked by this core as well.
 bool valid=false,eligible=false,guiScope=false; // fresh observed native Transform GUI scope
 Identity producer;
};
struct Upload {
 U quad=0,thread=0,flushFrame=0,wrapper=0,nativeVB=0,start=0,count=0,
   stride=0,lockCount=0,lockResult=0,zeroSentinel=0;
 bool valid=false;
};
struct Draw {
 U quad=0,thread=0,flushFrame=0,wrapper=0,nativeVB=0,start=0,count=0,
   primitiveCount=0,type=0,lockCount=0;
 Identity owner; // freshly resolved manager/controller/camera, not a saved node read
 bool ordinary=false,valid=false,streamChecked=false,declarationFloat3=false,
      ordinaryFrequency=false;
 U streamVB=0,streamOffset=0,streamStride=0;
 uint32_t shaderValue=0;bool shaderStructural=false;
 bool mathCertified=false; // separate actual current camera/effect/target certificate
};
struct Batch {
 U quad=0,thread=0,covered=0;
 uint64_t generation=0;
 bool present=false,pure=false,poisoned=true;
 bool allObservedGui=false;
 bool allFreshTicks=false,ownerContextCompatible=false,multipleTokens=false,multipleScopes=false;U fieldMask=0;
 Identity producer;
};
struct Ticket { Upload source; uint64_t generation=0; bool valid=false; };
struct Sample {
 U policy=0;
 U event=0,reason=0,quad=0,thread=0,oldCount=0,count=0,packet=0,
   flushFrame=0,wrapper=0,nativeVB=0,start=0,stride=0;
 Identity producer;
 uint64_t generation=0;
 U streamVB=0,streamOffset=0,streamStride=0;
 U fieldMask=0;bool allFreshTicks=false,multipleTokens=false,multipleScopes=false;
 U shaderValue=0;bool shaderStructural=false;
 bool streamChecked=false,declarationFloat3=false,ordinaryFrequency=false,mathCertified=false;
};
struct Stats {
 uint64_t fast=0,slow=0,generations=0,uploads=0,tickets=0,
   ordinaryDraws=0,pureCandidates=0,mathCertifiedCandidates=0,samples=0;
 uint64_t guiScopeIntervals=0,nonGuiScopeIntervals=0;
 uint64_t allTickMultiProducerTicketDraws=0,allTickDifferentTokenTicketDraws=0;
 uint64_t wholeBatchCandidates=0,wholeBatchMathCertified=0,completeBatchReceipts=0;
 uint64_t reasons[ReasonCount]={};
};
struct Core {
 Batch batch; Ticket ticket; Stats stats; Sample samples[SampleCapacity];
 U boundThread=0; bool disabled=false,stopped=false;
 static constexpr bool apply_enabled=false;
 static bool sameProducer(const Identity& a,const Identity& b) {
  return a.producerToken==b.producerToken && a.manager==b.manager &&
   a.controller==b.controller && a.fieldIndex==b.fieldIndex &&
   a.scopeSerial==b.scopeSerial && a.cameraToken==b.cameraToken &&
   a.canvasWidthBits==b.canvasWidthBits && a.canvasHeightBits==b.canvasHeightBits &&
   a.mode==b.mode && a.axis==b.axis && a.renderer==b.renderer && a.device==b.device;
 }
 static bool sameOwnerContext(const Identity& a,const Identity& b){
  return a.manager==b.manager&&a.controller==b.controller&&a.cameraToken==b.cameraToken&&a.canvasWidthBits==b.canvasWidthBits&&a.canvasHeightBits==b.canvasHeightBits&&a.mode==b.mode&&a.renderer==b.renderer&&a.device==b.device;
 }
 static bool validProducer(const Identity& a) {
  return a.producerToken && a.manager && a.controller && a.fieldIndex<4 && a.scopeSerial && a.axis==(a.fieldIndex<2?2u:1u);
 }
 void record(Sample s,Reason reason) {
  s.reason=reason;s.generation=batch.generation;
  samples[stats.samples++%SampleCapacity]=s;++stats.reasons[reason];
 }
 void fault() {
  disabled=true;batch.poisoned=true;ticket.valid=false;
  Sample s;s.event=FaultEvent;record(s,SessionFault);
 }
 void stop(){stopped=true;batch.poisoned=true;ticket.valid=false;}
 Reason production(const Production& p) {
  Sample s;s.event=p.delta==6?FastCommit:SlowCommit;s.quad=p.quad;s.thread=p.thread;
  s.count=p.count;s.packet=p.packet;s.producer=p.producer;
  if(p.delta==6)++stats.fast;else ++stats.slow;
  auto reject=[&](Reason r){batch.poisoned=true;ticket.valid=false;record(s,r);return r;};
  if(stopped)return reject(Stopped);
  if(disabled)return reject(SessionFault);
  if(!p.thread || (boundThread && p.thread!=boundThread)){disabled=true;return reject(SessionFault);}
  boundThread=p.thread;
  if(!p.valid||!p.quad||(p.delta!=3&&p.delta!=6)||p.count<p.delta||
     p.count>=Capacity||p.count%3)return reject(InvalidObservation);
  // Single bounded record, not a global singleton claim: another quad may
  // replace it only at a complete zero-origin interval; otherwise reject.
  const U old=p.count-p.delta;s.oldCount=old;
  const uint64_t packet=uint64_t(p.quad)+0x64+uint64_t(old)*Stride;
  // Include the complete packet extent in checked arithmetic, not just its start.
  if(packet>UINT32_MAX||packet+uint64_t(p.delta)*Stride>uint64_t(UINT32_MAX)+1||
     p.packet!=packet)return reject(InvalidPacket);
  if(!old) {
   if(batch.generation==UINT64_MAX){disabled=true;return reject(SessionFault);}
   uint64_t gen=batch.generation+1;batch=Batch{};batch.generation=gen;
   batch.quad=p.quad;batch.thread=p.thread;batch.present=true;batch.poisoned=false;
   batch.pure=true;batch.allObservedGui=true;batch.allFreshTicks=true;batch.ownerContextCompatible=true;batch.producer=p.producer;++stats.generations;ticket.valid=false;
  } else {
   if(!batch.present)return reject(UnknownPrefix);
   if(batch.poisoned||batch.quad!=p.quad||batch.thread!=p.thread||batch.covered!=old)
    return reject(CoverageGap);
  }
  batch.covered=p.count;
  if(p.guiScope)++stats.guiScopeIntervals;else ++stats.nonGuiScopeIntervals;
  batch.allObservedGui=batch.allObservedGui&&p.guiScope;
  batch.allFreshTicks=batch.allFreshTicks&&p.eligible&&validProducer(p.producer);
  batch.ownerContextCompatible=batch.ownerContextCompatible&&sameOwnerContext(batch.producer,p.producer);
  batch.multipleTokens=batch.multipleTokens||batch.producer.producerToken!=p.producer.producerToken;
  batch.multipleScopes=batch.multipleScopes||batch.producer.scopeSerial!=p.producer.scopeSerial;
  if(p.eligible&&validProducer(p.producer))batch.fieldMask|=1u<<p.producer.fieldIndex;
  s.fieldMask=batch.fieldMask;s.allFreshTicks=batch.allFreshTicks;s.multipleTokens=batch.multipleTokens;s.multipleScopes=batch.multipleScopes;
  batch.pure=batch.pure&&p.eligible&&validProducer(p.producer)&&sameProducer(batch.producer,p.producer);
  Reason result=batch.pure?Ok:((p.eligible && p.producer.axis!=(p.producer.fieldIndex<2?2u:1u))?WrongProducerAxis:MixedProducer);record(s,result);return result;
 }
 Reason upload(const Upload& u) {
  ++stats.uploads;ticket.valid=false; // EVERY attempt, including NULL, replaces the ticket.
  Sample s;s.event=UploadAttempt;s.quad=u.quad;s.thread=u.thread;s.count=u.count;
  s.flushFrame=u.flushFrame;s.wrapper=u.wrapper;s.nativeVB=u.nativeVB;s.start=u.start;s.stride=u.stride;
  s.producer=batch.producer;
  auto done=[&](Reason r){record(s,r);return r;};
  if(stopped)return done(Stopped);
  if(disabled)return done(SessionFault);
  if(boundThread && u.thread!=boundThread){disabled=true;batch.poisoned=true;return done(SessionFault);}
  if(!u.valid||u.zeroSentinel||!u.flushFrame||!u.wrapper||!u.nativeVB){batch.poisoned=true;return done(InvalidObservation);}
  if(!u.lockResult)return done(LockFailed);
  if(!batch.present||batch.poisoned||batch.quad!=u.quad||batch.thread!=u.thread||
    boundThread!=u.thread||batch.covered!=u.count||!u.count||u.count>=Capacity||
    u.count%3||u.stride!=Stride||u.lockCount!=1||u.start>=Capacity||
    uint64_t(u.start)+u.count>=Capacity)return done(UploadUnproven);
  ticket.source=u;ticket.generation=batch.generation;ticket.valid=true;++stats.tickets;
  return done(Ok);
 }
 Reason preliminary(const Draw& d,const Ticket& t,bool requirePure=true) const {
  if(!d.ordinary)return NotOrdinary;
  if(stopped)return Stopped;
  if(disabled)return SessionFault;
  if(!d.valid||!d.count||d.count>=Capacity||d.count%3||d.type!=4||
    uint64_t(d.primitiveCount)*3!=d.count||d.start>=Capacity||
    uint64_t(d.start)+d.count>=Capacity)return (DrawMismatch);
  if(!batch.present||batch.poisoned||batch.quad!=d.quad||batch.thread!=d.thread||
     boundThread!=d.thread||batch.covered!=d.count)return (CoverageGap);
  if(requirePure&&!batch.pure)return (MixedProducer);
  if(batch.producer.manager!=d.owner.manager||batch.producer.controller!=d.owner.controller||
     batch.producer.cameraToken!=d.owner.cameraToken||
     batch.producer.canvasWidthBits!=d.owner.canvasWidthBits||
     batch.producer.canvasHeightBits!=d.owner.canvasHeightBits||batch.producer.mode!=d.owner.mode||
     batch.producer.renderer!=d.owner.renderer||batch.producer.device!=d.owner.device)return (OwnerChanged);
  if(!t.valid)return (TicketMissing);
  const Upload& u=t.source;
  if(t.generation!=batch.generation||u.quad!=d.quad||u.thread!=d.thread||
     u.flushFrame!=d.flushFrame||u.wrapper!=d.wrapper||u.nativeVB!=d.nativeVB||
     u.start!=d.start||u.count!=d.count)return (TicketMismatch);
  if(d.lockCount)return (UnlockFailed);
  return Ok;
 }
 // Observational route only: does NOT alter strict single-token admission.
 bool multiTickTicketCandidate(const Draw& d) const {
  return !batch.pure&&batch.allFreshTicks&&batch.ownerContextCompatible&&(batch.multipleTokens||batch.multipleScopes)&&preliminary(d,ticket,false)==Ok;
 }
 bool wantsStream(const Draw& d) const { return preliminary(d,ticket)==Ok; }
 // Read-only eligibility checks, never consume and never grant math authority.
 bool wantsWholeBatchStream(const Draw& d) const {
  return batch.allFreshTicks&&batch.ownerContextCompatible&&preliminary(d,ticket,false)==Ok;
 }
 bool wantsCompleteBatchStream(const Draw& d) const {
  return batch.allObservedGui&&batch.ownerContextCompatible&&preliminary(d,ticket,false)==Ok;
 }
 Reason draw(const Draw& d) {return consumePolicy(d,BatchPolicy::SinglePictureDiagnostic);}
 // Caller must first evaluate the actual generation-bound source/target math
 // certificate and set mathCertified ONLY from that result. No SinglePicture lie.
 Reason consumeWholeBatchOwnedSameTarget(const Draw& d) {
  return consumePolicy(d,BatchPolicy::WholeBatchOwnedSameTarget);
 }
 // Receipt proves CPU coverage -> one successful upload -> actual draw stream.
 // It grants NO geometric/fullcanvas/POSITION authority. The caller must combine
 // it with a separately evaluated geometry/source certificate and shader checks.
 Reason consumeCompleteBatchProvenance(const Draw& d) {
  return consumePolicy(d,BatchPolicy::CompleteBatchProvenance);
 }
private:
 Reason consumePolicy(const Draw& d,BatchPolicy policy) {
  Sample s;s.policy=static_cast<U>(policy);s.event=FinalDraw;s.quad=d.quad;s.thread=d.thread;s.count=d.count;
  s.flushFrame=d.flushFrame;s.wrapper=d.wrapper;s.nativeVB=d.nativeVB;s.start=d.start;
  s.stride=d.streamStride;s.producer=batch.producer;s.streamChecked=d.streamChecked;s.mathCertified=d.mathCertified;s.fieldMask=batch.fieldMask;s.allFreshTicks=batch.allFreshTicks;s.multipleTokens=batch.multipleTokens;s.multipleScopes=batch.multipleScopes;s.shaderValue=d.shaderValue;s.shaderStructural=d.shaderStructural;
  s.streamVB=d.streamVB;s.streamOffset=d.streamOffset;s.streamStride=d.streamStride;
  s.declarationFloat3=d.declarationFloat3;s.ordinaryFrequency=d.ordinaryFrequency;
  auto done=[&](Reason r){record(s,r);return r;};
  if(!d.ordinary)return done(NotOrdinary); // cached/unknown cannot borrow OR consume
  ++stats.ordinaryDraws;if(multiTickTicketCandidate(d)){++stats.allTickMultiProducerTicketDraws;if(batch.multipleTokens)++stats.allTickDifferentTokenTicketDraws;}const Ticket t=ticket;ticket.valid=false; // consume once, even on rejection
  if(stopped)return done(Stopped);
  if(disabled)return done(SessionFault);
  if(boundThread && d.thread!=boundThread){disabled=true;batch.poisoned=true;return done(SessionFault);}
  if(!d.valid)batch.poisoned=true;
  Reason pre=preliminary(d,t,policy==BatchPolicy::SinglePictureDiagnostic);
  if(pre==Ok&&policy!=BatchPolicy::SinglePictureDiagnostic&&!batch.ownerContextCompatible)pre=OwnerChanged;
  if(pre==Ok&&policy==BatchPolicy::WholeBatchOwnedSameTarget&&!batch.allFreshTicks)pre=MixedProducer;
  if(pre==Ok&&policy==BatchPolicy::CompleteBatchProvenance&&!batch.allObservedGui)pre=GuiScopeUnproven;
  if(pre!=Ok)return done(pre);
  const Upload& u=t.source;
  if(!d.streamChecked||!d.declarationFloat3||!d.ordinaryFrequency||
     d.streamVB!=u.nativeVB||d.streamOffset||d.streamStride!=Stride)return done(StreamUnproven);
  if(policy==BatchPolicy::CompleteBatchProvenance){++stats.completeBatchReceipts;return done(Ok);}
  if(policy==BatchPolicy::WholeBatchOwnedSameTarget)++stats.wholeBatchCandidates;else ++stats.pureCandidates;
  if(!d.mathCertified)return done(MathUnproven);
  if(policy==BatchPolicy::WholeBatchOwnedSameTarget)++stats.wholeBatchMathCertified;else ++stats.mathCertifiedCandidates;
  return done(Ok); // diagnostic certificate only; APPLY remains off
 }
};
}
