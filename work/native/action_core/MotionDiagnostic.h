#pragma once
#include "OwnedMotionBridge.h"
#include "InvocationCompletion.h"
#include "../../../lens-mvp/source/motion_schedule_protocol.hpp"
#include "../../../lens-mvp/source/motion_palette_history.hpp"
extern "C" long __cdecl _InterlockedDecrement(long volatile*);
#pragma intrinsic(_InterlockedDecrement)
// C3 observes existing writers. It never enables the residual kernel or
// modifies camera source/aux/input. Proxy retention is an explicit side effect.
namespace MotionDiagnostic {
enum {Magic=0x3344504du,Capacity=2048,Slots=8,Depth=4};
struct Row {
 volatile u32 sequence;
 u32 event,clockMs,threadId,passId,depth,flags,reason,caller,actor,weapon;
 u32 context,skeleton,pose,definition,updateSerial,generation,ownerEpoch;
 u32 actorProxy,weaponProxy,component,trigger,bundle,localSerial,rootBorrow;
 u32 qpcLow,qpcHigh,deltaBits,timeLow,timeHigh,velocityQuality,matrixMask;
 u32 camera[16],root[16],mesh[16],nativeRelative[16],candidate[16],local[16];
};
struct Trace {u32 magic,version,headerBytes,rowBytes,capacity;volatile u32 published,busyDrops,invalid,busy,overwritten,wraps,passes;u32 reserved,qpfLow,qpfHigh,reserved3;Row rows[Capacity];};
struct Scope {
 u32 thread,loss,pass,hierarchyDepth,valid,borrow;
 void *skeleton,*pose,*definition;
 PoseMatrix camera,root,mesh,relative;
 u32 actionActor,actionWeapon,actionContext,actionEpoch;
 bf2oe_motion_schedule::ActionSample actions;
 bf2oe_motion_schedule::PartSample parts;
 OwnedMotion::Bridge bridge;
 u32 p1Decision,p1Phase,p1Ammo,p1PriorBorrow,p1ActualActor;
 OwnedMotion::ContextToken contexts[Depth];InvocationCompletion::Stack contextCalls;
 PostBlendMotion::EdgeToken plays[Depth];InvocationCompletion::Stack playCalls;
};
static Scope scopes[Slots]={0};
static_assert(sizeof(Row)==512,"C3 row");
static_assert(sizeof(Trace)==64+512*Capacity,"C3 journal");
}
extern "C" volatile MotionDiagnostic::Trace MotionTrace={MotionDiagnostic::Magic,4,64,512,MotionDiagnostic::Capacity};
extern "C" volatile u32 MotionContextResumeAddress=0;
extern "C" volatile u32 NativeFirstPersonTransitionMode=0;
namespace MotionDiagnostic {
static bool Lock(){if(_InterlockedCompareExchange((volatile long*)&MotionTrace.busy,1,0)){_InterlockedIncrement((volatile long*)&MotionTrace.busyDrops);return false;}return true;}
static void Unlock(){_InterlockedExchange((volatile long*)&MotionTrace.busy,0);}
static u32 Thread(){typedef u32 (__stdcall* F)();return (*engine<F*>(0x87f104))();}
static Scope* Find(u32 tid){for(u32 i=0;i<Slots;++i)if(scopes[i].thread==tid)return &scopes[i];return 0;}
static void CloseInvalidFrame(Scope& s){
 if(s.bridge.state.frame.open){PostBlendMotion::Sample dead={0};PostBlendMotion::FinishLocal(s.bridge.state,dead,s.bridge.state.frame.pass,true,false);}
}
static void Reap(Scope& s,u32 currentId){
 while(InvocationCompletion::Reapable(s.contextCalls,currentId)){
  u32 index=s.contextCalls.depth-1;OwnedMotion::ContextToken t=s.contexts[index];
  if(t.entered&&t.depth==s.bridge.contextDepth)--s.bridge.contextDepth;
  InvocationCompletion::Pop(s.contextCalls,s.contextCalls.ids[index]);s.bridge.receivedTimeKnown=0;
  PostBlendMotion::Invalidate(s.bridge.state,PostBlendMotion::Reentrant);
 }
 while(InvocationCompletion::Reapable(s.playCalls,currentId)){
  u32 index=s.playCalls.depth-1;PostBlendMotion::EdgeToken t=s.plays[index];
  if(t.entered&&t.depth==s.bridge.state.forwardDepth)--s.bridge.state.forwardDepth;
  InvocationCompletion::Pop(s.playCalls,s.playCalls.ids[index]);++s.bridge.state.generation;
  PostBlendMotion::Invalidate(s.bridge.state,PostBlendMotion::Reentrant);
 }
 if(!s.bridge.contextDepth)s.bridge.nested=0;
 if(!s.hierarchyDepth&&s.bridge.state.frame.open)CloseInvalidFrame(s);
}
static Scope* Get(u32 tid,u32 currentId=0,bool allocate=false){
 Scope* empty=0;for(u32 i=0;i<Slots;++i){Scope& s=scopes[i];if(s.thread==tid){
 if(s.loss!=MotionTrace.busyDrops){OwnedMotion::Cancel(s.bridge,PostBlendMotion::Reentrant);s.valid=0;s.loss=MotionTrace.busyDrops;}Reap(s,currentId);return &s;
 }if(!s.thread&&!empty)empty=&s;}if(empty&&allocate){empty->thread=tid;empty->loss=MotionTrace.busyDrops;return empty;}return 0;
}
static void RejectTarget(Scope* s,void* context,void* skeleton=0){
 if(s&&s->bridge.state.bound&&((context&&s->bridge.references.context==context)||(skeleton&&s->bridge.state.owner.skeleton==(u32)skeleton)))
  {OwnedMotion::Cancel(s->bridge,PostBlendMotion::OwnerInvalid);s->valid=0;}
}
static OwnedMotion::Input Input(u32 tid,void* expectedContext=0,void* expectedSkeleton=0){
 OwnedMotion::Input in={0};in.thread=tid;void* actor=local_actor();
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x2b8)!=0)return in;
 in.actor=actor;in.proof|=OwnedMotion::LocalControlled;
 void* weapon=inspect_weapon(actor);if(!weapon||!field<u8>(weapon,0x1cc))return in;
 in.weapon=weapon;in.proof|=OwnedMotion::SelectedWeapon;
 // Reject unrelated animation contexts before scanning the local skeleton.
 // These are callback-local reads; no context or skeleton lifetime is cached.
 void* component=field<void*>(weapon,0x1a4);if(!component||field<void*>(component,0)!=engine<void*>(0x8f6ca0))return in;
 void* context=field<void*>(component,4);if(!context||(expectedContext&&expectedContext!=context))return in;
 void* skeleton=field<void*>(actor,0x288);if(!skeleton||(expectedSkeleton&&skeleton!=expectedSkeleton)||!RootSkeletonProfile(skeleton))return in;
 in.skeleton=skeleton;in.pose=field<void*>(skeleton,4);in.definition=field<void*>(skeleton,8);in.proof|=OwnedMotion::KnownSkeleton;
 in.context=context;in.proof|=OwnedMotion::ContextMatched;return in;
}
// This lock only guards the optional report. Reader contention must never
// count as a MotionTrace loss or invalidate the animation bridge.
static volatile long scheduleLock=0,scheduleDropped=0;
static u32 scheduleStart=0;
static bf2oe_motion_schedule::Snapshot schedule={};
static bf2oe_motion_schedule::PartSample lastParts={};
static bf2oe_motion_palette::History paletteHistory={};
static PoseMatrix Read(void* pose,u32 slot);
#include "MotionScheduleActions.h"
static bool ScheduleEnter(){
 return _InterlockedCompareExchange(&scheduleLock,1,0)==0;
}
static void ScheduleLeave(){_InterlockedExchange(&scheduleLock,0);}
// Match the last validated update's skeleton without dereferencing it.
// The hook still executes normally when this optional observation is busy.
static bf2oe_motion_schedule::Timing timing={};
static volatile long markLoss=0;
enum class Stage { Enter, Local, Returned, Busy, ScopeMissing, WrongDepth, InvalidInput };
static void MarkHierarchy(void* skeleton,u32 tid,Stage stage){
 if(!scheduleActive)return;
 if(!ScheduleEnter()){_InterlockedIncrement(&markLoss);return;}
 const auto& u=schedule.update;
 if(scheduleActive&&u.serial&&skeleton&&(u32)skeleton==u.skeleton){
  if(stage==Stage::Local)++timing.local;
  else {
   typedef int (__stdcall* Query)(long long*);
   long long q=0;(*engine<Query*>(0x87f124))(&q);
   if(stage==Stage::Enter){
    ++timing.entered;timing.entryUpdate=u.serial;timing.entryThread=tid;
    timing.entryLow=(u32)q;timing.entryHigh=(u32)((unsigned long long)q>>32);
   }else{
    ++timing.returned;timing.returnUpdate=u.serial;timing.returnThread=tid;
    timing.returnLow=(u32)q;timing.returnHigh=(u32)((unsigned long long)q>>32);
    if(stage==Stage::Busy)++timing.lockMiss;
    if(stage==Stage::ScopeMissing)++timing.scopeMiss;
    if(stage==Stage::WrongDepth)++timing.depthMiss;
    if(stage==Stage::InvalidInput)++timing.proofMiss;
   }
  }
 }
 ScheduleLeave();
}
#include "MotionSprint.h"
// Read only inside an active diagnostic and a validated 70-bone hierarchy.
static void ScheduleParts(bf2oe_motion_schedule::PartStage& stage,const void* source,u32 stride,u32 count){
 stage.valid=0;
 if(!source||count<2||count>16)return;
 const auto* bytes=static_cast<const u8*>(source)+54*stride;
 const PoseMatrix& gun=*reinterpret_cast<const PoseMatrix*>(bytes);
 if(!PoseRigid(gun))return;
 const auto inv=PoseInv(gun);
 for(u32 k=1;k<count;k++){
  const auto& part=*reinterpret_cast<const PoseMatrix*>(bytes+k*stride);
  if(!PoseRigid(part))continue;
  const auto m=PoseMul(part,inv);
  const auto q=PoseFromMatrix(m);
  auto* out=stage.relative[k-1];
  out[0]=m.a[12];out[1]=m.a[13];out[2]=m.a[14];
  out[3]=q.x;out[4]=q.y;out[5]=q.z;out[6]=q.w;
  stage.valid|=1u<<k;
 }
}
static bool ScheduleMatches(const Scope& s,const OwnedMotion::Input& in){
 return s.actions.pass&&s.actions.pass==s.pass&&s.pose==in.pose&&s.definition==in.definition&&
        s.actionActor==(u32)in.actor&&s.actionWeapon==(u32)in.weapon&&
        s.actionContext==(u32)in.context&&s.actionEpoch==s.bridge.epoch;
}
static void ScheduleObserve(const Scope& s,const OwnedMotion::Input& in,bool hierarchy){
 if(!scheduleActive||(in.proof&OwnedMotion::Required)!=OwnedMotion::Required)return;
 if(!ScheduleEnter()){_InterlockedIncrement(&scheduleDropped);return;}
 const u32 now=clock_ms();
 if(scheduleActive&&now-scheduleStart>=18000u)_InterlockedExchange(&scheduleActive,0);
 if(scheduleActive){
  const u32* palette=hierarchy?field<const u32*>(in.skeleton,0x10):0;
  if(!hierarchy||(palette&&field<u32>(in.skeleton,0x14)==70)){
   auto& pose=hierarchy?schedule.hierarchy:schedule.update;
   ++pose.serial;pose.actor=(u32)in.actor;pose.weapon=(u32)in.weapon;
   pose.context=(u32)in.context;pose.skeleton=(u32)in.skeleton;pose.palette=(u32)palette;
   pose.epoch=s.bridge.epoch;pose.thread=in.thread;pose.tick=now;
   typedef int (__stdcall* Query)(long long*);
   long long q=0;(*engine<Query*>(0x87f124))(&q);
   pose.qpcLow=(u32)q;pose.qpcHigh=(u32)((unsigned long long)q>>32);
   if(!hierarchy){
    timing.gateAtUpdate=field<u32>(in.actor,0x254)?1u:0u;
    timing.comparedHierarchy=timing.paletteDifferent=0;
    const auto& h=schedule.hierarchy;
    // Read the current validated skeleton only. Never follow a previous pointer.
    if(h.serial&&h.epoch==pose.epoch&&h.actor==pose.actor&&h.weapon==pose.weapon&&
       h.context==pose.context&&h.skeleton==pose.skeleton&&h.thread==pose.thread&&
       schedule.mesh==(u32)field<void*>(in.actor,0x38)&&field<u32>(in.skeleton,0x14)==70){
     const u32* live=field<const u32*>(in.skeleton,0x10);
     if(live&&(u32)live==h.palette&&paletteHistory.newest==h.serial){
      const auto& e=paletteHistory.entries[(h.serial-1)%bf2oe_motion_palette::Capacity];
      timing.comparedHierarchy=h.serial;
      timing.paletteDifferent=e.differs(live);
     }
    }
   }
   if(!hierarchy)CompleteMovement(in,s.bridge.epoch,pose.serial);
   if(hierarchy){
    schedule.action.pass=0;
    lastParts.serial=0;
    if(ScheduleMatches(s,in)){
        schedule.action=s.actions;
        if(s.parts.pass==s.actions.pass&&s.parts.count>1){
         lastParts=s.parts;lastParts.serial=pose.serial;
         ScheduleParts(lastParts.hierarchy,palette,64,lastParts.count);
        }
    }
    PublishMovement(in,s.bridge.epoch,schedule.action.pass);
    schedule.mesh=(u32)field<void*>(in.actor,0x38);
    u32 hash=2166136261u;
    for(u32 i=0;i<70u*16u;++i)hash=(hash^palette[i])*16777619u;
    schedule.paletteHash=hash;
    paletteHistory.append(schedule,palette,(u32)scheduleDropped);
    const u32 bones[]={7,33,54};
    for(u32 k=0;k<3;++k)for(u32 i=0;i<16;++i)schedule.matrices[k][i]=palette[bones[k]*16+i];
   }
  }else _InterlockedIncrement(&scheduleDropped);
 }
 ScheduleLeave();
}
static void Matrix(volatile u32* dst,const PoseMatrix& p){for(u32 i=0;i<16;++i)dst[i]=((const u32*)p.a)[i];}
static PoseMatrix Read(void* pose,u32 slot){PoseMatrix p;for(u32 i=0;i<16;++i)p.a[i]=field<float>(pose,slot*72+i*4);return p;}
static bool RawSame(const PoseMatrix& a,const PoseMatrix& b){for(u32 i=0;i<16;++i)if(((const u32*)a.a)[i]!=((const u32*)b.a)[i])return false;return true;}
static bool Relative(const OwnedMotion::Input& in,PoseMatrix& camera,PoseMatrix& root,PoseMatrix& mesh,PoseMatrix& relative){
 if((in.proof&OwnedMotion::Required)!=OwnedMotion::Required)return false;
 camera=Read(in.pose,0);root=Read(in.pose,1);mesh=Read(in.pose,54);
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(mesh))return false;
 relative=PoseMul(PoseMul(mesh,root),PoseInv(camera));return PoseRigid(relative);
}
// The native-core candidate must be compared without P4's post-blend Root1
// interpolation. Keep the existing trace layout and shared writer boundaries.
static void Emit(Scope* s,u32 event,const OwnedMotion::Input& in,u32 flags=0,float delta=0,void* trigger=0,void* bundle=0,u32 caller=0){
 u32 next=MotionTrace.published+1;if(!next){next=1;++MotionTrace.wraps;}if(next>Capacity||MotionTrace.wraps)++MotionTrace.overwritten;
 volatile Row* r=&MotionTrace.rows[(next-1)&(Capacity-1)];r->sequence=0;_ReadWriteBarrier();
 // A valid scope always supplies the first four matrices.
 volatile u32* w=(volatile u32*)r;
 const bool fullPose=s&&s->valid;
 const u32 prefix=fullPose?32u:128u;
 for(u32 i=1;i<prefix;++i)w[i]=0;
 if(fullPose){
  if(!s->bridge.state.frame.open||!s->bridge.state.frame.valid)
   for(u32 i=0;i<16;++i)r->candidate[i]=0;
  if(!s->bridge.state.history.localValid)
   for(u32 i=0;i<16;++i)r->local[i]=0;
 }
 r->event=event;r->clockMs=clock_ms();r->threadId=in.thread;r->flags=flags;r->caller=caller;r->actor=(u32)in.actor;r->weapon=(u32)in.weapon;
 r->context=(u32)in.context;r->skeleton=(u32)in.skeleton;r->pose=(u32)in.pose;r->definition=(u32)in.definition;r->trigger=(u32)trigger;r->bundle=(u32)bundle;r->deltaBits=*(u32*)&delta;
 typedef int (__stdcall* Query)(long long*);long long q=0;
 if(!MotionTrace.qpfLow&&!MotionTrace.qpfHigh&&(*engine<Query*>(0x87f120))(&q)&&q>0){MotionTrace.qpfLow=(u32)q;MotionTrace.qpfHigh=(u32)((unsigned long long)q>>32);}
 if((MotionTrace.qpfLow||MotionTrace.qpfHigh)&&(*engine<Query*>(0x87f124))(&q)&&q>=0){r->qpcLow=(u32)q;r->qpcHigh=(u32)((unsigned long long)q>>32);r->flags|=2048;}
 if(s){OwnedMotion::Bridge& b=s->bridge;r->passId=s->pass;r->depth=s->hierarchyDepth;r->updateSerial=b.updateSerial;r->generation=b.state.generation;r->ownerEpoch=b.epoch;r->reason=b.state.lastReason;
  r->actorProxy=(u32)b.references.actor.proxy;r->weaponProxy=(u32)b.references.weapon.proxy;r->component=(u32)b.references.component;r->rootBorrow=s->borrow;
  const u32* t=(const u32*)&b.receivedTime;r->timeLow=t[0];r->timeHigh=t[1];if(b.receivedTimeKnown)r->flags|=1;
  if(s->valid){Matrix(r->camera,s->camera);Matrix(r->root,s->root);Matrix(r->mesh,s->mesh);Matrix(r->nativeRelative,s->relative);r->matrixMask|=15;}
  if(b.state.frame.open&&b.state.frame.valid){Matrix(r->candidate,b.state.frame.candidate.sample.pose);r->matrixMask|=16;r->velocityQuality=b.state.frame.candidate.quality;}
  if(b.state.history.localValid){Matrix(r->local,b.state.history.local.sample.pose);r->matrixMask|=32;r->localSerial=b.state.history.local.commitSerial;}
  if(event==10){r->reason=s->p1Decision;r->trigger=s->p1Phase;r->bundle=s->p1Ammo;r->deltaBits=s->p1PriorBorrow;
   r->caller=s->p1ActualActor;
   // These event-10 slots belonged to the retired diagnostic transition.
   r->timeLow=r->timeHigh=r->velocityQuality=0;
   r->matrixMask&=~48u;
  }
 }
 _ReadWriteBarrier();r->sequence=next;_ReadWriteBarrier();MotionTrace.published=next;
}
}
static void SightSwitch::observe(void* context,u32 message,u32 priority,Decision decision,
                                 void* trigger,void* bundle,void* instance){
 using namespace MotionDiagnostic;
 if(!scheduleActive||!context)return;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):nullptr;
 void* ac=weapon?field<void*>(weapon,0x1a4):nullptr;
 if(!ac||field<void*>(ac,4)!=context)return;
 if(!ScheduleEnter()){_InterlockedIncrement(&scheduleDropped);return;}
 if(scheduleActive){
  auto& e=schedule.lastSwitch;
  e={e.serial+1,clock_ms(),(u32)actor,(u32)weapon,(u32)context,message,priority,
     decision,(u32)trigger,(u32)bundle,(u32)instance};
 }
 ScheduleLeave();
}
static int MotionScheduleControl(u32 command,u32 address,u32 bytes){
 using namespace MotionDiagnostic;
 using bf2oe_motion_schedule::Snapshot;
 if(command==bf2oe_motion_schedule::End){_InterlockedExchange(&scheduleActive,0);return 1;}
 if(!BF2OEDebugHotkeysEnabled())return 0;
 // A previous writer can still read the unchanged prefix.
 if(command==bf2oe_motion_schedule::Read&&(!address||(bytes!=sizeof(Snapshot)&&
    bytes!=2728u&&bytes!=2684u)))return 0;
 if(!ScheduleEnter())return 0;
 if(command==bf2oe_motion_schedule::Begin){
  volatile u32* words=(volatile u32*)&schedule;
  for(u32 i=0;i<sizeof(schedule)/4;++i)words[i]=0;
  lastParts.serial=0;
  _InterlockedExchange(&markLoss,0);
  volatile u32* stageWords=(volatile u32*)&timing;
  for(u32 i=0;i<sizeof(timing)/4;++i)stageWords[i]=0;
  paletteHistory.count=paletteHistory.newest=0;
  ResetMovement();
  _InterlockedExchange(&scheduleDropped,0);scheduleStart=clock_ms();
  _InterlockedExchange(&scheduleActive,1);ScheduleLeave();return 1;
 }
 if(command==bf2oe_motion_schedule::ReadParts&&scheduleActive&&address&&bytes==sizeof(lastParts)&&lastParts.serial){
  const auto* words=(const u32*)&lastParts;
  volatile u32* out=(volatile u32*)address;
  for(u32 i=0;i<bytes/4;i++)out[i]=words[i];
  ScheduleLeave();return 1;
 }
 if(command==bf2oe_motion_schedule::ReadTiming&&scheduleActive&&address&&bytes==sizeof(timing)){
  const auto& u=schedule.update;
  void* actor=local_actor();
  if(!actor||!u.serial||(u32)actor!=u.actor||(u32)inspect_weapon(actor)!=u.weapon||
     (u32)field<void*>(actor,0x288)!=u.skeleton||field<u32>(actor,0x2b8)!=0){
   ScheduleLeave();return 0;
  }
  timing.markLoss=(u32)markLoss;
  timing.gateAtPresent=field<u32>(actor,0x254)?1u:0u;
  timing.update=u.serial;timing.hierarchy=schedule.hierarchy.serial;timing.dropped=(u32)scheduleDropped;
  const u32* words=(const u32*)&timing;
  volatile u32* out=(volatile u32*)address;
  for(u32 i=0;i<sizeof(timing)/4;++i)out[i]=words[i];
  ScheduleLeave();return 1;
 }
 if(command==bf2oe_motion_palette::ReadHistory&&scheduleActive&&address&&bytes==sizeof(paletteHistory)){
  // Same lock as the hierarchy producer. Reject a racing newer hierarchy on the reader side.
  const volatile u32* words=(const volatile u32*)&paletteHistory;
  volatile u32* out=(volatile u32*)address;
  for(u32 i=0;i<sizeof(paletteHistory)/4;++i)out[i]=words[i];
  ScheduleLeave();return 1;
 }
 if(command==bf2oe_motion_schedule::Read&&scheduleActive){
  void* actor=local_actor();
  const auto& h=schedule.hierarchy;
  const bool bound=actor&&(u32)actor==h.actor&&
   (u32)inspect_weapon(actor)==h.weapon&&(u32)field<void*>(actor,0x288)==h.skeleton&&
   field<u32>(actor,0x2b8)==0;
  schedule.dropped=(u32)scheduleDropped;
  const u32* words=(const u32*)&schedule;
  volatile u32* out=(volatile u32*)address;
  for(u32 i=0;i<bytes/4;++i)out[i]=words[i];
  if(!bound)((volatile Snapshot*)address)->mesh=0;
  ScheduleLeave();return 1;
 }
 ScheduleLeave();return 0;
}
extern "C" u32 __cdecl MotionContextBefore(void* context,float delta){
 using namespace MotionDiagnostic;MotionContextResumeAddress=image_base()+0x3f7396u;
 BoltFallbackContextBegin(context);
 DefaultSideIdleTick(context,delta);
 if(!Lock())return 0;u32 tid=Thread(),id=0;OwnedMotion::Input in=Input(tid,context);
 if((in.proof&OwnedMotion::Required)!=OwnedMotion::Required||in.context!=context){RejectTarget(Get(tid),context);Unlock();return 0;}
 Scope* s=Get(tid,0,true);
 if(s&&s->contextCalls.depth<Depth){
  u32 index=s->contextCalls.depth;
  id=InvocationCompletion::Enter(s->contextCalls);
  s->contexts[index]=OwnedMotion::BeforeContext(s->bridge,in,context,delta);
  if(scheduleActive)BeginMovement(in,s->bridge.epoch,s->contexts[index].entered&&index==0,delta);
  Emit(s,1,in,0,delta);
 }
 else if(s){OwnedMotion::Cancel(s->bridge,PostBlendMotion::Reentrant);++MotionTrace.invalid;}
 Unlock();return id;
}
extern "C" void __cdecl MotionContextAfter(void* context,u32 id){
 BoltFallbackContextEnd(context);
 EquipmentDeploySoundFinish(context);
 using namespace MotionDiagnostic;if(!id)return;u32 tid=Thread();Scope* pending=Find(tid);if(!pending||!InvocationCompletion::Returned(pending->contextCalls,id))return;
 if(!Lock())return;Scope* s=Get(tid,id);OwnedMotion::Input in=Input(tid,context);
 if(s&&InvocationCompletion::Top(s->contextCalls,id)){OwnedMotion::ContextToken token=s->contexts[s->contextCalls.depth-1];InvocationCompletion::Pop(s->contextCalls,id);bool ok=OwnedMotion::AfterContext(s->bridge,token,in);if(ok&&scheduleActive)ScheduleObserve(*s,in,false);Emit(s,2,in,ok?2:0,token.delta);}
 Unlock();
}
extern "C" u32 __cdecl MotionPlayBefore(void* context,void* trigger,void* bundle){
 using namespace MotionDiagnostic;if(!Lock())return 0;u32 tid=Thread(),id=0;OwnedMotion::Input in=Input(tid,context);
 if((in.proof&OwnedMotion::Required)!=OwnedMotion::Required||in.context!=context){RejectTarget(Get(tid),context);Unlock();return 0;}
 Scope* s=Get(tid,0,true);
 if(s&&s->playCalls.depth<Depth){PostBlendMotion::MotionFact unknown={0};if(OwnedMotion::Bind(s->bridge,in))unknown.sample=OwnedMotion::SampleNow(s->bridge,in,PoseIdentity());
  u32 index=s->playCalls.depth;id=InvocationCompletion::Enter(s->playCalls);s->plays[index]=PostBlendMotion::BeforeNativePlay(s->bridge.state,unknown);Emit(s,3,in,0,0,trigger,bundle);}
 else if(s){OwnedMotion::Cancel(s->bridge,PostBlendMotion::Reentrant);++MotionTrace.invalid;}Unlock();return id;
}
extern "C" void __cdecl MotionPlayAfter(void* context,void* result,u32 id){
 using namespace MotionDiagnostic;if(!id)return;u32 tid=Thread();Scope* pending=Find(tid);if(!pending||!InvocationCompletion::Returned(pending->playCalls,id))return;
 if(!Lock())return;Scope* s=Get(tid,id);OwnedMotion::Input in=Input(tid,context);
 if(s&&InvocationCompletion::Top(s->playCalls,id)){PostBlendMotion::EdgeToken token=s->plays[s->playCalls.depth-1];InvocationCompletion::Pop(s->playCalls,id);PostBlendMotion::Sample now=OwnedMotion::SampleNow(s->bridge,in,PoseIdentity());
  PostBlendMotion::AfterNativePlay(s->bridge.state,token,result!=0,now);Emit(s,4,in,result?4:0);}
 Unlock();
}
extern "C" void __cdecl MotionObserveEnter(void* skeleton,u32 caller,u32,u32){
 using namespace MotionDiagnostic;u32 tid=Thread();Scope* pending=Find(tid);bool entered=pending&&pending->skeleton==skeleton;
 if(scheduleActive)MarkHierarchy(skeleton,tid,Stage::Enter);
 bool priorReturned=entered&&!pending->hierarchyDepth;
 if(entered)_InterlockedIncrement((volatile long*)&pending->hierarchyDepth);
 if(!Lock())return;Scope* s=Get(tid);if(s&&priorReturned)CloseInvalidFrame(*s);OwnedMotion::Input in=Input(tid,0,skeleton);
 if((in.proof&OwnedMotion::Required)!=OwnedMotion::Required){RejectTarget(s,0,skeleton);if(entered)_InterlockedDecrement((volatile long*)&pending->hierarchyDepth);Unlock();return;}
 if(!s)s=Get(tid,0,true);
 if(s){if(!entered)_InterlockedIncrement((volatile long*)&s->hierarchyDepth);if(s->hierarchyDepth==1){s->actions.pass=0;s->pass=++MotionTrace.passes;if(!s->pass)s->pass=++MotionTrace.passes;s->valid=0;s->borrow=0;s->p1PriorBorrow=0;s->p1ActualActor=0;s->p1Decision=0;s->p1Phase=s->p1Ammo=0xffffffffu;s->skeleton=skeleton;s->pose=in.pose;s->definition=in.definition;}
  else {s->valid=0;OwnedMotion::Cancel(s->bridge,PostBlendMotion::Reentrant);}Emit(s,8,in,0,0,0,0,caller);}
 Unlock();
}
extern "C" void __cdecl MotionObserveBoundary(u32 event,void* skeleton,void* actor,void*,u32 borrowed){
 using namespace MotionDiagnostic;
 if(event==4){Scope* trace=Find(Thread());RootPoseBoundarySnapshot(skeleton,RootPoseBeforeRestore,trace?trace->pass:0,trace?trace->hierarchyDepth:0);}
 if(!Lock()){
  if(scheduleActive&&event==4)MarkHierarchy(skeleton,Thread(),Stage::Busy);
  return;
 }
 u32 tid=Thread();Scope* s=Get(tid);OwnedMotion::Input in=Input(tid,0,skeleton);
 if(scheduleActive){
  if(event==2)MarkHierarchy(skeleton,tid,Stage::Local);
  if(event==4)MarkHierarchy(skeleton,tid,
    !s||s->skeleton!=skeleton?Stage::ScopeMissing:s->hierarchyDepth!=1?Stage::WrongDepth:
    (in.proof&OwnedMotion::Required)!=OwnedMotion::Required?Stage::InvalidInput:Stage::Returned);
 }
 if(s&&s->hierarchyDepth==1&&s->skeleton==skeleton&&in.actor==actor){
  if(event==2){s->p1ActualActor=(u32)actor;s->valid=Relative(in,s->camera,s->root,s->mesh,s->relative)&&OwnedMotion::PostBlend(s->bridge,in,s->relative,s->pass);
   if(!s->valid){OwnedMotion::Cancel(s->bridge,PostBlendMotion::OwnerInvalid);s->p1Decision=11;Emit(s,10,in);}Emit(s,5,in);}
  if(scheduleActive&&(in.proof&OwnedMotion::Required)==OwnedMotion::Required&&s->pose==in.pose&&s->definition==in.definition){
   auto& a=s->actions;
   if(event==2){
    s->actionActor=(u32)in.actor;
    s->actionWeapon=(u32)in.weapon;
    s->actionContext=(u32)in.context;
    s->actionEpoch=s->bridge.epoch;
    a.pass=s->pass;
    a.stages=ScheduleLocalPose(in,a.before)?1u:0u;
    ScheduleActions(a,in);
    auto& parts=s->parts;
    parts.pass=0;
    void *zoom=nullptr,*selected=nullptr,*renderer=nullptr;
    if(SideZoomLodDisplayedOwner(in.actor,zoom,selected,renderer)&&selected==in.weapon&&renderer&&
       ads_sight_renderer&&field<void*>(renderer,0)==(const u8*)ads_sight_renderer+0x21b350){
     parts.count=field<u32>(renderer,0x1dc);
     parts.lod=field<u32>(renderer,0x290);
     if(parts.count>1&&parts.count<=16&&parts.lod<8){
      parts.pass=a.pass;parts.borrowed=parts.after.valid=0;
      ScheduleParts(parts.before,in.pose,72,parts.count);
     }
    }
    a.sightEntry=a.reloadInstance?root_reload.sightEntry:0;
    a.sightStatus=0;
    a.sightBound=ads_sight_lookup!=nullptr;
    const auto& accept=NativeRootAcceptanceDebug;
    a.reloadAcceptance=accept.actor==(u32)in.actor&&accept.weapon==(u32)in.weapon&&
        accept.ammo==(u32)reload_ammo(in.weapon)&&a.ammoState>=3&&a.ammoState<=6?
        accept.reason:~0u;
    const auto& rd=NativeRootEligibilityDebug;
    const auto& sd=DefaultSideEligibilityDebug;
    const bool current=rd.weapon==(u32)in.weapon&&rd.actor==(u32)in.actor&&
        (!rd.context||rd.context==(u32)in.context);
    a.reloadEligibility=current?rd.reason:~0u;
    if(current&&rd.reason==5&&rd.bundle&&!rd.animation)a.reloadEligibility=AdsPoseReference::pending==in.context?8:7;
    a.referenceSource=current&&!rd.reason&&root_cache.valid&&root_cache.context==in.context&&
        root_cache.weapon==in.weapon&&root_cache.actor==in.actor?AdsPoseReference::source:0;
    a.sideEligibility=sd.weapon==(u32)in.weapon&&(!sd.actor||sd.actor==(u32)in.actor)&&
        (!sd.context||sd.context==(u32)in.context)&&!(sd.sequence&1)?sd.stage:~0u;
   }
   if(event==3&&ScheduleMatches(*s,in)){
    if(ScheduleLocalPose(in,a.after))a.stages|=2u;
    if(s->parts.pass==a.pass){
     ScheduleParts(s->parts.after,in.pose,72,s->parts.count);
     if(root_temporary.active&&root_temporary.pose==in.pose)s->parts.borrowed=root_temporary.partMask;
    }
    if(a.reloadInstance&&a.reloadInstance==(u32)root_reload.instance&&root_reload.actor==in.actor&&
       root_reload.weapon==in.weapon&&root_reload.context==in.context)a.sightStatus=root_reload.sightStatus;
    const auto& bolt=bolt_fallback_receipt;
    if(!a.reloadInstance&&bolt.valid&&bolt.sightSerial&&bolt.sightSerial==display_scope.serial&&
       bolt.actor==in.actor&&bolt.weapon==in.weapon&&bolt.context==in.context){
     a.sightEntry=bolt.sightEntry;a.sightStatus=bolt.sightStatus;
    }else if(!a.reloadInstance&&bolt_aim.valid&&bolt_aim.carrying&&bolt_aim.sightSerial&&
             bolt_aim.sightSerial==display_scope.serial&&bolt_aim.actor==in.actor&&
             bolt_aim.weapon==in.weapon&&bolt_aim.context==in.context){
     a.sightEntry=bolt_aim.sightEntry;a.sightStatus=bolt_aim.sightStatus;
    }
   }
  }
  if(event==3&&s->bridge.state.frame.open){
   s->borrow=borrowed&&root_temporary.skeleton==skeleton&&root_temporary.pose==s->pose&&root_temporary.thread==tid;
   if(s->borrow)PostBlendMotion::NoteRootWrite(s->bridge.state,s->pass);
   s->borrow=root_temporary.active&&root_temporary.skeleton==skeleton&&root_temporary.pose==s->pose&&root_temporary.thread==tid;
   RootPoseBoundarySnapshot(skeleton,RootPoseAfterWriters,s->pass,s->hierarchyDepth);
   if(s->borrow)PostBlendMotion::NoteRootWrite(s->bridge.state,s->pass);
   PoseMatrix c,r,m,g;if(s->valid&&Relative(in,c,r,m,g))PostBlendMotion::ObserveCandidate(s->bridge.state,s->pass,g);
   else {s->valid=0;PostBlendMotion::Invalidate(s->bridge.state,PostBlendMotion::InvalidPose);}Emit(s,6,in);Emit(s,10,in);}
 }else if(s&&s->hierarchyDepth&&s->skeleton==skeleton&&event!=4){s->valid=0;OwnedMotion::Cancel(s->bridge,PostBlendMotion::OwnerChanged);s->p1ActualActor=(u32)actor;s->p1Decision=12;Emit(s,10,in);}
 if(s&&event==4){
  if(scheduleActive&&s->hierarchyDepth==1&&s->skeleton==skeleton)ScheduleObserve(*s,in,true);
  Emit(s,9,in);
 }Unlock();
}
extern "C" void __cdecl MotionObserveLeave(void* skeleton,u32,u32){
 using namespace MotionDiagnostic;u32 tid=Thread();Scope* pending=Find(tid);
 if(!pending||pending->skeleton!=skeleton||!pending->hierarchyDepth){return;}
 if(!Lock()){_InterlockedDecrement((volatile long*)&pending->hierarchyDepth);return;}
 Scope* s=Get(tid);OwnedMotion::Input in=Input(tid,0,skeleton);
 if(s&&s->hierarchyDepth&&s->skeleton==skeleton){
  if(s->hierarchyDepth==1&&s->bridge.state.frame.open){PoseMatrix c,r,m,g;bool restored=in.pose==s->pose&&in.definition==s->definition&&Relative(in,c,r,m,g)&&RawSame(s->camera,c)&&RawSame(s->root,r)&&RawSame(s->mesh,m);
   if(s->bridge.state.frame.valid&&(!s->valid||!restored))PostBlendMotion::Invalidate(s->bridge.state,!s->valid?PostBlendMotion::Reentrant:PostBlendMotion::RestoreFailed);
   bool committed=OwnedMotion::LocalFinished(s->bridge,in,s->relative,s->pass,true,restored);
   // Event 7 retains the legacy completed classification bit.
   Emit(s,7,in,(restored?8:0)|(committed?16:0)|128);}
  _InterlockedDecrement((volatile long*)&s->hierarchyDepth);s->valid=0;
 }Unlock();
}
extern "C" __declspec(naked) void MotionContextOriginal(){__asm {
 push ebp
 mov ebp,esp
 sub esp,30h
 push dword ptr [MotionContextResumeAddress]
 ret
}}
extern "C" __declspec(naked) void MotionContextHook(){
 __asm {
  push ebp
  mov ebp,esp
  push ecx
  push 0
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  fninit
  mov eax,[ebp+8]
  push dword ptr [eax+12]
  push dword ptr [ebp+24]
  call MotionContextBefore
  add esp,8
  mov edx,[ebp+8]
  mov [edx-8],eax
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  push dword ptr [ebp+12]
  push dword ptr [ebp+8]
  call MotionContextOriginal
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  fninit
  mov eax,[ebp+8]
  push dword ptr [eax-8]
  push dword ptr [eax-4]
  call MotionContextAfter
  add esp,8
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  mov esp,ebp
  pop ebp
  ret 8
 }
}
