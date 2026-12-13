#pragma once
#include "ActionOwnerSession.h"
#include "PostBlendMotionAdapter.h"
namespace OwnedMotion {
enum Proof {LocalControlled=1,SelectedWeapon=2,KnownSkeleton=4,ContextMatched=8,Required=15};
struct Input {void *actor,*weapon,*context,*skeleton,*pose,*definition;u32 thread,proof;};
struct ContextToken {u32 entered,depth,epoch;void* context;float delta;};
struct Bridge {ActionOwnerSession references;PostBlendMotion::State state;u32 epoch,updateSerial,contextDepth,nested,receivedTimeKnown;double receivedTime;};
static void Cancel(Bridge& b,PostBlendMotion::Reason reason){
 PostBlendMotion::Invalidate(b.state,reason);b.state.bound=0;ActionOwnerClear(b.references);++b.epoch;
 b.receivedTime=0;b.receivedTimeKnown=0;b.updateSerial=0;
}
static bool Matches(const Bridge& b,const Input& in){
 return b.state.bound&&(in.proof&Required)==Required&&ActionOwnerLive(b.references,in.actor,in.weapon)&&
  b.references.context==in.context&&b.state.owner.skeleton==(u32)in.skeleton&&b.state.owner.pose==(u32)in.pose&&
  b.state.owner.definition==(u32)in.definition&&b.state.owner.thread==in.thread;
}
static bool Bind(Bridge& b,const Input& in){
 if((in.proof&Required)!=Required||!in.actor||!in.weapon||!in.context||!in.skeleton||!in.pose||!in.definition||!in.thread){Cancel(b,PostBlendMotion::OwnerInvalid);return false;}
 if(Matches(b,in))return true;
 // Cancel old numeric receipts before the GetProxy operations can reenter.
 Cancel(b,PostBlendMotion::OwnerChanged);
 if(!ActionOwnerCapture(b.references,in.actor,in.weapon)||b.references.context!=in.context){ActionOwnerClear(b.references);return false;}
 if(!ActionOwnerLive(b.references,in.actor,in.weapon)){ActionOwnerClear(b.references);return false;}
 PostBlendMotion::Identity id={(u32)in.actor,(u32)in.weapon,b.references.actor.id,b.references.weapon.id,
  (u32)b.references.actor.proxy,(u32)b.references.weapon.proxy,(u32)b.references.component,(u32)in.context,
  (u32)in.skeleton,(u32)in.pose,(u32)in.definition,in.thread,b.epoch};
 b.state.owner=id;b.state.bound=1;if(!b.state.generation)b.state.generation=1;return true;
}
static PostBlendMotion::Sample SampleNow(const Bridge& b,const Input& in,const PoseMatrix& pose){
 PostBlendMotion::Sample s={0};s.owner=b.state.owner;s.pose=pose;s.time=b.receivedTime;
 s.domain=b.receivedTimeKnown?PostBlendMotion::ReceivedContextDelta:PostBlendMotion::UnknownTime;
 s.generation=b.state.generation;s.updateSerial=b.updateSerial;s.chart=1;s.ownerLive=Matches(b,in)?1:0;return s;
}
static ContextToken BeforeContext(Bridge& b,const Input& in,void* receiver,float nativeDelta){
 ContextToken token={0};if(receiver!=in.context||!Bind(b,in))return token;
 token.entered=1;token.depth=++b.contextDepth;token.epoch=b.epoch;token.context=receiver;token.delta=nativeDelta;
 if(token.depth>1){b.nested=1;PostBlendMotion::Invalidate(b.state,PostBlendMotion::Reentrant);}
 return token;
}
static bool AfterContext(Bridge& b,const ContextToken& token,const Input& current){
 if(!token.entered)return false;
 if(token.depth!=b.contextDepth||!b.contextDepth){PostBlendMotion::Invalidate(b.state,PostBlendMotion::Reentrant);return false;}
 --b.contextDepth;
 if(token.epoch!=b.epoch||token.context!=current.context||!Matches(b,current)){Cancel(b,PostBlendMotion::OwnerChanged);return false;}
 // This is one context invocation, never one instance and never one frame.
 // Multiple calls at the same game frame are retained as multiple updates.
 ++b.updateSerial;
 bool okay=!b.nested&&FinitePose::Finite(token.delta)&&token.delta>0&&token.delta<=1;
 if(okay){b.receivedTime+=(double)token.delta;b.receivedTimeKnown=1;}
 else {b.receivedTimeKnown=0;b.state.history.nativeValid=0;b.state.active.valid=0;b.state.lastReason=PostBlendMotion::NonpositiveTime;}
 if(!b.contextDepth)b.nested=0;return okay;
}
static bool PostBlend(Bridge& b,const Input& in,const PoseMatrix& rawRelative,u32 pass){
 if(!Bind(b,in))return false;
 return PostBlendMotion::Prepare(b.state,SampleNow(b,in,rawRelative),pass,0);
}
static bool LocalFinished(Bridge& b,const Input& current,const PoseMatrix& restoredRelative,u32 pass,bool hierarchyReturned,bool restored){
 PostBlendMotion::Sample fresh=SampleNow(b,current,restoredRelative);
 return PostBlendMotion::FinishLocal(b.state,fresh,pass,hierarchyReturned,restored);
}
// The concrete engine bridge cannot certify instantaneous composite motion
// or actual renderer consumption yet. It never calls ConfirmRender, never
// promotes IntervalEstimate to Exact, and never enables a new root writer.
}
