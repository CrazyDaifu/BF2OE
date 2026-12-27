#pragma once
#include "PresentationClock.h"
#include "GestureResourceBindings.h"
#include "GestureSourceBasis.h"
// Isolated left-arm visual probe. No command/AI/ammo/weapon dispatch writes.
// The shared borrow scope also serves Vault. Only the gesture feature uses the saved switch.
#define RadialGestureMode ((RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion)?1u:0u)
static bool GestureEnabled(){return RadialGestureMode==1&&RuntimeConfig.radialGestureEnabled==1;}
extern "C" volatile u32 RadialGestureVariant=1;
struct GestureStats {
 u32 magic,abi;volatile u32 events,starts,applied,restored,ignored,cancelled,reason,
 player,actor,weapon,skeleton,sourceSkeleton,pose,sourcePose,definition,bones,
 frameBits,alphaBits,protectedBefore,protectedAfter,leftBefore,leftRestored,
 resourceAttempts,resourceReady,resourceReason,variant,depth,nested,contended,restoreFailed;
};
extern "C" GestureStats RadialGestureDebug={0x31534752,1};
struct GestureString {u32 word[7];};
#include "GestureBafSource.h"
#include "GestureDynamicArchive.h"
#include "GestureParameters.h"
struct GestureSession {
 ActionBareOwner owner;
 GestureClip *clip,*queued;
 GestureParameters params,nextParams;
 u32 command,queuedCommand,lastCommand;
 bool bridging,hasOutput,walking;
 void *player,*actor,*weapon,*ammo,*context,*skeleton,*definition,*source;
 u32 eventAt,pendingMs,started,lastStart,variant,lastHeldAt,lastOutputAt;
 bool active,playing;
 PresentationTime::State visualClock;
};
static GestureSession gesture_session={0};
static constexpr u32 GestureDurationMs=1000,GesturePendingMs=250,GestureSprintPendingMs=500,GestureGaitGraceMs=160;
struct GestureBorrow {volatile long active;u32 thread;void* skeleton;void* pose;void* definition;u32 bones,protectedHash,leftHash,leftBones;bool vaultRoot;PoseMatrix originalRoot;float original[26][16];};
static GestureBorrow gesture_borrow={0};
static volatile long gesture_scope_lock=0;static u32 gesture_scope_thread=0,gesture_scope_depth=0,gesture_scope_serial=0;static void* gesture_scope_skeleton=0;
static u32 GestureThread(){typedef u32 (__stdcall* Fn)();return (*engine<Fn*>(0x87f104))();}
static u32 GestureHash(const u8* p,u32 n){return RootBytesHash(p,n);}
static u32 GestureProtectedHash(const u8* p){u32 h=2166136261u;for(u32 bone=0;bone<70;bone++)if(bone<2||bone>27)for(u32 j=0;j<72;j++)h=(h^p[bone*72+j])*16777619u;return h;}
static void GestureCancel(u32 why){
 if(gesture_session.active)++RadialGestureDebug.cancelled;
 // A real interruption releases the duplicate gate. Natural completion
 // retains the short tail for repeated callbacks from the same command.
 if(why)gesture_session.lastCommand=0;
 gesture_session.active=gesture_session.playing=false;
 gesture_session.hasOutput=gesture_session.bridging=false;
 gesture_session.clip=gesture_session.queued=nullptr;gesture_session.queuedCommand=0;
 ActionBareClear(gesture_session.owner);RadialGestureDebug.reason=why;
}
static bool GestureHasStarted(){
 return gesture_session.active&&gesture_session.playing&&GestureEnabled()&&clock_ms()-gesture_session.started<GestureDurationMs;
}
static bool GestureDenseSample(u32 bone,u32 frame,PoseMatrix* out){
 return gesture_session.clip&&gesture_session.clip->GestureBafSample(bone,frame,out);
}
#include "GestureMotion.h"
static bool GestureOverlap(void* a,u32 an,void* b,u32 bn){u32 x=(u32)a,y=(u32)b;return x<=y?y-x<an:x-y<bn;}
// Gesture tracks address fixed bone slots, not global registration IDs.
// Callers accepting short wrists must keep native locals or retarget
// the authored arm before publishing.
static bool GestureSkeletonProfile(void* skeleton,bool allowDirectHands=false){
 return RootSkeletonProfile(skeleton,allowDirectHands);
}
static bool GestureLocalSkeletonProfile(void* actor,void* skeleton,bool observe,bool allowDirectHands=false,void** sourceOut=nullptr){
 if(!actor||!skeleton||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||!GestureSkeletonProfile(skeleton,allowDirectHands))return false;
 void* templ=field<void*>(actor,0x164);void* source=templ?field<void*>(templ,0x2e0):0;
 void* pose=field<void*>(skeleton,4);void* palette=field<void*>(skeleton,0x10);void* defs=field<void*>(skeleton,8);
 // Bind the exact native per-actor clone path (X206): separate instance/local
 // and hierarchy allocations, borrowed read-only definition. No template write.
 if(!source||source==skeleton||!pose||!palette||pose==field<void*>(source,4)||palette==field<void*>(source,0x10)||defs!=field<void*>(source,8)||field<u32>(source,0x14)!=70)return false;
 void* sourceLocal=field<void*>(source,4);void* sourceWorld=field<void*>(source,0x10);
 if(!sourceLocal||!sourceWorld||GestureOverlap(pose,70*72,palette,70*64)||GestureOverlap(pose,70*72,sourceLocal,70*72)||GestureOverlap(pose,70*72,sourceWorld,70*64)||GestureOverlap(palette,70*64,sourceLocal,70*72)||GestureOverlap(palette,70*64,sourceWorld,70*64)||GestureOverlap(pose,70*72,defs,70*36)||GestureOverlap(palette,70*64,defs,70*36))return false;
 // Global name IDs are checked for uniqueness by GestureSkeletonProfile.
 if(sourceOut)*sourceOut=source;
 if(observe){
  RadialGestureDebug.skeleton=(u32)skeleton;RadialGestureDebug.sourceSkeleton=(u32)source;
  RadialGestureDebug.pose=(u32)pose;RadialGestureDebug.sourcePose=(u32)sourceLocal;RadialGestureDebug.definition=(u32)defs;RadialGestureDebug.bones=field<u32>(skeleton,0x14);
 }
 return true;
}
static bool GestureOwnerProfile(void* actor,void* weapon,void* skeleton,bool observe=true,bool allowDirectHands=false,
                                void** sourceOut=nullptr){
 return actor&&skeleton&&weapon&&field<u8>(weapon,0x1cc)&&GestureLocalSkeletonProfile(actor,skeleton,observe,allowDirectHands,sourceOut);
}
static bool GestureSameMessage(const volatile char* s,const char* wanted){for(u32 i=0;i<64;i++){if(s[i]!=wanted[i])return false;if(!wanted[i])return true;}return false;}
static u32 GestureMessageAsset(const RadialFollowRow* row){
 if(!row||!row->stringValid||row->channel!=0)return 0;
 if(row->kind==4){
  if(row->number==6&&GestureSameMessage(row->message,"medic"))return 9;
  if(row->number==17&&GestureSameMessage(row->message,"need_ammo"))return 11;
  return 0;
 }
 // The primary command-entry stream is an intention receipt, not server acceptance.
 if(row->kind==5)return row->number==1&&GestureSameMessage(row->message,"spotted")?4:0;
 if(row->kind!=2)return 0;
 if(row->number==10&&GestureSameMessage(row->message,"PLAYER_TACTICS_followme"))return 1;
 if(row->number==17&&GestureSameMessage(row->message,"roger_that"))return 2;
 if(row->number==17&&GestureSameMessage(row->message,"PLAYER_CONFIRM_thankyou"))return 3;
 if(row->number==1&&GestureSameMessage(row->message,"spotted"))return 4;
 if(row->number==10&&GestureSameMessage(row->message,"PLAYER_TACTICS_gogogo"))return 5;
 if(row->number==17&&GestureSameMessage(row->message,"negative"))return 6;
 if(row->number==17&&GestureSameMessage(row->message,"backup"))return 7;
 if(row->number==7&&GestureSameMessage(row->message,"req_pickup"))return 8;
 if(row->number==17&&GestureSameMessage(row->message,"PLAYER_CONFIRM_sorry"))return 10;
 return 0;
}
#include "GesturePlayback.h"
static bool GestureEquipment(void* weapon){
 if(!weapon)return false;void* ac=field<void*>(weapon,0x1a4);if(!ac||(field<void*>(ac,0)!=engine<void*>(0x8f6ca0)&&field<void*>(ac,0)!=engine<void*>(0x8f6ef8))||!field<void*>(ac,4))return false;
 void* ammo=field<void*>(weapon,0x194);if(ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5420)&&(field<u32>(ammo,0x3c)>1||field<void*>(ammo,-4)!=weapon))return false;return true;
}
// Mirror the established playing_message(context,4) playback test, adding
// only SECONDARY SwitchTrigger mask16. No guessed delay and no clock writes.
static bool GestureAimTransitionActive(void* context){
 void* head=field<void*>(context,0x60);if(!head||field<u32>(context,0x64)>256)return false;
 void* node=field<void*>(head,0);
 for(u32 count=0;node&&node!=head&&count<256;count++,node=field<void*>(node,0)){
  void* instance=field<void*>(node,8);if(!instance)continue;
  void* trigger=field<void*>(instance,0xc);
  if(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941610))continue;
  u32 mask=field<u32>(trigger,0x30);if(mask!=4&&mask!=16)continue;
  void* bundle=field<void*>(instance,8);if(!bundle)continue;
  const float elapsed=field<float>(instance,0x10),length=field<float>(bundle,0x1c);
  if(elapsed>=0&&length>0&&field<float>(instance,0x20)>0&&field<float>(instance,0x24)>0&&
     (field<float>(instance,0x28)>0||(elapsed<length&&field<u8>(instance,0x34))))return true;
 }
 return false;
}
// Visual eligibility only: never consume, rewrite or postpone the command.
// Read the native ADS state/aim transitions and the exact live synthetic
// side owner. Do not advance any presentation clock while observing it.
static bool GestureAimBlocked(void* actor,void* weapon){
 if(!actor||!weapon||actor!=local_actor()||inspect_weapon(actor)!=weapon)return true;
 void* ac=field<void*>(weapon,0x1a4);void* context=ac?field<void*>(ac,4):0;
 if(!context)return true;
 void* zoom=field<void*>(weapon,0x18c);
 if(zoom&&(field<void*>(zoom,0)!=engine<void*>(0x8f58f8)||field<void*>(zoom,-4)!=weapon||field<u32>(zoom,0xc)!=0))return true;
 // SECONDARY bit16 alone is remembered aim mode, not a visible side pose.
 if((field<u32>(context,8)&4u)||GestureAimTransitionActive(context))return true;
 if(default_side.actor==actor&&default_side.weapon==weapon&&default_side.contract.context==context&&DefaultSideLive()){
  // Remembered SIDE can survive fully returned HIP. Only nonzero pose
  // coordinates count here; accepted ADS/entry edges are covered above.
  if(default_side.owns&&(default_side.motion.phase>0||default_side.motion.lowering>0||default_side.motion.offset>0))return true;
  if(slide_side.actor==actor&&slide_side.weapon==weapon&&slide_side.context==context&&SlideSideDefaultOwns()&&(slide_side.active||slide_side.motion.phase>0))return true;
  const DefaultSidePassState& pass=default_side_pass;
  if(pass.latched&&!pass.failed&&pass.generation==default_side.generation&&pass.thread==GestureThread()&&pass.context==context&&pass.skeleton&&pass.pose&&
     pass.skeleton==field<void*>(actor,0x288)&&pass.pose==field<void*>(pass.skeleton,4)&&
     (pass.depth||(pass.bound&&DisplayPoseCanEvaluate()&&display_scope.skeleton==pass.skeleton&&pass.serial==display_scope.serial))&&
     pass.owns&&(pass.phase>0||pass.lowering>0||pass.offset>0))return true;
 }
 return false;
}
static float GestureEase(float t){float v=t*t*t*(10+t*(-15+6*t));return v<0?0:v>1?1:v;}
#include "GestureEdges.h"
#include "ArmRetarget.h"
#include "GestureTrajectory.h"
#include "VaultPresentation.h"
static void* GestureContext(void* weapon){return GenericHolsterEquipmentContext(weapon);}
static bool GestureOwnerLive(void* player,void* actor,void* weapon){
 const auto& s=gesture_session;
 return player&&player==s.player&&actor==s.actor&&weapon==s.weapon&&ActionBareLive(s.owner,actor,weapon)&&
  LocalInfantryAccess::aliveAndControlled(actor)&&!field<void*>(actor,0x1f4)&&
  field<void*>(actor,0x288)==s.skeleton&&field<void*>(weapon,0x194)==s.ammo&&GestureContext(weapon)==s.context;
}
static bool GestureExpired(u32 now){
 const auto& s=gesture_session;
 return s.playing?now-s.started>=GestureDurationMs:now-s.eventAt>=s.pendingMs;
}
static bool GestureMovementAtSpeed(void* trigger,void* context,float speed,bool outgoing=false){
 if(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941468))return false;
 void* descriptor=field<void*>(trigger,0x30);
 if(!descriptor||method<void*>(trigger,0x6c)!=engine<void*>(0x7fe720))return false;
 const float low=field<float>(descriptor,0),high=field<float>(descriptor,4);
 if(!(speed>0&&speed<100&&low>=0&&low<=speed&&high>0&&high>=low))return false;
 const u32 flags=field<u32>(context,8),required=field<u32>(descriptor,0x10);
 if(!outgoing&&((required&&!(flags&required))||(flags&field<u32>(descriptor,0xc))))return false;
 typedef bool (__thiscall* Accept)(void*,float);
 return engine<Accept>(0x7fe720)(trigger,high<speed?high:speed);
}
static bool GestureIdleTrigger(void* trigger,void* bundle){
 void* type=field<void*>(trigger,0);
 if(type==engine<void*>(0x941c60))return true;
 // A native PoseTrigger can play a held loop of its own after evaluating
 // the stance children. The instance then names the parent as its trigger.
 if(type!=engine<void*>(0x941570))return false;
 u32 begin,count;if(!DefaultSideVector(trigger,8,begin,count))return false;
 for(u32 i=0;i<count;++i)if(field<void*>((void*)begin,i*4)==bundle)return true;
 return false;
}
enum class GestureHeldPose { Conflict, GaitBlend, Ready };
static GestureHeldPose GestureCheckHeldPose(void* context,bool requireWalk,bool protectGait,bool& moving){
 moving=false;
 using Pose=GestureHeldPose;
 const auto list=PlaybackInstanceList::Read(context);
 if(!list.head||list.count>128)return Pose::Conflict;
 void* node=field<void*>(list.head,0);bool held=false,walking=false,gaitBlend=false;
 const float* speeds=engine<float*>(0x9ec428);
 for(u32 i=0;i<list.count;++i){
  if(!node||node==list.head)return Pose::Conflict;
  void* instance=field<void*>(node,8);if(!instance)return Pose::Conflict;
  node=field<void*>(node,0);
  const float factor=field<float>(instance,0x20),mix=field<float>(instance,0x24),weight=field<float>(instance,0x28);
  if(!(factor>=0&&factor<=1.04f&&mix>=0&&mix<=1.04f&&weight>=0&&weight<=1.04f))return Pose::Conflict;
  // An inactive clip can still contribute through its fade-out. Conversely
  // an active clip may only be starting its fade-in on this frame.
  if(!factor||!mix||(!weight&&!field<u8>(instance,0x34)))continue;
  void* trigger=field<void*>(instance,0xc);void* bundle=field<void*>(instance,8);
  if(!trigger||!bundle||!field<u8>(bundle,0x2b))return Pose::Conflict;
  const bool idle=GestureIdleTrigger(trigger,bundle);
  if(!idle&&!GestureMovementAtSpeed(trigger,context,speeds[3])){
   // An outgoing native movement loop can have a previous direction's
   // requirements, or a sprint-only speed range. Neither is a new action.
   if(!protectGait||field<u8>(instance,0x34)||
      !(GestureMovementAtSpeed(trigger,context,speeds[3],true)||GestureMovementAtSpeed(trigger,context,speeds[4],true)))return Pose::Conflict;
   gaitBlend=true;
   continue;
  }
  held=held||weight>0;
  walking=walking||(!idle&&weight>0);
 }
 if(node!=list.head)return Pose::Conflict;
 moving=walking;
 return !gaitBlend&&held&&(!requireWalk||walking)?Pose::Ready:Pose::GaitBlend;
}
#include "HeldPartPolicy.h"
static bool GestureLeftHandOccupied(void* weapon){
 // The paddles are split across both hands. CND's explosives_c4 is held
 // by the left hand. The stock c4_explosives uses the right hand.
 u32 length=0;
 const char* name=WeaponProfileTemplateName(weapon,length);
 return name&&length==sizeof("defibrillator")-1&&
    (WeaponProfile::EqualCommand(name,"defibrillator")||WeaponProfile::EqualCommand(name,"explosives_c4"));
}
static bool GestureCanHold(void* actor,void* weapon,void* context){
 if(!GestureEquipment(weapon)||GestureLeftHandOccupied(weapon)||quick_movement_active(actor)||
    EquipmentReloadBlockedFor(actor,weapon)||GenericHolsterDisplayOwns(actor,weapon)||!GenericHolsterFireIdle(weapon)||
    (VaultPresentation::usesThrowEquipment(weapon)&&!VaultPresentation::throwEquipmentIdle(weapon,context))||
    SlideP1::state.mode!=SlideP1::Idle||DiveP0::state.active||VaultPresentation::owns(clock_ms())||
    field<u8>(context,0x59)||field<u8>(context,0x5a)||field<u8>(context,0x5b)||
    (field<u32>(context,0x10)&(1u|2u|8u|32u))||
    (InspectRequestLive()&&inspect_ticket.actor==actor&&inspect_ticket.weapon==weapon&&inspect_ticket.context==context))return false;
 const u32 stance=field<u32>(actor,0x230);
 void* response=field<void*>(actor,0x48);
 // Native stand/crouch/prone are 0/1/2. While changing posture a short
 // presentation wait must not turn into an action in a different stance.
 return stance<=2&&field<u32>(actor,0x234)==stance&&!field<u8>(actor,0x2f0)&&
  response&&field<void*>(response,0x18)==actor&&field<u8>(response,0xfa)&&!PhysicsAccess::swim(actor,response);
}
static bool GestureVisualWalkForContext(void* context){
 const auto& s=gesture_session;
 if(!GestureEnabled()||!s.active||context!=s.context||GestureExpired(clock_ms()))return false;
 void* actor=local_actor();
 if(!actor||actor!=s.actor||field<u32>(actor,0x2d8)!=4)return false;
 void* weapon=inspect_weapon(actor);
 return GestureOwnerLive(LocalInfantryAccess::currentLocalPlayer(),actor,weapon)&&
  !GestureAimBlocked(actor,weapon)&&GestureCanHold(actor,weapon,context);
}
static void GesturePresentationSample(float elapsed,bool pointing,u32 lastFrame,float& frame,float& alpha){
 if(elapsed>=1000){frame=(float)lastFrame;alpha=0;return;}
 const u32 enterMs=10*gesture_session.params.enter,exitMs=10*gesture_session.params.exit,exitAt=1000-exitMs;
 frame=elapsed<enterMs?0.0f:elapsed>=exitAt?(float)lastFrame:(pointing?(float)(elapsed-enterMs)/(exitAt-enterMs):GestureEase((float)(elapsed-enterMs)/(exitAt-enterMs)))*lastFrame;
 alpha=elapsed<enterMs?GestureEase((float)elapsed/enterMs):elapsed>=exitAt?1-GestureEase((float)(elapsed-exitAt)/exitMs):1;
}
static void GestureOnDispatch(const RadialFollowRow* row){
 if(!GestureEnabled())return;u32 command=GestureMessageAsset(row);if(!command||VaultPresentation::owns(clock_ms()))return;
 ++RadialGestureDebug.events;
 void* manager=*engine<void**>(0xa08f60);void* player=manager?method<PtrMethod>(manager,0x30)(manager):0;
 if(!player||(u32)player!=row->player){++RadialGestureDebug.ignored;RadialGestureDebug.reason=1;return;}
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;void* context=GestureContext(weapon);
 void* skeleton=actor?field<void*>(actor,0x288):0;
 if(!context||!LocalInfantryAccess::aliveAndControlled(actor)){++RadialGestureDebug.ignored;RadialGestureDebug.reason=2;return;}
 if(GestureAimBlocked(actor,weapon)){
  if(gesture_session.active&&gesture_session.actor==actor&&gesture_session.weapon==weapon)GestureCancel(14);
  ++RadialGestureDebug.ignored;RadialGestureDebug.reason=14;return;
 }
 if(!GestureCanHold(actor,weapon,context)){
  if(gesture_session.active&&gesture_session.actor==actor)GestureCancel(15);
  ++RadialGestureDebug.ignored;RadialGestureDebug.reason=15;return;
 }
 void* source=nullptr;
 if(!GestureOwnerProfile(actor,weapon,skeleton,true,true,&source)){++RadialGestureDebug.ignored;RadialGestureDebug.reason=3;return;}
 u32 now=clock_ms();
 auto& s=gesture_session;
 if(s.active&&!GestureOwnerLive(player,actor,weapon))GestureCancel(8);
 if(s.active&&GestureExpired(now))GestureCancel(s.playing?0:8);
 const bool shortArm=FirstPersonRig::armMask(field<void*>(skeleton,8),FirstPersonRig::Left)!=FirstPersonRig::FullArm;
 if(!gesture_random){gesture_random=now^(u32)player^0x9e3779b9u;if(!gesture_random)gesture_random=1;}
 if(s.active){
  // Coalesce duplicate radio callbacks. Only the newest different command
  // may take over the exit, never an earlier weapon or a different rig.
  if(source!=s.source||s.definition!=field<void*>(skeleton,8)){GestureCancel(7);return;}
  // A -> B -> A: keep A playing without resurrecting B on exit.
  if(command==s.command){s.queued=nullptr;s.queuedCommand=0;}
  if(command==s.command||command==s.queuedCommand){
   ++RadialGestureDebug.ignored;RadialGestureDebug.reason=4;return;
  }
  GestureClip* next=GestureAcquire(command,s.clip,s.queued,shortArm);
  if(!next){++RadialGestureDebug.ignored;RadialGestureDebug.reason=5;return;}
  if(!s.playing){
   s.clip=next;s.command=command;s.variant=next->id;s.eventAt=now;
   s.params=GestureReadParameters(command,weapon);RadialGestureDebug.variant=s.variant;
  }else{
   s.nextParams=GestureReadParameters(command,weapon);s.queuedCommand=command;s.queued=next;
  }
  return;
 }
 if(s.player==player&&s.lastCommand==command&&s.lastStart&&now-s.lastStart<1100){
  ++RadialGestureDebug.ignored;RadialGestureDebug.reason=4;return;
 }
 GestureClip* clip=GestureAcquire(command,nullptr,nullptr,shortArm);
 if(!clip){++RadialGestureDebug.ignored;RadialGestureDebug.reason=5;return;}
 if(!ActionBareCapture(s.owner,actor,weapon)){++RadialGestureDebug.ignored;RadialGestureDebug.reason=6;return;}
 s.clip=clip;s.command=command;s.queued=nullptr;s.queuedCommand=0;
 s.bridging=s.hasOutput=false;s.params=GestureReadParameters(command,weapon);gesture_motion.ready=false;
 gesture_session.player=player;gesture_session.actor=actor;gesture_session.weapon=weapon;gesture_session.ammo=field<void*>(weapon,0x194);gesture_session.context=context;
 gesture_session.skeleton=skeleton;gesture_session.definition=field<void*>(skeleton,8);gesture_session.source=source;
 gesture_session.eventAt=now;gesture_session.pendingMs=field<u32>(actor,0x2d8)==4?GestureSprintPendingMs:GesturePendingMs;
 gesture_session.active=true;gesture_session.playing=false;
 u32 variant=clip->id;gesture_session.variant=variant;
 RadialGestureDebug.player=(u32)player;RadialGestureDebug.actor=(u32)actor;RadialGestureDebug.weapon=(u32)weapon;RadialGestureDebug.variant=variant;RadialGestureDebug.reason=0;
}
static void GestureRestore(void* skeleton){
 if(!gesture_borrow.active||gesture_borrow.thread!=GestureThread()||gesture_borrow.skeleton!=skeleton)return;
 u8* pose=(u8*)gesture_borrow.pose;
 const bool vault=gesture_borrow.vaultRoot;
 if(field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=gesture_borrow.definition||field<u32>(skeleton,0x14)!=gesture_borrow.bones){
  if(vault)VaultPresentation::cancel();else {++RadialGestureDebug.restoreFailed;GestureCancel(10);}
 }
 else{
  if(vault)for(u32 j=0;j<16;j++)*(volatile float*)(pose+72+j*4)=gesture_borrow.originalRoot.a[j];
  const u32 protectedAfter=GestureProtectedHash(pose);
  for(u32 bone=0;bone<gesture_borrow.leftBones;bone++)for(u32 j=0;j<16;j++)*(volatile float*)(pose+(bone+2)*72+j*4)=gesture_borrow.original[bone][j];
  const u32 leftRestored=GestureHash(pose+2*72,26*72);
  if(!vault){RadialGestureDebug.protectedAfter=protectedAfter;RadialGestureDebug.leftRestored=leftRestored;++RadialGestureDebug.restored;}
  if(protectedAfter!=gesture_borrow.protectedHash||leftRestored!=gesture_borrow.leftHash){
   if(vault)VaultPresentation::cancel();else {++RadialGestureDebug.restoreFailed;GestureCancel(11);}
  }
 }
 gesture_borrow.vaultRoot=false;
 _InterlockedExchange(&gesture_borrow.active,0);
}
static void GestureBegin(void* skeleton){
 if(RadialGestureMode!=1)return;u32 thread=GestureThread();
 if(_InterlockedCompareExchange(&gesture_scope_lock,1,0)){
  if(gesture_scope_thread!=thread){++RadialGestureDebug.contended;return;}
  ++gesture_scope_depth;++RadialGestureDebug.nested;if(gesture_borrow.active)GestureRestore(gesture_borrow.skeleton);
 }else{++gesture_scope_serial;gesture_scope_thread=thread;gesture_scope_depth=1;gesture_scope_skeleton=skeleton;}
 RadialGestureDebug.depth=gesture_scope_depth;
}
static void GestureEnd(void* skeleton){
 if(!gesture_scope_lock||gesture_scope_thread!=GestureThread())return;
 if(gesture_scope_depth>1){--gesture_scope_depth;RadialGestureDebug.depth=gesture_scope_depth;return;}
 if(gesture_scope_skeleton==skeleton)GestureRestore(skeleton);else if(gesture_borrow.active){++RadialGestureDebug.restoreFailed;GestureCancel(12);}
 gesture_scope_depth=0;gesture_scope_skeleton=0;RadialGestureDebug.depth=0;_InterlockedExchange(&gesture_scope_lock,0);
}
static bool GestureAnchor(const PoseMatrix& parentCompensation,const PoseMatrix& sourceBasis,PoseMatrix& sample){
 if(!PoseRigid(parentCompensation)||!PoseRigid(sourceBasis)||!PoseRigid(sample))return false;
 // Author camera-space choreography, then cancel this weapon's current root
 // relative to camera. Only bone2 changes; neither camera nor root is written.
 sample=PoseMul(PoseMul(sample,sourceBasis),parentCompensation);return PoseRigid(sample);
}
extern "C" bool __cdecl RadialGestureAnchor(const PoseMatrix* raw,const PoseMatrix* reference,PoseMatrix* sample){return raw&&reference&&sample&&GestureAnchor(*raw,*reference,*sample);}
static bool GestureWriteBorrow(void* skeleton,u8* pose,const PoseMatrix* output,const PoseMatrix* root,u32 leftBones){
 if(leftBones>26||(!root&&leftBones!=26)||(leftBones&&!output))return false;
 if(_InterlockedCompareExchange(&gesture_borrow.active,1,0))return false;
 gesture_borrow.thread=GestureThread();gesture_borrow.skeleton=skeleton;gesture_borrow.pose=pose;gesture_borrow.definition=field<void*>(skeleton,8);gesture_borrow.bones=70;
 gesture_borrow.vaultRoot=root!=0;gesture_borrow.leftBones=leftBones;
 gesture_borrow.protectedHash=GestureProtectedHash(pose);gesture_borrow.leftHash=GestureHash(pose+144,26*72);
 if(!root){RadialGestureDebug.protectedBefore=gesture_borrow.protectedHash;RadialGestureDebug.leftBefore=gesture_borrow.leftHash;}
 for(u32 bone=0;bone<leftBones;bone++)for(u32 j=0;j<16;j++)gesture_borrow.original[bone][j]=*(float*)(pose+(bone+2)*72+j*4);
 if(root){
  gesture_borrow.originalRoot=field<PoseMatrix>(pose,72);
  for(u32 j=0;j<16;j++)*(volatile float*)(pose+72+j*4)=root->a[j];
 }
 for(u32 bone=0;bone<leftBones;bone++)for(u32 j=0;j<16;j++)*(volatile float*)(pose+(bone+2)*72+j*4)=output[bone].a[j];
 return true;
}
static bool GesturePrepareFrame(void* skeleton,void* actor,u32 caller,u32 now){
 auto& s=gesture_session;
 if(!GestureEnabled()||!s.active)return false;
 if(!gesture_scope_lock||gesture_scope_thread!=GestureThread()||gesture_scope_depth!=1||
    gesture_scope_skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
    !DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton)return false;
 void* current=local_actor();void* weapon=current?inspect_weapon(current):0;
 if(!GestureOwnerLive(LocalInfantryAccess::currentLocalPlayer(),current,weapon)){GestureCancel(6);return false;}
 if(GestureExpired(now)){
  // A cut (zero exit) has no transition frame before the deadline.
  // Admit its successor as a fresh request, never with the expired pose.
  if(!s.playing||!s.queued||s.params.exit||now-s.started>=GestureDurationMs+100||
     !s.hasOutput||now-s.lastOutputAt>100){
   GestureCancel(s.playing?0:8);return false;
  }
  s.clip=s.queued;s.queued=nullptr;s.command=s.queuedCommand;s.queuedCommand=0;
  s.params=s.nextParams;s.variant=s.clip->id;RadialGestureDebug.variant=s.variant;
  s.eventAt=now;s.playing=s.bridging=s.hasOutput=false;gesture_motion.ready=false;
 }
 // A different callback does not revoke a still-live local gesture owner.
 if(actor!=current||skeleton!=s.skeleton)return false;
 void* source=nullptr;
 if(field<void*>(skeleton,8)!=s.definition||!GestureOwnerProfile(actor,weapon,skeleton,true,true,&source)||
    source!=s.source){GestureCancel(7);return false;}
 if(GestureAimBlocked(current,weapon)){GestureCancel(14);return false;}
 if(!GestureCanHold(current,weapon,s.context)){GestureCancel(15);return false;}
 // An attachment in this hierarchy writes only equipment child bones.
 // Return the left arm first so its protected hash still sees that attachment.
 const bool foreignOptic=mirror_temporary.active&&
  (mirror_temporary.thread!=GestureThread()||mirror_temporary.serial!=display_scope.serial||
   mirror_temporary.skeleton!=skeleton||mirror_temporary.pose!=field<void*>(skeleton,4)||
   mirror_temporary.definition!=s.definition||mirror_temporary.bone<55||mirror_temporary.bone>=70);
 if(root_temporary.active||side_temporary.active||lower_temporary.active||foreignOptic||
    gesture_borrow.active){
  if(s.playing)GestureCancel(15);
  else RadialGestureDebug.reason=15;
  return false;
 }
 const bool protectGait=s.playing&&field<u32>(actor,0x230)==0;
 const bool requireWalk=!s.playing&&field<u32>(actor,0x2d8)==4&&field<float>(s.context,0x20)>0;
 const auto heldPose=GestureCheckHeldPose(s.context,requireWalk,protectGait,s.walking);
 // Admission needs a settled pose. A playing gesture can borrow the fresh
 // pose through a short locomotion gap without restarting its visual clock.
 if(heldPose==GestureHeldPose::Ready)s.lastHeldAt=now;
 else if(heldPose==GestureHeldPose::Conflict||!protectGait||now-s.lastHeldAt>=GestureGaitGraceMs){
  if(s.playing)GestureCancel(15);
  else RadialGestureDebug.reason=15;
  return false;
 }
 if(!s.playing){
  if(HeldPartPolicy::blocksLeft(weapon,s.context,skeleton)){GestureCancel(15);return false;}
  s.playing=true;s.started=s.lastStart=now;
  s.lastCommand=s.command;GestureRemember(s.command,s.variant);
  PresentationTime::Begin(s.visualClock,now,gesture_scope_serial,true);
  RadialGestureDebug.reason=0;++RadialGestureDebug.starts;
  return false; // Publish the normal held pose before starting the left arm.
 }
 return true;
}
// Capture only a successfully published left arm. The collar is stored
// relative to the camera so the bridge survives a changing weapon root.
static PoseMatrix gesture_last_output[26],gesture_bridge[26];
static GestureTrajectory::Path gesture_path;
static GestureTrajectory::Carry gesture_velocity;
static GestureTrajectory::History gesture_history;
static float gesture_bridge_lead;
static bool GestureAdvance(u32 now){
 auto& s=gesture_session;
 if(!s.queued||!s.playing||now-s.started>=GestureDurationMs||
    now-s.started<GestureDurationMs-10*s.params.exit)return false;
 s.clip=s.queued;s.queued=nullptr;s.variant=s.clip->id;
 s.lastCommand=s.command=s.queuedCommand;s.queuedCommand=0;
 s.params=s.nextParams;s.bridging=s.hasOutput&&now-s.lastOutputAt<=100&&s.params.enter!=0;s.hasOutput=false;
 s.lastStart=s.started=now;
 GestureRemember(s.command,s.variant);
 PresentationTime::Begin(s.visualClock,now,gesture_scope_serial,true);
 RadialGestureDebug.variant=s.variant;++RadialGestureDebug.starts;
 return true;
}
static void GesturePostBlend(void* skeleton,void* actor,u32 caller){
 if(!gesture_session.active)return;
 const u32 now=clock_ms();
 if(!GesturePrepareFrame(skeleton,actor,caller,now))return;
 auto& s=gesture_session;
 const bool advanced=GestureAdvance(now);
 if(!s.hasOutput){
  gesture_path.bound=false;gesture_path.carry.interval=0;gesture_bridge_lead=0;
  if(advanced&&s.bridging){
   for(u32 bone=0;bone<26;bone++)gesture_bridge[bone]=gesture_last_output[bone];
   u32 gap=now-s.lastOutputAt;
   if(gap<=80&&gesture_velocity.interval>0){
    gesture_path.carry=gesture_velocity;
    gesture_bridge_lead=GestureLimit((float)gap,0,s.params.enter*3.f);
   }
  }
  gesture_velocity.interval=0;
  gesture_history.recent[0].interval=gesture_history.recent[1].interval=0;
 }
 bool pointing=gesture_session.variant>=28&&gesture_session.variant<=36;
 u32 lastFrame=gesture_session.clip->gesture_baf_data.frames-1;float frame=0,alpha=0;
 float elapsed=PresentationTime::Elapsed(gesture_session.visualClock,now,gesture_scope_serial,true);
 GesturePresentationSample(elapsed,pointing,lastFrame,frame,alpha);
 GestureEdge edge=GestureEdgeAt(elapsed,10*s.params.enter,10*s.params.exit);
 if(s.bridging&&elapsed<10*s.params.enter){
  // The published pose is one presentation sample old, not the current
  // pose. Include that interval without extending the new gesture.
  edge.phase=(elapsed+gesture_bridge_lead)/(10*s.params.enter+gesture_bridge_lead);
 }
 RadialGestureDebug.frameBits=*(u32*)&frame;RadialGestureDebug.alphaBits=*(u32*)&alpha;if(!(alpha>=0&&alpha<=1))return;
 if(elapsed>=10*s.params.enter)s.bridging=false;
 if(!s.bridging&&alpha==0)return;
 u8* pose=field<u8*>(skeleton,4);u32 rawHash=GestureHash(pose,70*72);PoseMatrix output[26];u32 low=0;while(low<lastFrame&&frame>=(float)(low+1))++low;u32 high=low<lastFrame?low+1:lastFrame;float f=frame-(float)low;
 PoseMatrix camera,root;for(u32 j=0;j<16;j++){camera.a[j]=*(float*)(pose+j*4);root.a[j]=*(float*)(pose+72+j*4);}
 if(!PoseRigid(camera)||!PoseRigid(root)){GestureCancel(9);return;}
 PoseMatrix parentCompensation=PoseMul(camera,PoseInv(root));
 const u32 mask=FirstPersonRig::armMask(gesture_session.definition,FirstPersonRig::Left);
 const bool shortArm=mask!=FirstPersonRig::FullArm;
 for(u32 bone=0;bone<(shortArm?6u:26u);bone++){
  PoseMatrix raw,a,b;for(u32 j=0;j<16;j++)raw.a[j]=*(float*)(pose+(bone+2)*72+j*4);
  if(!gesture_session.clip->GestureBafPresent(bone)){if(shortArm){GestureCancel(9);return;}output[bone]=raw;continue;}
  if(!PoseRigid(raw)||!GestureDenseSample(bone,low,&a)||!GestureDenseSample(bone,high,&b)){GestureCancel(9);return;}
  PoseMatrix sample=PoseFromQuat(PoseSlerp(PoseFromMatrix(a),PoseFromMatrix(b),f));for(u32 j=0;j<3;j++)sample.a[12+j]=a.a[12+j]+f*(b.a[12+j]-a.a[12+j]);
  if(bone==0){
   float offset[3];
   for(u32 axis=0;axis<3;axis++){
    int mm=s.params.offset[axis];
    if(mm< -300||mm>300){GestureCancel(9);return;}
    offset[axis]=mm*.001f;
   }
   GestureMotionOffset(pose,parentCompensation,now,offset);
   for(u32 axis=0;axis<3;axis++)sample.a[12+axis]+=offset[axis];
   sample=PoseMul(sample,parentCompensation);if(!PoseRigid(sample)){GestureCancel(9);return;}}
  output[bone]=sample;
 }
 if(shortArm&&!ArmRetarget::apply(output,pose+2*72,mask,1.f)){GestureCancel(9);return;}
 const PoseMatrix toCamera=PoseInv(parentCompensation);
 if(edge.phase<1){
  // Full chains solve the palm in camera space. Keep native wrist helpers
  // for shortened rigs and preserve undriven channels on sparse clips.
  PoseMatrix from[6],target[6];
  bool full=!shortArm;
  for(u32 i=0;i<6;i++){
   from[i]=s.bridging?gesture_bridge[i]:field<PoseMatrix>(pose,(2+i)*72);
   target[i]=output[i];
   if(!s.clip->GestureBafPresent(i))full=false;
  }
  if(!s.bridging)from[0]=PoseMul(from[0],toCamera);
  target[0]=PoseMul(target[0],toCamera);
  float duration=edge.exiting?s.params.exit*10.f:s.params.enter*10.f+gesture_bridge_lead;
  bool solved=full&&GestureTrajectory::blend(gesture_path,output,from,target,edge,duration,s.bridging);
  if(!solved){
   for(u32 i=0;i<(shortArm?3u:6u);i++)output[i]=GestureJointBlend(from[i],target[i],edge,i);
  }
  output[0]=PoseMul(output[0],parentCompensation);
  float contact=solved&&!s.bridging?GestureTrajectory::support(GestureTrajectory::wrist(from)):0;
  if(!shortArm)for(u32 i=6;i<26;i++){
   const PoseMatrix& initial=s.bridging?gesture_bridge[i]:field<PoseMatrix>(pose,(i+2)*72);
   output[i]=GestureTrajectory::finger(initial,output[i],edge,i,s.clip->GestureBafPresent(i)?contact:0);
  }
 }
 for(u32 i=0;i<26;i++)if(!PoseRigid(output[i])){GestureCancel(9);return;}
 void* source=nullptr;
 if(field<void*>(skeleton,4)!=pose||!GestureOwnerProfile(actor,gesture_session.weapon,skeleton,true,true,&source)||
    source!=gesture_session.source||GestureHash(pose,70*72)!=rawHash||gesture_scope_depth!=1){GestureCancel(13);return;}
 if(!GestureWriteBorrow(skeleton,pose,output))return;
 PoseMatrix previous;
 const bool track=s.hasOutput&&!shortArm&&now!=s.lastOutputAt;
 if(track)previous=GestureTrajectory::wrist(gesture_last_output);
 gesture_last_output[0]=PoseMul(output[0],toCamera);
 for(u32 bone=1;bone<26;bone++)gesture_last_output[bone]=output[bone];
 if(track)GestureTrajectory::record(gesture_history,gesture_velocity,previous,GestureTrajectory::wrist(gesture_last_output),now-s.lastOutputAt);
 s.hasOutput=true;s.lastOutputAt=now;
 ++RadialGestureDebug.applied;RadialGestureDebug.reason=0;
}

static void* GestureRequestPlayer(const u8* frame){
 if(!frame)return 0;void* caller=*(void**)(frame+4);
 if(caller!=engine<void*>(0x442002)&&caller!=engine<void*>(0x442048))return 0;
 const u8* parent=*(const u8**)frame;return parent?*(void**)(parent+8):0;
}
static void GestureDispatchRaw(u32 kind,const u8* frame){
 if(!GestureEnabled()||(kind!=5&&kind!=2&&kind!=3&&kind!=4)||!frame)return;
 // The wheel's spot command selects an asset-specific radio name for a real target.
 // The return from HudManager::sendSpottedMessage identifies the command before that name is decoded.
 const bool hudSpot=(kind==5||kind==2)&&*(void**)(frame+4)==engine<void*>(0x7b10f3);
 if(hudSpot&&kind==2)return; // the same native call was already observed at its primary entry
 void* sender=kind==3?GestureRequestPlayer(frame):*(void**)(frame+16);if(!sender)return;
 RadialFollowRow row;row.kind=kind;row.number=*(const u32*)(frame+8);row.player=(u32)sender;row.channel=kind==3?0:*(const u32*)(frame+20);row.stringValid=1;
 if(hudSpot){
  const char name[]="spotted";
  for(u32 i=0;i<sizeof(name);i++)row.message[i]=name[i];
 }else{
  const u8* text=*(const u8**)(frame+12);if(!text)return;u32 length=*(const u32*)(text+20);if(!length||length>=64)return;
  u32 cap=*(const u32*)(text+24);if(cap<length||cap>=4096)return;
  const char* chars=cap<16?(const char*)(text+4):*(const char**)(text+4);if(!chars)return;
  for(u32 i=0;i<length;i++)row.message[i]=chars[i];row.message[length]=0;
 }
 GestureOnDispatch(&row);
}
// Candidate-private helper exports support execution of the actual compiled
// guards/sampler/borrow in isolated offline fixtures, not a formal API.
extern "C" bool __cdecl RadialGestureOwner(void* a,void* w,void* s){return GestureOwnerProfile(a,w,s,true,true);}
extern "C" void __cdecl RadialGestureBegin(void* s){GestureBegin(s);}
extern "C" void __cdecl RadialGestureEnd(void* s){GestureEnd(s);}
extern "C" void __cdecl RadialGesturePostBlend(void* s,void* a,u32 c){GesturePostBlend(s,a,c);}
extern "C" void __cdecl RadialGestureDispatch(u32 k,const u8* f){GestureDispatchRaw(k,f);}

extern "C" bool __cdecl RadialGestureDenseSample(u32 b,u32 f,PoseMatrix* o){return GestureDenseSample(b,f,o);}
extern "C" u32 __cdecl RadialGestureSelectAsset(u32 c){return GestureSelectAsset(c);}

#include "SwimEntryHolster.h"
#include "SwimPresentation.h"

