#pragma once
// Universal display-only holster. No authored Trigger/Play selection.
// Generic defaults: 600 ms, lower 65 cm, retreat 28 cm, pitch up 20 degrees,
// ADS-line left roll 20 degrees and separate screen-origin CCW roll 13 degrees.
// Settings are captured on admission; native deploy/reload stays untouched.
#include "GenericHolsterPose.h"
#include "PresentationClock.h"
#include "ActionInertia.h"
#include "GenericHolsterFireIdle.h"
static bool GenericHolsterCaptureLine(void* weapon,void* context,bool departingSide,PoseMatrix& localLine);
static bool GestureOwnsPresentation();
static bool GenericHolsterEnabled(){return RuntimeConfig.genericHolsterEnabled!=0;}
// GenericFireArm is the native hand-equipment layout (also grenades/tools),
// not a projectile/weapon-number capability. Validate it BEFORE component reads.
static void* GenericHolsterEquipmentContext(void* equipment){
 if(!equipment)return 0;
 void* vt=field<void*>(equipment,0);if(!vt||!field<void*>(vt,0xc))return 0;
 typedef void* (__thiscall* Query)(void*,u32);
 if(method<Query>(equipment,0xc)(equipment,*engine<u32*>(0x91c3dc))!=(u8*)equipment+0x170)return 0;
 if(!field<u8>(equipment,0x1cc))return 0;
 // Reuse the audited movement-presentation context path, including thrown
 // equipment. This does not grant any ADS or weapon-specific capability.
 return SlideP1::animationContextFromComponent(field<void*>(equipment,0x1a4));
}
struct GenericHolsterScene {volatile u32 sequence;void *actor,*weapon,*context,*component,*kit,*skeleton,*pose,*defs;u32 actorId,weaponId,thread,at;};
static GenericHolsterScene generic_holster_scene={0};
struct GenericHolsterState {ActionBareOwner owner;void *actor,*weapon,*context,*component,*kit,*skeleton,*pose,*defs;u32 stage,thread,began,duration,draws,lastDraw,failed;float from,lastPhase,carryRate,carryMs;PoseMatrix localLine;GenericHolsterParams settings;PresentationTime::State visualClock;};
static GenericHolsterState generic_holster={0};
struct GenericHolsterTrace {volatile u32 admissions,reason,starts,cancels,draws,failed,ready,actor,weapon,skeleton,stage,phaseBits;};
extern "C" GenericHolsterTrace GenericHolsterDebug={0};
static void GenericHolsterClear(){ActionBareClear(generic_holster.owner);generic_holster.stage=0;GenericHolsterDebug.stage=0;generic_holster.actor=generic_holster.weapon=generic_holster.context=0;}
static bool GenericHolsterLive(){
 GenericHolsterState& g=generic_holster;
 if(!g.stage||g.thread!=__readfsdword(0x24))return false;
 if(!GenericHolsterEnabled()){GenericHolsterClear();return false;}
 return ActionBareLive(g.owner,g.actor,g.weapon)&&g.actor==local_actor()&&inspect_weapon(g.actor)==g.weapon&&LocalInfantryAccess::aliveAndControlled(g.actor)&&GenericHolsterEquipmentContext(g.weapon)==g.context&&
  !field<void*>(g.actor,0x1f4)&&field<void*>(g.actor,0x1f0)==g.kit&&field<void*>(g.weapon,0x1a4)==g.component&&field<u32>(g.actor,0x2b8)==0&&field<void*>(g.actor,0x288)==g.skeleton&&RootSkeletonProfile(g.skeleton)&&
  field<void*>(g.skeleton,4)==g.pose&&field<void*>(g.skeleton,8)==g.defs&&SlideP1::state.mode!=SlideP1::Active&&!GestureOwnsPresentation();
}
static bool GenericHolsterDisplayOwns(void* actor,void* weapon){return actor==generic_holster.actor&&weapon==generic_holster.weapon&&GenericHolsterLive();}
static void GenericHolsterObserve(void* skeleton,void* actor,u32 caller){
 if(!GenericHolsterEnabled()||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
  !actor||actor!=local_actor()||field<void*>(actor,0x1f4)||field<u32>(actor,0x2b8)||!LocalInfantryAccess::aliveAndControlled(actor)||field<void*>(actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton)||GestureOwnsPresentation())return;
 void* w=inspect_weapon(actor);void* context=GenericHolsterEquipmentContext(w);
 if(!context)return;void* ac=field<void*>(w,0x1a4);
 u8* pose=field<u8*>(skeleton,4);PoseMatrix camera,root;
 for(u32 j=0;j<16;j++){camera.a[j]=field<float>(pose,j*4);root.a[j]=field<float>(pose,72+j*4);}if(!PoseRigid(camera)||!PoseRigid(root))return;
 GenericHolsterScene& s=generic_holster_scene;++s.sequence;s.actor=actor;s.weapon=w;s.component=ac;s.kit=field<void*>(actor,0x1f0);s.context=context;s.skeleton=skeleton;s.pose=pose;s.defs=field<void*>(skeleton,8);s.actorId=field<u32>(actor,0x10);s.weaponId=field<u32>(w,0x10);s.at=clock_ms();s.thread=__readfsdword(0x24);++s.sequence;
}
static bool GenericHolsterAdmit(void* actor,void* weapon,void* context){
 ++GenericHolsterDebug.admissions;GenericHolsterDebug.actor=(u32)actor;GenericHolsterDebug.weapon=(u32)weapon;GenericHolsterDebug.reason=1;GenericHolsterScene& s=generic_holster_scene;u32 serial=s.sequence;if(!GenericHolsterEnabled()||!actor||!weapon)return false;
 if((serial&1)||!serial||s.thread!=__readfsdword(0x24)||clock_ms()-s.at>200)return false;
 GenericHolsterDebug.reason=2;
 if(!context||s.actor!=actor||s.weapon!=weapon||actor!=local_actor()||inspect_weapon(actor)!=weapon||GenericHolsterEquipmentContext(weapon)!=context||s.context!=context||field<void*>(actor,0x1f4)||field<u32>(actor,0x2b8)||s.component!=field<void*>(weapon,0x1a4)||s.kit!=field<void*>(actor,0x1f0)||!LocalInfantryAccess::aliveAndControlled(actor)||
  field<u32>(actor,0x10)!=s.actorId||field<u32>(weapon,0x10)!=s.weaponId||!field<u8>(weapon,0x1cc)||field<void*>(actor,0x288)!=s.skeleton||!RootSkeletonProfile(s.skeleton)||
  field<void*>(s.skeleton,4)!=s.pose||field<void*>(s.skeleton,8)!=s.defs)return false;
 GenericHolsterDebug.reason=3;
 // Reload/deploy keep evaluating natively. We only transform the current
 // rendered hierarchy, never stop their instances or synthesize completion.
 if(SlideP1::state.mode==SlideP1::Active||GestureOwnsPresentation()||serial!=s.sequence)return false;
 return true;
}
static GenericHolsterParams GenericHolsterReadParams(){
 return GenericHolsterMakeParams(RuntimeConfig.genericHolsterDurationMs,(int)RuntimeConfig.genericHolsterPitchMilliDegrees,(int)RuntimeConfig.genericHolsterAdsRollMilliDegrees,(int)RuntimeConfig.genericHolsterScreenRollMilliDegrees,RuntimeConfig.genericHolsterLoweringMm,RuntimeConfig.genericHolsterRetreatMm,RuntimeConfig.genericHolsterRotationLeadPercent,RuntimeConfig.genericHolsterLoweringExponent,RuntimeConfig.genericHolsterRetreatExponent);
}
// The weapon and its deployment remain native. Only the scalar amount of
// our camera-relative holster offset has a velocity to carry on reversal.
static float GenericHolsterPhase(const GenericHolsterState& g,float age,float* rate=nullptr){
 const float u=age/(float)g.duration,t=GenericHolsterEase(u);
 float phase=g.stage==1?g.from+(1-g.from)*t:g.from*(1-t);
 if(rate){
  const float d=(u>0&&u<1)?u*(1-u):0;
  *rate=(g.stage==1?1-g.from:-g.from)*30*d*d/(float)g.duration;
 }
 if(age<g.carryMs){
  FinitePose::Vec3 residual,velocity;
  FinitePose::Quintic({0,0,0},{g.carryRate,0,0},g.carryMs,age/g.carryMs,residual,velocity);
  phase+=residual.x;
  if(rate)*rate+=velocity.x;
 }
 return phase;
}
static float GenericHolsterOutgoing(const GenericHolsterState& g,u32 now){
 if(g.failed||now-g.lastDraw>100)return 0;
 // Back-to-back requests can precede the next hierarchy. Do not advance
 // the velocity or its freshness without a successful draw.
 if(!g.draws)return g.carryRate;
 float rate=0;GenericHolsterPhase(g,g.visualClock.elapsed,&rate);
 return rate;
}
static void GenericHolsterSetCarry(GenericHolsterState& g,float rate){
 g.carryMs=0;g.carryRate=0;
 if(!rate)return;
 const float span=ActionInertia::coastMs(g.from,rate,(float)g.duration);
 if(span>0){g.carryMs=span;g.carryRate=rate;}
}
static bool GenericHolsterBegin(void* actor,void* weapon,void* context,bool departingSide=false){
 if(!GenericHolsterAdmit(actor,weapon,context))return false;
 const bool continuing=generic_holster.actor==actor&&generic_holster.weapon==weapon&&
   generic_holster.context==context&&GenericHolsterLive();
 PoseMatrix localLine;
 if(continuing)localLine=generic_holster.localLine;
 else if(!GenericHolsterCaptureLine(weapon,context,departingSide,localLine)){
  // Without a proven optical resource, use the observed rigid 1P
  // camera frame transported into mesh-local space, not a fabricated ADS pose.
  // Admission already proves this exact actor/equipment/context/pose binding.
  u8* pose=(u8*)generic_holster_scene.pose;PoseMatrix camera,root,gun;
  for(u32 j=0;j<16;j++){camera.a[j]=field<float>(pose,j*4);root.a[j]=field<float>(pose,72+j*4);gun.a[j]=field<float>(pose,54*72+j*4);}
  if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(gun)){GenericHolsterDebug.reason=4;return false;}
  localLine=PoseMul(camera,PoseInv(PoseMul(gun,root)));
  if(!PoseRigid(localLine)){GenericHolsterDebug.reason=4;return false;}
 }
 const float from=continuing?generic_holster.lastPhase:0;
 const float rate=continuing?GenericHolsterOutgoing(generic_holster,clock_ms()):0;
 const u32 priorDraw=continuing?generic_holster.lastDraw:0;
 GenericHolsterParams settings=continuing?generic_holster.settings:GenericHolsterReadParams();
 GenericHolsterClear();ActionBareOwner owner={0};if(!ActionBareCapture(owner,actor,weapon))return false;
 GenericHolsterState& g=generic_holster;GenericHolsterScene& s=generic_holster_scene;g.owner=owner;g.localLine=localLine;g.settings=settings;g.actor=actor;g.weapon=weapon;g.context=context;g.component=s.component;g.kit=s.kit;g.skeleton=s.skeleton;g.pose=s.pose;g.defs=s.defs;
 g.thread=__readfsdword(0x24);g.began=clock_ms();PresentationTime::Begin(g.visualClock,g.began);g.duration=GenericHolsterRemainingMs(1-from,g.settings);g.draws=g.failed=0;g.lastDraw=priorDraw;g.from=g.lastPhase=from;GenericHolsterSetCarry(g,rate);g.stage=1;GenericHolsterDebug.stage=1;
 ++GenericHolsterDebug.starts;GenericHolsterDebug.reason=0;GenericHolsterDebug.actor=(u32)actor;GenericHolsterDebug.weapon=(u32)weapon;GenericHolsterDebug.skeleton=(u32)g.skeleton;return true;
}
static void GenericHolsterCancel(){
 GenericHolsterState& g=generic_holster;if(!g.stage)return;
 if(!GenericHolsterLive()||(!g.draws&&g.from==0)){GenericHolsterClear();return;}
 if(g.stage==2)return;
 const u32 now=clock_ms();const float rate=GenericHolsterOutgoing(g,now);
 g.from=g.lastPhase;g.began=now;PresentationTime::Begin(g.visualClock,g.began);g.duration=GenericHolsterRemainingMs(g.from,g.settings);GenericHolsterSetCarry(g,rate);g.stage=2;GenericHolsterDebug.stage=2;g.failed=0;++GenericHolsterDebug.cancels;
}
static bool GenericHolsterReady(){return GenericHolsterLive()&&generic_holster.stage==1&&generic_holster.draws&&generic_holster.lastPhase>=.99999f;}
static bool GenericHolsterLost(){
 GenericHolsterState& g=generic_holster;
 return !GenericHolsterLive()||g.stage!=1||g.failed||(!g.draws&&clock_ms()-g.began>50)||clock_ms()-g.began>GenericHolsterWatchdogMs(g.duration);
}
static bool GenericHolsterTransform(void* skeleton,void* actor,PoseMatrix& relative,float& phase){
 if(!GenericHolsterDisplayOwns(actor,inspect_weapon(actor))||generic_holster.skeleton!=skeleton)return false;
 GenericHolsterState& g=generic_holster;phase=GenericHolsterPhase(g,PresentationTime::Elapsed(g.visualClock,clock_ms(),display_scope.serial,DisplayPoseCanEvaluate()));
 PoseMatrix gun;for(u32 j=0;j<16;j++)gun.a[j]=field<float>(g.pose,54*72+j*4);
 if(!PoseRigid(gun))return false;
 // relative already contains any SIDE display delta. Transport the optical
 // line with that exact root, so both transforms affect one rigid hierarchy.
 PoseMatrix line=PoseMul(PoseMul(g.localLine,gun),relative);
 return GenericHolsterPose(relative,line,phase,g.settings);
}
static void GenericHolsterDrawResult(bool success,float phase){
 GenericHolsterState& g=generic_holster;if(!g.stage||g.thread!=__readfsdword(0x24))return;
 g.failed=success?0:1;GenericHolsterDebug.stage=g.stage;GenericHolsterDebug.phaseBits=*(u32*)&phase;
 if(!success){++GenericHolsterDebug.failed;return;}
 ++g.draws;g.lastDraw=clock_ms();g.lastPhase=phase;++GenericHolsterDebug.draws;if(g.stage==1&&phase>=.99999f)++GenericHolsterDebug.ready;
 if(g.stage==2&&phase<=.00001f)GenericHolsterClear();
}
