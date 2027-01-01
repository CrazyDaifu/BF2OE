#pragma once
#include "UniversalRigidPose.h"
#include "ActionInertia.h"
#include "SightInertia.h"
#include "FirstPersonRig.h"
#include "FirstPersonRigResolver.h"
#include "GripSpace.h"
// Shared identity receipt. The crawl payload does not own another name cache.
extern "C" u32 __cdecl BF2OECrawlRigShape(void* actor,void* skeleton){
 const auto shape=SemanticRig::fixedFor(actor,skeleton);
 return shape==FirstPersonRig::FixedShape::Standard?1u:shape==FirstPersonRig::FixedShape::ShortWrist?2u:0u;
}
#include "PresentationClock.h"
#include "PlaybackInstanceList.h"
#include "SegmentedReloadWindow.h"
static bool DefaultSideReference(void*,PoseMatrix*);
static bool DefaultSideHipReference(void*,PoseMatrix*);
static bool DefaultSideAssetReference(float,PoseMatrix&);
static float DefaultSidePresentationPhase();
static bool DefaultSidePresentationOwns();
static bool DefaultSidePresentationSeparateScope();
static bool DefaultSidePresentationKeepsScope();
static bool DefaultSideMechanicalPresentation(void*);
static bool DefaultSideMechanicalBatchReady(void*,void*);
static bool DefaultSideTailTakeOver(void*,void*,u32);
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
extern "C" long __cdecl _InterlockedExchange(long volatile*,long);
#pragma intrinsic(_InterlockedCompareExchange,_InterlockedExchange)
extern "C" volatile u32 NativeRootReloadMode=1;
extern "C" void* RootHierarchyReturnAddress=0;
// FB-01: click/hold aim may keep ADS reload at any main ADS level. Hybrid aim
// keeps its previous level-1-only root presentation. Bolt templates stay
// level-1-only until their bolt aim/fallback layers are audited (wf_axmc has
// zoomOutAfterFire 0, so it is not gated).
static bool RootAimLevelAllowed(void* z){
 const u32 level=z?field<u32>(z,0xc):0;
 if(level<=1)return true;
 if(RuntimeConfig.aimMode>1)return false;
 return !bolt_template(z);
}
struct RootPolicyDebugData {volatile u32 captures,starts,applied,restored,denied,missing,weapon,ammo,level,alphaBits,context,definition,rootBeforeHash,rootRestoredHash,mechanicalBeforeHash,mechanicalAfterHash,toggles,restoreFailed;};
extern "C" RootPolicyDebugData NativeRootReloadDebug={0};
struct RootCacheData {void* sightIdle;u32 sightBranch,sightStance,sightActorEpoch,sightWeaponEpoch;void *actor,*weapon,*ammo,*context,*skeleton,*pose,*definition;u32 valid,stamp,settle,level,levelAt;float from;PoseMatrix relative,lastShown;u32 lastShownAt,hasLastShown;PoseMatrix lastAdsShown;u32 hasLastAdsShown;PoseMatrix lastShownAim;bool hasLastShownAim;PresentationTime::State visualClock;SemanticRig::Layout rig;ActionInertia::Phase reversal;void* parkedIdle;u32 parkedLast,parkedMask;GripSpace::Layout parkedStorage;bool rejectLift,parkedHands;};
static RootCacheData root_cache={0};
static u32 root_cache_reference_mode=0xffffffffu;
static u32 root_cache_reference_stance=0;
static void* root_cache_reference_override=0;
struct RootReloadSession {void *actor,*weapon,*ammo,*context;u32 start,end,ticks,began,exitAt,exiting,sightProof;float seconds;void *bundle,*trigger;PoseMatrix presented,exitRelative;u32 hasPresented;bool presentedSide;PoseMatrix enterRelative;u32 enterHas;u32 segmented;void* instance;float lastElapsed;u32 forced,zoomKeep;PoseMatrix enterAdsRelative;u32 enterAdsHas;PoseMatrix enterAim;bool enterAimKnown,enterRebase;PresentationTime::State enterClock,exitClock;int sightEntry,sightStatus;u32 sightSince;bool sightPending;RootSegmentWindow cycle;u32 rigRevision;ActionInertia::Tangent exitTangent;u32 exitEpoch,entryEpoch;SightInertia::Seam zoomSeam;SightInertia::Branch sightSwitch;};
static RootReloadSession root_reload={0};
static ActionOwnerSession root_cache_owner={0},root_reload_owner={0};
static void RootOwnerTrace(u32,u32=0,void* =0,void* =0,u32=0xffffffffu,u32=0xffffffffu);
static void RootCaptureReloadEntryAim(){
 root_reload.enterAdsHas=root_reload.enterHas&&root_cache.hasLastAdsShown;
 if(root_reload.enterAdsHas)root_reload.enterAdsRelative=root_cache.lastAdsShown;
 root_reload.enterAimKnown=root_reload.enterHas&&root_cache.hasLastShownAim;
 if(root_reload.enterAimKnown)root_reload.enterAim=root_cache.lastShownAim;
 root_reload.enterRebase=false;
}
static void RootSessionOwnerValidate(){
 if(root_cache.actor&&!ActionOwnerLive(root_cache_owner,root_cache.actor,root_cache.weapon)){root_cache.valid=root_cache.hasLastShown=root_cache.hasLastAdsShown=0;ActionOwnerClear(root_cache_owner);}
 if(root_reload.actor&&!ActionOwnerLive(root_reload_owner,root_reload.actor,root_reload.weapon)){
  u32 identityLoss=!NativeIdentityLive(root_reload_owner.actor,root_reload.actor)?1:!NativeIdentityLive(root_reload_owner.weapon,root_reload.weapon)?2:0;
  if(identityLoss){RootOwnerTrace(1,identityLoss);root_reload.actor=0;ActionOwnerClear(root_reload_owner);}
  // A presentation tuple can be unavailable during native calls. It is still
  // mandatory at every admission/final writer check; failure grants no output.
  // Do not permanently retire the independently accepted mechanical receipt
  // unless its actor/weapon identity is actually lost. Never rebind this ticket.
  else RootOwnerTrace(14,3);
 }
}
struct RootVisualDebugData {volatile u32 shortAccepted,postAmmoFrames,postAmmoToggles,exitAnchorFrames;};
extern "C" RootVisualDebugData NativeRootVisualDebug={0};
struct RootTemporaryPose {
 volatile long active;u32 thread;void *skeleton,*pose;float original[16];u32 beforeHash,mechanicalHash,traceCall;
 void* definition;u32 bones;u8 gripMask;PoseMatrix originalArm[6];
 u32 partMask;PoseMatrix originalParts[15];
};
static RootTemporaryPose root_temporary={0};
static u32 RootBytesHash(const u8* p,u32 n){u32 h=2166136261u;for(u32 i=0;i<n;i++)h=(h^p[i])*16777619u;return h;}
#include "UnifiedDisplayScope.h"
#include "NativeRootPoseTrace.h"
#include "NativeRootOwnerTrace.h"
static float RootSmooth(float f){if(f<0)f=0;if(f>1)f=1;return f*f*(3-2*f);}
static u32 RootReloadBlendMs(){u32 ms=RuntimeConfig.adsReloadBlendMs;return ms>=50&&ms<=600?ms:180;}
static float RootMix(u32 now,float& rate){
 if(root_cache.from==(float)root_cache.level&&!root_cache.reversal.span){
  rate=0;return root_cache.from;
 }
 const float age=PresentationTime::Elapsed(root_cache.visualClock,now,display_scope.serial,DisplayPoseCanEvaluate());
 return root_cache.reversal.sample(root_cache.from,(float)root_cache.level,age,180.f,rate);
}
#include "GenericHolsterPresentation.h"
struct RootPlaybackDebugData {volatile u32 targets,targetDenied,dispatches,dispatchDenied,normalTrigger,normalBundle,targetAnimation,context,duplicateBlocked,levelAtStart;};
extern "C" RootPlaybackDebugData NativeRootPlaybackDebug={0};
static void* RootNamedTrigger(void* context,const char* name){
 void* owner=context?field<void*>(context,0x48):0;void* system=owner?field<void*>(owner,4):0;
 void* sentinel=system?field<void*>(system,4):0;if(!sentinel)return 0;
 void* todo[64];u32 n=1,visited=0;todo[0]=field<void*>(sentinel,4);void* found=0;
 while(n&&visited++<512){void* node=todo[--n];if(!node||node==sentinel)continue;
  if(reload_name(node,name)){if(found)return 0;found=field<void*>(node,0x28);}
  if(n>61)return 0;todo[n++]=field<void*>(node,0);todo[n++]=field<void*>(node,8);
 }
 return n?0:found;
}
static void* RootSingleBundle(void* trigger){
 if(!trigger)return 0;void* child=inspect_idle_child(trigger);if(!child)return 0;
 u32 b=field<u32>(child,8),e=field<u32>(child,12);return b&&e-b==4?*(void**)b:0;
}
static void* RootSingleAnimation(void* bundle){
 void* head=bundle?field<void*>(bundle,4):0;if(!head||field<u32>(bundle,8)!=1)return 0;
 void* node=field<void*>(head,0);return node&&node!=head&&field<void*>(node,0)==head&&field<void*>(head,4)==node?field<void*>(node,0xc):0;
}
static void* RootAuthoredSideIdle(void* weapon,void* context,bool side){
 const auto& play=aim_mode_switch_state.authored.authored;
 return side&&play.sideIdle&&AuthoredAimCurrent(weapon,context)?play.sideIdle:0;
}
static bool RootAuthoredAdsIdle(void* context,bool side,void* overrideIdle,void*& idle){
 if(!AuthoredAimIdleReference(context,side,idle))return false;
 if(overrideIdle&&idle==aim_mode_switch_state.authored.authored.nativeIdle)idle=overrideIdle;
 return true;
}
static void* RootMountedAdsIdle(void* context,bool* detached=nullptr){
 void* root=NativeAimRoot(context);
 if(NativeAimSwitch(root,4)){
  void* branch=NativeAimMountedBranch(root,true);
  return NativeAimSwitch(branch,16)?0:DefaultSideSingle(DefaultSideAdsIdleTrigger(branch,context,detached),context);
 }
 return DefaultSideSingle(RootNamedTrigger(context,"zoom_still"),context);
}
// Select the reload actually mounted in the ordinary branch, not a name-only asset.
extern "C" void* __cdecl RootResolveReload(void* context){
 void* root=NativeAimRoot(context);
 void* hip=NativeAimSwitch(root,4)?NativeAimMountedBranch(root,false):RootNamedTrigger(context,"normal");
 if(!hip)return 0;
 u32 begin=field<u32>(hip,0x18),end=field<u32>(hip,0x1c);
 if(!begin||end<begin||end-begin>256||((begin|end)&3))return 0;
 void* found=0;
 for(u32 p=begin;p<end;p+=4){void* child=*(void**)p;
  if(child&&field<void*>(child,0)==engine<void*>(0x941408)&&field<u32>(child,0x30)==2){
   if(found&&found!=child)return 0;
   found=child;
  }
 }
 return found;
}
static void* RootReloadContainer(void* trigger,RootSegmentWindow* cycle=nullptr){
 if(cycle)*cycle={};
 void* child=trigger?inspect_idle_child(trigger):0;if(!child)return 0;
 u32 begin=field<u32>(child,8),end=field<u32>(child,12);
 if(!begin||end<=begin||end-begin>32||((end-begin)&3))return 0;
 if(end-begin>4&&field<void*>(child,0)!=engine<void*>(0x9415c0))return 0;
 for(u32 p=begin;p<end;p+=4){void* bundle=*(void**)p;
  if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))return 0;
  if(!RootSingleAnimation(bundle)&&(!cycle||child!=trigger||end-begin!=4||
     !RootReadSegmentWindow(bundle,*cycle)))return 0;
  float seconds=field<float>(bundle,0x1c);if(!(seconds>=.2f&&seconds<=60))return 0;
 }
 return child;
}
extern "C" bool __cdecl RootReadAssetFrame(void* animation,u32 bone,u32 frame,PoseMatrix* output){
 if(!animation||!output||!field<u8>(animation,0)||field<u32>(animation,0x34)<bone||field<u32>(animation,0x34)>255)return false;
 unsigned short* mapping=field<unsigned short*>(animation,0x30);u32 count=field<u32>(animation,0x28);
 if(!mapping||!count||count>256||mapping[bone]==65535||mapping[bone]>=count||!field<unsigned short>(animation,0x3c)||frame>=field<unsigned short>(animation,0x3c)||!field<void*>(animation,0x40)||field<u8>(animation,0x3f)>15)return false;
 PoseQuat q;float position[3];
 typedef void (__thiscall* Sample)(void*,u32,u32,void*);
 engine<Sample>(0x7ffe50)((u8*)animation+0x3c,mapping[bone],frame,&q);
 engine<Sample>(0x7ffea0)((u8*)animation+0x3c,mapping[bone],frame,position);
 float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;if(!(norm>.98f&&norm<1.02f))return false;
 PoseMatrix m=PoseIdentity();typedef void (__thiscall* Matrix)(void*,void*);engine<Matrix>(0x6d9180)(&q,&m);
 for(u32 j=0;j<3;j++)m.a[12+j]=position[j];if(!PoseRigid(m))return false;*output=m;return true;
}
extern "C" bool __cdecl RootReadAssetPose(void* animation,u32 bone,PoseMatrix* output){return RootReadAssetFrame(animation,bone,0,output);}
#include "SegmentedReloadObserve.h"
#include "AdsPoseReference.h"
#include "ParkedAds.h"
#include "MountedAdsMotion.h"
namespace ScopedReloadPresentation {static bool publish(void*,void*,bool); }
// Read-only eligibility receipt. No new admission paths are enabled by this trace.
struct RootEligibilityDebugData {volatile u32 calls,reason,actor,weapon,skeleton,bones,selector,selected,ammoType,zoomLevel,context,trigger,bundle,animation,assetMask,tempType;};
extern "C" RootEligibilityDebugData NativeRootEligibilityDebug={0};
// Noncanonical layouts can borrow only the ordinary ADS root. The native
// hierarchy and all other pose writers retain their own admission rules.
static bool RootReloadProfile(void* actor,void* skeleton,SemanticRig::Layout& rig){
 return skeleton&&SemanticRig::profile(actor,skeleton,rig)&&rig.camera==0&&rig.root==1;
}
static bool RootCurrentRig(void* actor,void* skeleton,bool bound){
 SemanticRig::Layout rig;
 return RootReloadProfile(actor,skeleton,rig)&&(!bound||rig.revision==root_cache.rig.revision);
}
static bool RootPrepare(void* actor,void* weapon,bool acceptedReference=false){
 RootSessionOwnerValidate();
 AdsPoseReference::pending=nullptr;
 ++NativeRootEligibilityDebug.calls;NativeRootEligibilityDebug.reason=1;
 NativeRootEligibilityDebug.actor=(u32)actor;NativeRootEligibilityDebug.weapon=(u32)weapon;
 NativeRootEligibilityDebug.skeleton=NativeRootEligibilityDebug.bones=NativeRootEligibilityDebug.context=NativeRootEligibilityDebug.trigger=NativeRootEligibilityDebug.bundle=NativeRootEligibilityDebug.animation=NativeRootEligibilityDebug.assetMask=0;

 if(!NativeRootReloadMode||RuntimeConfig.aimMode>2||!actor||!AdsReloadEnabledFor(weapon)||(!RootOwnerBound(actor,weapon)&&!acceptedReference))return false;
 NativeRootEligibilityDebug.reason=2;NativeRootEligibilityDebug.selector=field<u32>(actor,0x2b8);NativeRootEligibilityDebug.selected=field<u8>(weapon,0x1cc);
 if(field<u32>(actor,0x2b8)||!field<u8>(weapon,0x1cc))return false;
 void* skeleton=field<void*>(actor,0x288);void* ac=field<void*>(weapon,0x1a4);void* z=field<void*>(weapon,0x18c);void* ammo=reload_ammo(weapon);
 NativeRootEligibilityDebug.reason=3;NativeRootEligibilityDebug.skeleton=(u32)skeleton;NativeRootEligibilityDebug.bones=skeleton?field<u32>(skeleton,0x14):0;
 SemanticRig::Layout rig;
 if(!RootReloadProfile(actor,skeleton,rig))return false;
 NativeRootEligibilityDebug.reason=4;NativeRootEligibilityDebug.ammoType=ammo?(u32)field<void*>(ammo,0):0;NativeRootEligibilityDebug.zoomLevel=z?field<u32>(z,0xc):0xffffffff;
 void* ammoTemplate=ammo?field<void*>(ammo,0x4c):0;NativeRootEligibilityDebug.tempType=ammoTemplate?field<u32>(ammoTemplate,0x3c):0xffffffff;
 if(!ammo||!z||!RootAimLevelAllowed(z)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* context=field<void*>(ac,4);void* pose=field<void*>(skeleton,4);void* definition=field<void*>(skeleton,8);
 if(!context)return false;
 const bool mcx=mcx_live(context);
 // An unavailable INI does not change the mode selected by the native graph.
 // Keep each native ADS pose separate before applying any private overrides.
 const int index=mcx?WeaponProfileIdMcx:WeaponProfileIndex(weapon);
 AimModeContract nativeAim;
 const bool nativeDual=mcx||AimModeNativeContract(context,index,nativeAim);
 if(!nativeDual&&index>=0&&RootNamedTrigger(context,"ac_aim_mode"))return false;
 const bool mk47=nativeDual&&index==WeaponProfileIdMk47;
 const bool generic=index<0;
 const bool side=(nativeDual||generic)&&(field<u32>(context,8)&16)!=0;
 void* overrideIdle=generic?RootAuthoredSideIdle(weapon,context,side):0;
 if(rig.revision&&(!generic||nativeDual||side||overrideIdle||default_side.owns))return false;
 const u32 variant=mcx?mcx_variant(context):0;
 // Both ADS branches can share a context but still require their own pose.
 const u32 referenceMode=mcx?(variant|(side?2u:0u)):mk47?(side?5u:4u):side?6u:0xffffffffu;
 const u32 referenceStance=generic?field<u32>(context,4):0;
 if(root_cache.actor==actor&&root_cache.weapon==weapon&&root_cache.ammo==ammo&&root_cache.context==context&&
    root_cache.skeleton==skeleton&&root_cache.pose==pose&&root_cache.definition==definition&&root_cache.valid&&root_cache.rig.revision==rig.revision&&
    root_cache.sightActorEpoch==ActionCoreFrame.facts.actorEpoch&&root_cache.sightWeaponEpoch==ActionCoreFrame.facts.weaponEpoch&&
    root_cache.sightBranch==(field<u32>(context,8)&16u)&&root_cache.sightStance==field<u32>(context,4)&&
    root_cache_reference_mode==referenceMode&&root_cache_reference_stance==referenceStance&&
    root_cache_reference_override==overrideIdle&&
    (AdsPoseReference::source!=AdsPoseReference::ConfirmedEndpoint||AdsPoseReference::confirmed(actor,weapon,context,skeleton,z))){NativeRootEligibilityDebug.reason=0;return true;}
 root_cache.valid=0;root_cache.hasLastShown=root_cache.hasLastAdsShown=0;AdsPoseReference::source=0;
 RootSegmentWindow cycle{};
 void* reload=RootResolveReload(context);void* container=RootReloadContainer(reload,ammoTemplate&&field<u32>(ammoTemplate,0x3c)==1?&cycle:nullptr);void* normal=container?*(void**)field<u32>(container,8):0;
 void* idle=0;
 if(mcx)idle=mcx_named(context,side?((variant&1)?"ac_MCXSE_zoom_stand_side_alt":"ac_MCXSE_zoom_stand_side_base"):
                                (variant&1)?"ac_MCXSE_zoom_stand_alt":"zoom_still");
 else if(!generic)idle=RootSingleBundle(RootNamedTrigger(context,mk47&&!side?"zoom_normal_still":"zoom_still"));
 u32 kind=AdsPoseReference::Mounted;
 void* animation=generic?AdsPoseReference::genericClip(context,side,overrideIdle,kind,&idle):RootSingleAnimation(idle);
 u32 frame=0;
 if(!rig.revision&&!animation&&normal&&generic&&!side&&!nativeDual&&!overrideIdle)AdsPoseReference::pending=context;
 if(!rig.revision&&AdsPoseReference::pending&&AdsPoseReference::confirmed(actor,weapon,context,skeleton,z)){
  AdsPoseReference::pending=nullptr;
  animation=AdsPoseReference::stable.transition;
  frame=field<unsigned short>(animation,0x3c)-1;
  kind=AdsPoseReference::ConfirmedEndpoint;
 }
 NativeRootEligibilityDebug.reason=5;NativeRootEligibilityDebug.context=(u32)context;NativeRootEligibilityDebug.trigger=(u32)reload;NativeRootEligibilityDebug.bundle=(u32)normal;NativeRootEligibilityDebug.animation=(u32)animation;
 if(!reload||field<void*>(reload,0)!=engine<void*>(0x941408)||field<u32>(reload,0x30)!=2||!normal||field<u8>(normal,0x29)||field<u8>(normal,0x2b)||!animation){++NativeRootPlaybackDebug.targetDenied;return false;}
 PoseMatrix camera,root,mesh;
 u32 mask=SemanticRig::supports(animation,rig)?AdsPoseReference::sample(animation,frame,camera,root,mesh,rig.mesh):0;
 NativeRootEligibilityDebug.reason=6;NativeRootEligibilityDebug.assetMask=mask;
 if(mask!=7){++NativeRootPlaybackDebug.targetDenied;return false;}
 if(rig.revision){
  SemanticRig::Layout after;
  if(!RootReloadProfile(actor,skeleton,after)||after.revision!=rig.revision||!SemanticRig::supports(animation,rig))return false;
 }
 if(!ActionOwnerCapture(root_cache_owner,actor,weapon))return false;
 root_cache.rig=rig;
 root_cache.actor=actor;root_cache.weapon=weapon;root_cache.ammo=ammo;root_cache.context=context;root_cache.skeleton=skeleton;root_cache.pose=pose;root_cache.definition=definition;root_cache_reference_mode=referenceMode;
 root_cache_reference_stance=referenceStance;
 root_cache_reference_override=overrideIdle;AdsPoseReference::source=kind;
 root_cache.sightIdle=kind==AdsPoseReference::ConfirmedEndpoint?nullptr:idle;
 root_cache.sightBranch=field<u32>(context,8)&16u;root_cache.sightStance=field<u32>(context,4);
 root_cache.sightActorEpoch=ActionCoreFrame.facts.actorEpoch;root_cache.sightWeaponEpoch=ActionCoreFrame.facts.weaponEpoch;
 root_cache.relative=PoseMul(PoseMul(mesh,root),PoseInv(camera));root_cache.parkedIdle=nullptr;root_cache.parkedLast=root_cache.parkedMask=0;root_cache.rejectLift=root_cache.parkedHands=false;
 if(generic&&!side&&!nativeDual&&kind==AdsPoseReference::Mounted){
  const auto base=PoseMul(root,PoseInv(camera));
  const auto held=ParkedAds::decide(animation,root_cache.relative,base,!rig.revision,rig.mesh,[&]()->void*{
   void* bundle=DefaultSideRootTransition(NativeAimRoot(context));
   void* clip=AdsPoseReference::transitionClip(bundle);
   if(!clip||field<u8>(bundle,0x29)||field<float>(field<void*>(field<void*>(bundle,4),0),8)!=0||
      !SemanticRig::supports(clip,rig))return nullptr;
   return clip;
  });
  root_cache.parkedLast=held.last;root_cache.parkedMask=held.mask;root_cache.rejectLift=held.rejectLift;
  if(!held.last&&!held.rejectLift){
   const auto paths=rig.revision?AdsArmVisibility::mapped(animation,rig):AdsArmVisibility::fixed(definition);
   if(AdsArmVisibility::hidden(animation,paths,rig.mesh,&base,&root_cache.relative)){
    // Noncanonical layouts allow a root correction only. Decline that
    // correction rather than moving the entire live grip onto a hidden rig.
    if(rig.revision)root_cache.rejectLift=true;
    else {root_cache.parkedHands=true;root_cache.parkedLast=ParkedAds::Last;}
   }
  }
  if(root_cache.parkedLast){root_cache.parkedIdle=animation;root_cache.parkedStorage=GripSpace::layout(animation);}
 }
 MountedAdsMotion::reset(generic&&!rig.revision&&!side&&!nativeDual&&kind==AdsPoseReference::Mounted&&
    !root_cache.parkedIdle&&!root_cache.rejectLift);
 root_cache.valid=1;root_cache.stamp=root_cache.settle=root_cache.levelAt=clock_ms();PresentationTime::Begin(root_cache.visualClock,root_cache.levelAt);root_cache.level=field<u32>(z,0xc);root_cache.from=(float)root_cache.level;root_cache.reversal={};
 RootPoseCount(RootPoseAssetReference);
 NativeRootEligibilityDebug.reason=0;
 ++NativeRootPlaybackDebug.targets;NativeRootPlaybackDebug.targetAnimation=(u32)animation;NativeRootPlaybackDebug.normalTrigger=(u32)reload;NativeRootPlaybackDebug.normalBundle=(u32)normal;NativeRootPlaybackDebug.context=(u32)context;
 return true;
}
// Play may reuse an instance and retain its original trigger. Prove the exact
// returned member before reading its body/trigger; never guess by bundle alone.
static bool RootPlayedMember(void* context,void* bundle,void* instance,void*& actualTrigger){
 if(!context||!bundle||!instance)return false;
 if(!PlaybackInstanceList::ContainsUnique(PlaybackInstanceList::Read(context),instance)||
    field<void*>(instance,8)!=bundle)return false;
 void* trigger=field<void*>(instance,0xc);if(!trigger)return false;
 actualTrigger=trigger;return true;
}
static bool RootDispatch(void* context,void*& selected,void*& playbackTrigger,void*& playbackInstance,RootSegmentWindow* cycle=nullptr){
 void* trigger=RootResolveReload(context);void* child=RootReloadContainer(trigger,cycle);
 if(!trigger||!child){++NativeRootPlaybackDebug.dispatchDenied;return false;}
 u32 begin=field<u32>(child,8),count=(field<u32>(child,12)-begin)/4,index=0;
 // Same rand/count choice as native RandomTrigger. Never change shared assets.
 if(count>1){typedef int (__cdecl* Rand)();index=(u32)(*engine<Rand*>(0x87f5d8))()%count;}
 void* bundle=((void**)begin)[index];float rate=1.0f;
 if(!McxReloadSelection(context,bundle,rate)&&mcx_live(context))bundle=mcx_map(context,bundle);
 typedef void* (__thiscall* Play)(void*,void*,void*,u32,float,float);
 void* instance=engine<Play>(0x7f7a20)(context,child,bundle,8000,-1.0f,rate);
 void* actualTrigger=0;
 if(!ReloadPlaybackResult(context,bundle,instance,actualTrigger)){++NativeRootPlaybackDebug.dispatchDenied;return false;}
 selected=bundle;playbackTrigger=actualTrigger;playbackInstance=instance;
 NativeRootPlaybackDebug.normalTrigger=(u32)trigger;NativeRootPlaybackDebug.normalBundle=(u32)bundle;
 ++NativeRootPlaybackDebug.dispatches;return true;
}
struct RootContinuityDebugData {volatile u32 tailHeld,tailReleased,lastContributing;};
extern "C" RootContinuityDebugData NativeRootContinuityDebug={0};
// Follow the same accepted instance across stage callbacks; never replay a stage.
static bool RootSegmentContributes(void* context){
 RootSessionOwnerValidate();if(!root_reload.actor)return false;
 if(!root_reload.segmented||root_reload.context!=context||root_reload.exiting)return false;
 u32 now=clock_ms();if(now-root_reload.began>62000)return false;
 void* head=context?field<void*>(context,0x60):0;u32 count=context?field<u32>(context,0x64):0;
 if(!head||count>128)return false;
 void* node=field<void*>(head,0),*found=0;float at=0;
 for(u32 i=0;i<count&&node&&node!=head;i++){
  void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(!instance||field<void*>(instance,8)!=root_reload.bundle||field<void*>(instance,0xc)!=root_reload.trigger)continue;
  if(root_reload.instance&&root_reload.instance!=instance)continue;
  float elapsed=field<float>(instance,0x10),weight=field<float>(instance,0x28),seconds=field<float>(root_reload.bundle,0x1c);
  if(!(seconds>=.2f&&seconds<=60&&elapsed>=0&&elapsed<=seconds+.1f&&weight>.00001f&&weight<=1.01f))continue;
  if(root_reload.instance&&elapsed+.05f<root_reload.lastElapsed&&
     !RootSegmentWrap(root_reload.cycle,field<u32>(root_reload.ammo,0x3c),root_reload.lastElapsed,elapsed))return false;
  if(found)return false;found=instance;at=elapsed;
 }
 if(node!=head)return false;
 if(found){root_reload.instance=found;root_reload.lastElapsed=at;return true;}
 // The accepted callback precedes initial native animation creation.
 return !root_reload.instance&&now-root_reload.began<=200;
}
// A native accepted mechanical transaction owns this protection. An input
// packet or Root1 reference cache is not its lifetime/generation authority.
static bool RootMechanicalOwnerReady(void* actor,void* weapon,void* context=0){
 RootSessionOwnerValidate();
 void *ammo=root_reload.ammo,*acceptedContext=root_reload.context,*bundle=root_reload.bundle,*trigger=root_reload.trigger;
 u32 start=root_reload.start,end=root_reload.end;
 if(!NativeRootReloadMode||!actor||actor!=root_reload.actor||weapon!=root_reload.weapon||!AdsReloadEnabledFor(weapon)||
    !ActionOwnerLive(root_reload_owner,actor,weapon)||!LocalInfantryAccess::aliveAndControlled(actor)){RootOwnerTrace(10,1,actor,weapon);return false;}
 void* current=local_actor();void* selected=current?inspect_weapon(current):0;
 if(current!=actor||selected!=weapon||!field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=ammo){RootOwnerTrace(11,2,current,selected);return false;}
 void* ac=field<void*>(weapon,0x1a4);
 bool ready=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)&&field<void*>(ac,4)==acceptedContext&&
  (!context||context==acceptedContext)&&ammo&&(root_reload.segmented||field<u32>(ammo,0x20)==end)&&
  root_reload.actor==actor&&root_reload.weapon==weapon&&root_reload.ammo==ammo&&root_reload.context==acceptedContext&&
  root_reload.start==start&&root_reload.end==end&&root_reload.bundle==bundle&&root_reload.trigger==trigger&&
  ActionOwnerLive(root_reload_owner,actor,weapon);
 if(!ready)RootOwnerTrace(12,3,actor,weapon,ammo?field<u32>(ammo,0x20):0xffffffffu,ammo?field<u32>(ammo,0x3c):0xffffffffu);
 return ready;
}
static bool RootMechanicalContributes(void* context,RootPoseRow* sample=0){
 RootSessionOwnerValidate();if(!root_reload.actor)return false;
 void* head=context?field<void*>(context,0x60):0;u32 count=context?field<u32>(context,0x64):0;
 if(!head||count>128){RootPoseCount(RootPoseListInvalid);return false;}
 void* node=field<void*>(head,0);void* expected=root_reload.bundle;void* expectedInstance=root_reload.instance;void* found=0;
 if(!expected||root_reload.context!=context)return false;
 for(u32 i=0;i<count;i++){
  if(!node||node==head){RootPoseCount(RootPoseListInvalid);return false;}
  void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(expectedInstance&&instance!=expectedInstance)continue;
  if(instance&&field<void*>(instance,8)==expected&&field<void*>(instance,0xc)==root_reload.trigger){
   if(found){RootPoseCount(RootPoseListInvalid);return false;}
   found=instance;
  }
 }
 if(node!=head){RootPoseCount(RootPoseListInvalid);return false;}
 if(!found){RootPoseCount(RootPoseMemberMissing);return false;}
 float elapsed=field<float>(found,0x10),weight=field<float>(found,0x28),seconds=field<float>(expected,0x1c);
 if(sample){sample->instance=(u32)found;sample->elapsedBits=*(u32*)&elapsed;sample->lastElapsedBits=*(u32*)&root_reload.lastElapsed;sample->weightBits=*(u32*)&weight;
  sample->flags|=RootPoseMemberRead;if(field<u8>(found,0x36))sample->flags|=RootPoseSyncMarked;}
 float tail=root_reload.segmented?.1f:2.0f;
 if(!(seconds>=.2f&&seconds<=60&&elapsed>=0&&elapsed<=seconds+tail&&weight>=0&&weight<=1.01f)){RootPoseCount(RootPoseDurationInvalid);return false;}
 u32 state=field<u32>(root_reload.ammo,0x3c);
 if(root_reload.segmented&&root_reload.cycle.begin>0&&clock_ms()-root_reload.began>62000)return false;
 if(root_reload.instance&&elapsed+.05f<root_reload.lastElapsed&&
    !(root_reload.segmented&&RootSegmentWrap(root_reload.cycle,state,root_reload.lastElapsed,elapsed))){
  RootPoseCount(RootPoseElapsedRollback);return false;
 }
 bool ammoLive=root_reload.segmented?(state>=4&&state<=6):state==3;
 // A real newly-created member can have zero initial fade weight. Native
 // ammo can already finish before this active body reaches its first fade.
 // A zero-weight retired/finished member cannot borrow the old receipt.
 if(!(weight>.00001f||(elapsed<seconds&&(ammoLive||field<u8>(found,0x34))))){RootPoseCount(RootPoseWeightInvalid);return false;}
 root_reload.instance=found;root_reload.lastElapsed=elapsed;
 NativeRootContinuityDebug.lastContributing=(u32)found;return true;
}
static bool RootMechanicalMessage(void* trigger,void* context){
 RootSessionOwnerValidate();
 if(root_reload.segmented&&!root_reload.forced)return false; // Hip-start keeps native playback.
 if(!NativeRootReloadMode||!RuntimeConfig.adsReloadEnabled||!root_reload.actor||root_reload.context!=context)return false;
 void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
 if(!RootMechanicalOwnerReady(actor,w,context)||!RootMechanicalContributes(context))return false;
 void* ac=field<void*>(w,0x1a4);if(!ac||field<void*>(ac,4)!=context)return false;
 if(root_reload.segmented){
  if(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941408)||field<u32>(trigger,0x30)!=2)return false;
  ++NativeRootPlaybackDebug.duplicateBlocked;return true;
 }
 if(field<u32>(root_reload.ammo,0x3c)!=3||field<u32>(root_reload.ammo,0x20)!=root_reload.end||(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941408)||field<u32>(trigger,0x30)!=2))return false;
 ++NativeRootPlaybackDebug.duplicateBlocked;return true;
}
static bool RootContextReady(void* actor,void* weapon){
 RootSessionOwnerValidate();
 if(!NativeRootReloadMode||RuntimeConfig.aimMode>2||!root_cache.valid||!RootOwnerBound(actor,weapon)||actor!=root_cache.actor||weapon!=root_cache.weapon||!AdsReloadEnabledFor(weapon))return false;
 void* ac=weapon?field<void*>(weapon,0x1a4):0;void* zoom=weapon?field<void*>(weapon,0x18c):0;
 return zoom&&RootAimLevelAllowed(zoom)&&field<u8>(weapon,0x1cc)&&ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)&&field<void*>(ac,4)==root_cache.context&&reload_ammo(weapon)==root_cache.ammo&&
  field<u32>(actor,0x2b8)==0&&field<void*>(actor,0x288)==root_cache.skeleton&&field<void*>(root_cache.skeleton,4)==root_cache.pose&&field<void*>(root_cache.skeleton,8)==root_cache.definition&&RootCurrentRig(actor,root_cache.skeleton,true);
}
// A native acceptance is not an input-ring event. Prove the current local
// controlled owner directly, then require the exact independently owned asset
// reference tuple before committing playback. Ordinary input keeps its gate.
static bool RootAcceptedStartReady(void* actor,void* weapon,void* ammo,bool reference){
 if(!actor||!weapon||!ammo||!LocalInfantryAccess::aliveAndControlled(actor))return false;
 void* current=local_actor();void* selected=current?inspect_weapon(current):0;
 if(current!=actor||selected!=weapon||!field<u8>(weapon,0x1cc)||field<u32>(actor,0x2b8)||reload_ammo(weapon)!=ammo)return false;
 void* ac=field<void*>(weapon,0x1a4);void* zoom=field<void*>(weapon,0x18c);void* skeleton=field<void*>(actor,0x288);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||!field<void*>(ac,4)||!zoom||!RootAimLevelAllowed(zoom)||!RootCurrentRig(actor,skeleton,reference))return false;
 return !reference||(root_cache.valid&&root_cache.actor==actor&&root_cache.weapon==weapon&&root_cache.ammo==ammo&&
  root_cache.context==field<void*>(ac,4)&&root_cache.skeleton==skeleton&&root_cache.pose==field<void*>(skeleton,4)&&
  root_cache.definition==field<void*>(skeleton,8)&&ActionOwnerLive(root_cache_owner,actor,weapon));
}
static bool RootKeepCompletedZoom(void* zoom){
 return ReloadAcceptedZoomGuard(zoom)>0;
}
// Visual reload may outlive an intentionally short native ammo transaction.
// This does not extend or synthesize ammo/fire permission.
static bool RootPresentationLive(void* context=0){
 RootSessionOwnerValidate();
 void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
 if(!RootMechanicalOwnerReady(actor,w,context))return false;
 u32 state=field<u32>(root_reload.ammo,0x3c);
 // A segmented ammo sequence may use a single non-looping visual clip.
 // State 2 can recur while that same ADS-started clip is still playing.
 // Require the original live member, never grant it a loop or bind a new one.
 if(state==2&&root_reload.segmented&&!root_reload.cycle.begin){
  if(!root_reload.forced||root_reload.exiting||!root_reload.instance||
     !RootMechanicalContributes(root_reload.context))return false;
  return root_reload.lastElapsed<root_reload.seconds&&field<float>(root_reload.instance,0x28)>.00001f;
 }
 return (root_reload.segmented?(state<=1||(state==2&&root_reload.cycle.begin>0)||(state>=4&&state<=6)):(state<=1||state==3))&&
  RootMechanicalContributes(root_reload.context);
}
static bool RootNativeTimerShape(u32 ticks,float seconds){
 // X273/E181: the native 30Hz timer can accept positive sub-tick reloads.
 // Never invent a tick or change the ammo transaction; unknown zero-tick durations stay native.
 return ticks<=100000&&seconds>=.001f&&seconds<=60&&(ticks||seconds<.033333334f);
}
static bool RootAdsSightProof(void*,void*,u32&,int&,u32*);
static bool RootKeepZoom(void* zoom){
 int accepted=ReloadAcceptedZoomGuard(zoom);if(accepted>=0)return accepted!=0;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!RootPrepare(actor,weapon)||!RootContextReady(actor,weapon)||zoom!=field<void*>(weapon,0x18c))return false;
 void* a=root_cache.ammo;u32 state=field<u32>(a,0x3c);void* temp=field<void*>(a,0x4c);
 if(!temp)return false;
 if(root_cache.rig.revision&&state>=2&&state<=4){
  u32 proof=0;int status=0;
  if(RootAdsSightProof(actor,weapon,proof,status,nullptr))return false;
 }
 if(field<u32>(temp,0x3c)==1){
  if(root_reload.segmented&&RootPresentationLive())return true;
  if(state!=2)return false;
  RootSegmentWindow cycle{};
  void* trigger=RootResolveReload(root_cache.context);void* container=RootReloadContainer(trigger,&cycle);
  return container&&field<u32>(container,12)-field<u32>(container,8)==4&&RootNativeTimerShape(field<u32>(temp,0x10),field<float>(temp,0xc));
 }
 if((state!=2&&state!=3)||field<u32>(temp,0x3c)!=0)return false;
 u32 ticks=field<u32>(temp,0x10);float seconds=field<float>(temp,0xc);
 if(!RootNativeTimerShape(ticks,seconds))return false;
 bool empty=false;ReloadPathNative legacy={0};
 // Private-resource legacy routes retain their existing ownership and playback.
 if(reload_empty(a,empty)&&reload_path_named(weapon,empty,false,true,legacy))return false;
 return true;
}
struct RootAcceptanceDebugData {volatile u32 calls,reason,actor,weapon,ammo,start,state,tempType,ticks,secondsBits,commit,end;};
extern "C" RootAcceptanceDebugData NativeRootAcceptanceDebug={0};
#include "AdsSightRuntime.h"
#include "ReloadParts.h"
static void RootNativeAccepted(void* actor,void* weapon,void* ammo,u32 start){
 RootSessionOwnerValidate();
 SegmentedObserve(actor,weapon,ammo,1,start);
 ++NativeRootAcceptanceDebug.calls;NativeRootAcceptanceDebug.reason=1;
 NativeRootAcceptanceDebug.actor=(u32)actor;NativeRootAcceptanceDebug.weapon=(u32)weapon;NativeRootAcceptanceDebug.ammo=(u32)ammo;NativeRootAcceptanceDebug.start=start;
 NativeRootAcceptanceDebug.state=NativeRootAcceptanceDebug.tempType=NativeRootAcceptanceDebug.ticks=NativeRootAcceptanceDebug.secondsBits=NativeRootAcceptanceDebug.commit=NativeRootAcceptanceDebug.end=0;
 if(!NativeRootReloadMode||!RootAcceptedStartReady(actor,weapon,ammo,false)||!AdsReloadEnabledFor(weapon)){RootPoseCount(RootPoseAcceptOwner);return;}
 void* segmentedTemplate=field<void*>(ammo,0x4c);
 if(segmentedTemplate&&field<u32>(segmentedTemplate,0x3c)==1){
  u32 state=field<u32>(ammo,0x3c);NativeRootAcceptanceDebug.state=state;NativeRootAcceptanceDebug.tempType=1;
  if(!RootPrepare(actor,weapon,true)||!RootAcceptedStartReady(actor,weapon,ammo,true)||state<4||state>6){NativeRootAcceptanceDebug.reason=3;RootPoseCount(RootPoseAcceptPrepare);return;}
  if(root_reload.segmented&&root_reload.actor==actor&&root_reload.weapon==weapon&&root_reload.ammo==ammo&&root_reload.context==root_cache.context&&RootSegmentContributes(root_cache.context)){NativeRootAcceptanceDebug.reason=2;return;}
  // A late stage alone cannot manufacture a new visual transaction.
  if(state!=4){NativeRootAcceptanceDebug.reason=3;return;}
  RootSegmentWindow cycle{};
  void* trigger=RootResolveReload(root_cache.context);void* container=RootReloadContainer(trigger,&cycle);
  if(!container||field<u32>(container,12)-field<u32>(container,8)!=4){NativeRootAcceptanceDebug.reason=6;return;}
  void* bundle=*(void**)field<u32>(container,8);u32 forced=field<u32>(field<void*>(weapon,0x18c),0xc)!=0;
  u32 sightProof=0;int sightEntry=0;const bool scoped=forced&&RootAdsSightProof(actor,weapon,sightProof,sightEntry);
  if(scoped&&root_cache.rig.revision)return;
  // ADS-start did not create the normal instance inside the R6 creation gap.
  // Reuse the established ordinary presentation dispatch once, not per stage.
  void* context=root_cache.context;void* skeleton=root_cache.skeleton;void* pose=root_cache.pose;void* definition=root_cache.definition;
  u32 acceptedEnd=field<u32>(ammo,0x20);void* instance=0;
  if(forced&&!RootDispatch(context,bundle,trigger,instance,&cycle)){NativeRootAcceptanceDebug.reason=6;RootOwnerTrace(7,0,actor,weapon);root_reload.actor=0;RootPoseCount(RootPoseAcceptDispatch);return;}

  void* actualTrigger=0;
  if(!ActionOwnerCapture(root_reload_owner,actor,weapon)||!RootAcceptedStartReady(actor,weapon,ammo,true)||
     root_cache.context!=context||root_cache.skeleton!=skeleton||root_cache.pose!=pose||root_cache.definition!=definition||
     field<u32>(ammo,0x3c)!=state||field<u32>(ammo,0x20)!=acceptedEnd||
     (forced&&(!RootPlayedMember(context,bundle,instance,actualTrigger)||actualTrigger!=trigger))){
   RootOwnerTrace(6,0,actor,weapon);root_reload.actor=0;ActionOwnerClear(root_reload_owner);RootPoseCount(RootPoseAcceptCapture);return;
  }
  root_reload.sightSwitch.duration=0;root_reload.zoomSeam.duration=0;root_reload.entryEpoch=AdsPoseReference::aimEpoch;root_reload.exitEpoch=0;root_reload.rigRevision=root_cache.rig.revision;root_reload.actor=actor;root_reload.weapon=weapon;root_reload.ammo=ammo;root_reload.context=root_cache.context;
  root_reload.start=start;root_reload.end=field<u32>(ammo,0x20);root_reload.ticks=0;root_reload.seconds=field<float>(bundle,0x1c);
  root_reload.bundle=bundle;root_reload.trigger=trigger;root_reload.began=clock_ms();PresentationTime::Begin(root_reload.enterClock,root_reload.began);root_reload.exiting=0;root_reload.hasPresented=0;
  root_reload.segmented=1;root_reload.cycle=cycle;root_reload.instance=instance;root_reload.lastElapsed=0;root_reload.forced=forced;root_reload.zoomKeep=forced;root_reload.sightSince=root_reload.began;root_reload.sightProof=scoped?sightProof:0;root_reload.sightEntry=root_reload.sightStatus=sightEntry;
  root_reload.sightPending=root_reload.zoomKeep&&!scoped&&RootSightRetryable(sightEntry);
  root_reload.enterHas=root_cache.hasLastShown&&clock_ms()-root_cache.lastShownAt<=100&&field<u32>(field<void*>(weapon,0x18c),0xc);
  if(root_reload.enterHas)root_reload.enterRelative=root_cache.lastShown;
  RootCaptureReloadEntryAim();
  ++NativeRootReloadDebug.starts;NativeRootAcceptanceDebug.reason=0;RootPoseCount(RootPoseAccepted);return;
 }
 if(root_reload.actor==actor&&root_reload.weapon==weapon&&root_reload.ammo==ammo&&root_reload.start==start&&field<u32>(ammo,0x3c)==3&&field<u32>(ammo,0x20)==root_reload.end){NativeRootAcceptanceDebug.reason=2;RootPoseCount(RootPoseAcceptedDuplicate);return;}
 root_reload.segmented=0;root_reload.cycle={};root_reload.instance=0;root_reload.lastElapsed=0;root_reload.forced=0;
 RootOwnerTrace(5,0,actor,weapon,field<u32>(ammo,0x20),field<u32>(ammo,0x3c));root_reload.actor=0;NativeRootAcceptanceDebug.reason=3;NativeRootAcceptanceDebug.state=field<u32>(ammo,0x3c);
 if(!RootPrepare(actor,weapon,true)||!RootAcceptedStartReady(actor,weapon,ammo,true)||reload_ammo(weapon)!=ammo||field<u32>(ammo,0x3c)!=3){++NativeRootReloadDebug.missing;RootPoseCount(RootPoseAcceptPrepare);return;}
 void* temp=field<void*>(ammo,0x4c);NativeRootAcceptanceDebug.reason=4;NativeRootAcceptanceDebug.tempType=temp?field<u32>(temp,0x3c):0xffffffff;if(!temp||field<u32>(temp,0x3c))return;
 u32 ticks=field<u32>(temp,0x10),end=field<u32>(ammo,0x20),commit=field<u32>(ammo,0x1c);float seconds=field<float>(temp,0xc);
 NativeRootAcceptanceDebug.reason=5;NativeRootAcceptanceDebug.ticks=ticks;NativeRootAcceptanceDebug.secondsBits=*(u32*)&seconds;NativeRootAcceptanceDebug.commit=commit;NativeRootAcceptanceDebug.end=end;
 if(!RootNativeTimerShape(ticks,seconds)||end-start!=ticks||commit-start>ticks){RootPoseCount(RootPoseAcceptTimer);return;}
 void* context=root_cache.context;void* skeleton=root_cache.skeleton;void* pose=root_cache.pose;void* definition=root_cache.definition;
 u32 sightProof=0;int sightEntry=0;const bool scoped=RootAdsSightProof(actor,weapon,sightProof,sightEntry);
 if(scoped&&root_cache.rig.revision)return;
 NativeRootAcceptanceDebug.reason=6;void* bundle=0;void* playbackTrigger=0;void* instance=0;if(!RootDispatch(context,bundle,playbackTrigger,instance)){RootPoseCount(RootPoseAcceptDispatch);return;}
 McxReloadTimingRead(weapon,ammo,start,ticks,commit,end,seconds);
 void* actualTrigger=0;
 if(!ActionOwnerCapture(root_reload_owner,actor,weapon)||!RootAcceptedStartReady(actor,weapon,ammo,true)||
    root_cache.context!=context||root_cache.skeleton!=skeleton||root_cache.pose!=pose||root_cache.definition!=definition||
    field<void*>(ammo,0x4c)!=temp||field<u32>(ammo,0x3c)!=3||field<u32>(ammo,0x20)!=end||field<u32>(ammo,0x1c)!=commit||
    !RootPlayedMember(context,bundle,instance,actualTrigger)||actualTrigger!=playbackTrigger){
  RootOwnerTrace(6,0,actor,weapon);root_reload.actor=0;ActionOwnerClear(root_reload_owner);RootPoseCount(RootPoseAcceptCapture);return;
 }
 NativeRootAcceptanceDebug.reason=0;
 root_reload.sightSwitch.duration=0;root_reload.zoomSeam.duration=0;root_reload.entryEpoch=AdsPoseReference::aimEpoch;root_reload.exitEpoch=0;root_reload.rigRevision=root_cache.rig.revision;root_reload.actor=actor;root_reload.weapon=weapon;root_reload.ammo=ammo;root_reload.context=root_cache.context;
 NativeRootPlaybackDebug.levelAtStart=field<u32>(field<void*>(weapon,0x18c),0xc);
 root_reload.start=start;root_reload.end=end;root_reload.ticks=ticks;root_reload.seconds=seconds;root_reload.bundle=bundle;root_reload.trigger=playbackTrigger;root_reload.instance=instance;root_reload.began=clock_ms();PresentationTime::Begin(root_reload.enterClock,root_reload.began);root_reload.exiting=0;root_reload.hasPresented=0;root_reload.enterHas=root_cache.hasLastShown&&clock_ms()-root_cache.lastShownAt<=100&&field<u32>(field<void*>(weapon,0x18c),0xc);if(root_reload.enterHas)root_reload.enterRelative=root_cache.lastShown;
 root_reload.zoomKeep=field<u32>(field<void*>(weapon,0x18c),0xc)!=0;
 root_reload.sightSince=root_reload.began;root_reload.sightProof=scoped?sightProof:0;root_reload.sightEntry=root_reload.sightStatus=sightEntry;
 root_reload.sightPending=root_reload.zoomKeep&&!scoped&&RootSightRetryable(sightEntry);
 RootCaptureReloadEntryAim();
 if(seconds<.2f)++NativeRootVisualDebug.shortAccepted;
 ++NativeRootReloadDebug.starts;NativeRootReloadDebug.weapon=(u32)weapon;NativeRootReloadDebug.ammo=(u32)ammo;RootPoseCount(RootPoseAccepted);
}
static bool root_aim_down;
// Track player intent separately from the temporary Root1 pose reference.
// Click input is observed before native dispatch; held/hybrid input is consumed
// only after HoldInput has computed its final aim_held value.
static void RootZoomIntentInput(void* ring,void* packet,void* actor,bool edge,bool held){
 void* weapon=actor?inspect_weapon(actor):0;void* zoom=weapon?field<void*>(weapon,0x18c):0;
 bool valid=ring&&packet&&actor&&weapon&&zoom&&!field<u32>(ring,0x38)&&field<u8>(weapon,0x1cc)&&
  field<float>(packet,13*4)<=.5f&&!other_selection(packet,0)&&!quick_movement_active(actor)&&!EquipmentReloadBlockedFor(actor,weapon);
 if(!valid){root_reload.zoomKeep=ModernReloadState.zoomKeep=0;return;}
 bool root=root_reload.actor==actor&&root_reload.weapon==weapon;
 bool modern=ModernReloadState.actor==actor&&ModernReloadState.weapon==weapon;
 if(held){
  if(root)root_reload.zoomKeep=aim_held!=0;
  if(modern)ModernReloadState.zoomKeep=aim_held!=0;
 }else if(RuntimeConfig.aimMode==0&&edge){
  u32 count=zoom_level_count(zoom),level=field<u32>(zoom,0xc);
  if(count<2||level>=count){if(root)root_reload.zoomKeep=0;if(modern)ModernReloadState.zoomKeep=0;return;}
  u32 wanted=level+1<count;
  if(root)root_reload.zoomKeep=wanted;
  if(modern)ModernReloadState.zoomKeep=wanted;
 }
}
static void ReloadZoomUserExit(void* zoom){
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!weapon||!zoom||zoom!=field<void*>(weapon,0x18c))return;
 if(root_reload.actor==actor&&root_reload.weapon==weapon)root_reload.zoomKeep=0;
 if(ModernReloadState.actor==actor&&ModernReloadState.weapon==weapon)ModernReloadState.zoomKeep=0;
}
// Root input is independent of lens magnification. Probe only here, never
// from the renderer or during the first reload/ADS animation sample.
static void RootRigInput(void* actor,u32 now){
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x2b8)){
  SemanticRig::clear();return;
 }
 SemanticRig::Layout ignored;
 SemanticRig::observe(actor,field<void*>(actor,0x288),ignored,now);
}
extern "C" bool __cdecl RootReloadInput(void* ring,void* packet,void* actor){
 bool down=packet&&field<float>(packet,31*4)>.5f;bool edge=down&&!root_aim_down;root_aim_down=down;
 RootZoomIntentInput(ring,packet,actor,edge,false);
 void* weapon=actor?inspect_weapon(actor):0;
 if(root_cache.actor&&(!RootOwnerBound(actor,weapon)||actor!=root_cache.actor||weapon!=root_cache.weapon))root_cache.valid=0;
 if(RuntimeConfig.aimMode!=0)return false; // existing HybridAimStep owns the gesture
 if(!RootPresentationLive()||actor!=root_reload.actor||!ring||!packet||field<u32>(ring,0x38)||
    !field<u8>(weapon,0x1cc)||field<float>(packet,13*4)>.5f||other_selection(packet,0)||quick_movement_active(actor))return false;
 void* zoom=field<void*>(weapon,0x18c);void* temp=zoom?field<void*>(zoom,0x20):0;
 if(!temp||field<u32>(temp,8)!=31||field<u32>(temp,0x1c)-field<u32>(temp,0x18)!=8)return false;
 if(edge){engine<EventMethod>(0x6070e0)(zoom,7);++NativeRootReloadDebug.toggles;
  if(field<u32>(root_reload.ammo,0x3c)!=3)++NativeRootVisualDebug.postAmmoToggles;}
 return true;
}
static void RootHybridReloadApply(void* ring,void* packet,void* actor){
 if(RuntimeConfig.aimMode&&RuntimeConfig.aimMode<=2)RootZoomIntentInput(ring,packet,actor,false,true);
 if(!RuntimeConfig.aimMode||RuntimeConfig.aimMode>2||!ring||!packet||field<u32>(ring,0x38)||!RootPresentationLive()||actor!=root_reload.actor)return;
 void* weapon=root_reload.weapon;
 if(field<float>(packet,13*4)>.5f||other_selection(packet,0)||quick_movement_active(actor))return;
 void* zoom=field<void*>(weapon,0x18c);void* temp=zoom?field<void*>(zoom,0x20):0;
 if(!temp||field<u32>(temp,8)!=31||field<u32>(temp,0x1c)-field<u32>(temp,0x18)!=8)return;
 u32 before=field<u32>(zoom,0xc),desired=aim_held?1:0;
 if(before==desired)return;
 // Consume the existing Hybrid result, never run a second gesture state machine.
 engine<EventMethod>(0x6070e0)(zoom,7);
 if(field<u32>(zoom,0xc)!=before){++NativeRootReloadDebug.toggles;if(field<u32>(root_reload.ammo,0x3c)!=3)++NativeRootVisualDebug.postAmmoToggles;}
}
static bool RootReloadEvent(void* zoom,u32 event){return (event==7||event==8)&&RootPresentationLive()&&zoom==field<void*>(root_reload.weapon,0x18c)&&zoom_level_count(zoom)==2;}
static bool RootSkeletonProfile(void* skeleton,bool allowDirectHands){
 return skeleton&&SemanticRig::fixedAllowed(local_actor(),skeleton,allowDirectHands);
}
// Extract only twist around camera-space sight Z; keep the existing small swing.
// Translation is supplied afterwards, so the sight center does not orbit the camera.
#include "ReloadPresentationPolicy.h"
extern "C" volatile u32 NativeArmEnvelopeMode=1;
struct ArmEnvelopeDebug {volatile u32 calls,limited,invalid,gainBits,beforeBits,afterBits;};
extern "C" ArmEnvelopeDebug NativeArmEnvelopeDebug={0};
static bool RootArmDistance(const u8* pose,const PoseMatrix& camera,const PoseMatrix& root,float& distance,void* definition){
 if(!pose||!PoseRigid(camera)||!PoseRigid(root))return false;
 PoseMatrix inverseCamera=PoseInv(camera);float best=100;
 // For a resolved rig follow only its proven collar-to-wrist paths.
 const auto& rig=root_cache.rig;
 const bool mapped=rig.revision!=0;
 if(mapped&&(!definition||definition!=root_cache.definition))return false;
 bool measured=false;
 for(u32 side=0;side<2;side++){
  PoseMatrix parent=root;float previous[3]={0,0,0};
  const auto& arm=rig.arms[side];
  const u32 first=side?FirstPersonRig::Right:FirstPersonRig::Left;
  const u32 length=mapped?arm.count:FirstPersonRig::ArmSlots;
  const u32 mask=mapped||!definition?FirstPersonRig::FullArm:FirstPersonRig::armMask(definition,first);
  if(length>SemanticRig::MaxArm||!mask)return false;
  float armBest=100;
  bool complete=true;
  u32 parentSlot=FirstPersonRig::Root;
  for(u32 n=0;n<length;n++){
   if(!mapped&&!(mask&(1u<<n)))continue;
   const u32 bone=mapped?arm.slot[n]:first+n;
   if(mapped&&bone>=rig.count)return false;
   if(definition&&field<unsigned short>(definition,bone*36+6)!=parentSlot)return false;
   parentSlot=bone;
   PoseMatrix local;
   for(u32 j=0;j<16;j++)local.a[j]=*(const float*)(pose+bone*72+j*4);
   if(!PoseRigid(local)){complete=false;break;}
   parent=PoseMul(local,parent);
   if(!n)continue;
   PoseMatrix relative=PoseMul(parent,inverseCamera);
   float point[3]={relative.a[12],relative.a[13],relative.a[14]};
   if(n>=2){
    float v[3],den=0,dot=0;for(u32 j=0;j<3;j++){v[j]=point[j]-previous[j];den+=v[j]*v[j];dot+=previous[j]*v[j];}
    float t=den>.00000001f?-dot/den:0;if(t<0)t=0;if(t>1)t=1;
    float squared=0;for(u32 j=0;j<3;j++){float x=previous[j]+t*v[j];squared+=x*x;}
    if(squared<armBest)armBest=squared;
   }
   for(u32 j=0;j<3;j++)previous[j]=point[j];
  }
  // Never retain the healthy prefix of a broken chain. The opposite
  // arm is independent and can still constrain the optional correction.
  if(complete&&length>=3&&armBest<best){best=armBest;measured=true;}
 }
 if(!measured)return false;
 distance=PoseSqrt(best);return distance>=0&&distance<10;
}
static PoseMatrix RootArmInterpolate(const PoseMatrix& raw,const PoseMatrix& corrected,float gain){
 PoseMatrix p=PoseFromQuat(PoseSlerp(PoseFromMatrix(raw),PoseFromMatrix(corrected),gain));
 for(u32 j=0;j<3;j++)p.a[12+j]=raw.a[12+j]+gain*(corrected.a[12+j]-raw.a[12+j]);return p;
}
// Only the small ADS-relative presentation offset is eased. The native
// reload layer, equipment parts and free hand keep their original clock.
static PoseMatrix RootReloadEdge(const PoseMatrix& aim,const PoseMatrix& target,
                                 const PoseMatrix& previous,float ageMs,float dtMs,float elapsed,float duration,float rate,float blendMs){
 if(!(duration>0&&elapsed>=0&&elapsed<=duration+2.f&&rate>0&&rate<=20&&blendMs>0))return target;
 // Reserve the middle half of even a short reload for the authored motion.
 const float quarter=250.f*duration/rate;
 const float window=blendMs*2.5f<450.f?blendMs*2.5f:450.f;
 const float edge=quarter<window?quarter:window;
 // A longer return eases saturated depth before the native layer fades.
 const float tail=blendMs*3.f<540.f?blendMs*3.f:540.f;
 const float release=quarter<tail?quarter:tail;
 const float left=(duration-elapsed)*1000.f/rate;
 if(left<release)return RootArmInterpolate(aim,target,RootSmooth(left/release));
 if(ageMs<edge&&elapsed*1000.f<quarter*rate&&dtMs>=0&&dtMs<=100){
  if(dtMs==0)return previous;
  // Decay the lag continuously; no history is carried into the body.
  const float lag=(edge*.125f)*RootSmooth(1-ageMs/edge);
  return RootArmInterpolate(previous,target,dtMs/(dtMs+lag));
 }
 return target;
}
static bool RootArmSafeFraction(const u8* pose,const PoseMatrix& camera,const PoseMatrix& raw,const PoseMatrix& corrected,float minimum,float& low,void* definition){
 low=0;float high=1;
 for(u32 n=0;n<6;n++){
  const float mid=(low+high)*.5f;float distance;
  const PoseMatrix trial=RootArmInterpolate(raw,corrected,mid);
  if(!RootArmDistance(pose,camera,trial,distance,definition))return false;
  if(distance>=minimum)low=mid;else high=mid;
 }
 return true;
}
static bool RootArmNearLimitWithGain(const u8* pose,const PoseMatrix* camera,const PoseMatrix* raw,PoseMatrix* corrected,float& appliedGain){
 if(!NativeArmEnvelopeMode||!RuntimeConfig.adsReloadAntiClipEnabled)return false;
 ++NativeArmEnvelopeDebug.calls;float before=0,after=0,gain=1;
 if(!camera||!raw||!corrected||!RootArmDistance(pose,*camera,*raw,before,root_cache.definition)||
    !RootArmDistance(pose,*camera,*corrected,after,root_cache.definition)){
  ++NativeArmEnvelopeDebug.invalid;return false;
 }
 NativeArmEnvelopeDebug.beforeBits=*(u32*)&before;NativeArmEnvelopeDebug.afterBits=*(u32*)&after;NativeArmEnvelopeDebug.gainBits=*(u32*)&gain;
 // Do not attempt to repair an already-near native pose or normal distant arms.
 if(before<=.12f||after>=.12f)return false;
 float low;
 if(!RootArmSafeFraction(pose,*camera,*raw,*corrected,.12f,low,root_cache.definition)){++NativeArmEnvelopeDebug.invalid;return false;}
 float risk=(.12f-after)/.04f;if(risk>1)risk=1;risk=RootSmooth(risk);
 gain=1-risk*(1-low);PoseMatrix limited=RootArmInterpolate(*raw,*corrected,gain);
 if(!PoseRigid(limited)){++NativeArmEnvelopeDebug.invalid;return false;}
 *corrected=limited;appliedGain=gain;
 NativeArmEnvelopeDebug.gainBits=*(u32*)&gain;++NativeArmEnvelopeDebug.limited;return true;
}
extern "C" bool __cdecl RootArmNearLimit(const u8* pose,const PoseMatrix* camera,const PoseMatrix* raw,PoseMatrix* corrected){
 float gain=1;
 return RootArmNearLimitWithGain(pose,camera,raw,corrected,gain);
}
struct ArmContinuityState {u32 stamp;float gain;PresentationTime::State visualClock;};
static ArmContinuityState arm_continuity={0,1};
static void RootArmContinuityReset(u32 now){arm_continuity.stamp=now;arm_continuity.gain=1;PresentationTime::Begin(arm_continuity.visualClock,now,display_scope.serial,DisplayPoseCanEvaluate());}
struct ArmContinuityDebug {volatile u32 frames,smoothed,exitBypassed,targetBits,gainBits,deltaMs;};
extern "C" ArmContinuityDebug NativeArmContinuityDebug={0};
static bool RootArmGainAdvanceFractional(float* gain,float target,float deltaMs){
 if(!gain||!(*gain>=0&&*gain<=1)||!(target>=0&&target<=1))return false;
 if(!(deltaMs>=0))return false;if(deltaMs>50)deltaMs=50;
 // Attack and recovery are private display policy, never ammo or input timing.
 float tau=target<*gain?40.0f:120.0f;
 *gain+=(target-*gain)*(float)deltaMs/(tau+(float)deltaMs);return *gain>=0&&*gain<=1;
}
extern "C" bool __cdecl RootArmGainAdvance(float* gain,float target,u32 deltaMs){return RootArmGainAdvanceFractional(gain,target,(float)deltaMs);}
static void RootArmTemporalLimit(const u8* pose,const PoseMatrix& camera,const PoseMatrix& raw,PoseMatrix& corrected,u32 now){
 if(!RuntimeConfig.adsReloadAntiClipEnabled){RootArmContinuityReset(now);return;}
 ++NativeArmContinuityDebug.frames;float delta=PresentationTime::Step(arm_continuity.visualClock,now,display_scope.serial,DisplayPoseCanEvaluate());arm_continuity.stamp=now;
 if(delta>50)delta=50;float target=1;PoseMatrix trial=corrected;
 RootArmNearLimitWithGain(pose,&camera,&raw,&trial,target);
 if(!NativeArmEnvelopeMode){arm_continuity.gain=1;return;}
 if(!RootArmGainAdvanceFractional(&arm_continuity.gain,target,delta)){arm_continuity.gain=1;return;}
 NativeArmContinuityDebug.targetBits=*(u32*)&target;NativeArmContinuityDebug.gainBits=*(u32*)&arm_continuity.gain;NativeArmContinuityDebug.deltaMs=(u32)(int)delta;
 if(arm_continuity.gain<.99999f){corrected=RootArmInterpolate(raw,corrected,arm_continuity.gain);++NativeArmContinuityDebug.smoothed;}
}
struct ArmMovementLimitDebug {volatile u32 calls,capped,beforeBits,afterBits;};
extern "C" ArmMovementLimitDebug NativeArmMovementLimitDebug={0};
extern "C" bool __cdecl RootArmMovementCap(const PoseMatrix* full,const PoseMatrix* limited,PoseMatrix* output){
 if(!full||!limited||!output||!PoseRigid(*full)||!PoseRigid(*limited))return false;
 ++NativeArmMovementLimitDebug.calls;float delta[3],squared=0;
 for(u32 j=0;j<3;j++){delta[j]=limited->a[12+j]-full->a[12+j];squared+=delta[j]*delta[j];}
 float distance=PoseSqrt(squared);NativeArmMovementLimitDebug.beforeBits=*(u32*)&distance;
 *output=*limited;
 // Cap the complete extra rigid rotation, not only camera-space XYZ.
 u32 angleBudget=RuntimeConfig.adsReloadAntiClipAngleCapMilliDegrees;
 if(!angleBudget){for(u32 i=0;i<3;i++)for(u32 j=0;j<3;j++)output->a[i*4+j]=full->a[i*4+j];}
 else {
  PoseQuat a=PoseFromMatrix(*full),b=PoseFromMatrix(*limited);
  float dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;if(dot<0)dot=-dot;
  float angle=2*PoseAcos(dot),cap=(float)angleBudget*.00001745329252f;
  if(angle>cap){PoseMatrix rotation=PoseFromQuat(PoseSlerp(a,b,cap/angle));for(u32 i=0;i<3;i++)for(u32 j=0;j<3;j++)output->a[i*4+j]=rotation.a[i*4+j];}
 }
 float plane=PoseSqrt(delta[0]*delta[0]+delta[1]*delta[1]);
 float planeCap=(float)RuntimeConfig.adsReloadAntiClipPlaneMm*.001f,depthCap=(float)RuntimeConfig.adsReloadAntiClipDepthMm*.001f;
 float factor=plane>planeCap&&plane>0?planeCap/plane:1;
 output->a[12]=full->a[12]+factor*delta[0];output->a[13]=full->a[13]+factor*delta[1];
 float depth=delta[2]>depthCap?depthCap:delta[2]<-depthCap?-depthCap:delta[2];
 output->a[14]=full->a[14]+depth;
 float after=PoseSqrt((factor*delta[0])*(factor*delta[0])+(factor*delta[1])*(factor*delta[1])+depth*depth);
 NativeArmMovementLimitDebug.afterBits=*(u32*)&after;
 if(factor<1||delta[2]>depthCap||delta[2]<-depthCap)++NativeArmMovementLimitDebug.capped;
 return PoseRigid(*output);
}
enum class RootReloadSidePose { None, Full, Main, ParkedMain };
struct RootReloadPoseOutput {PoseMatrix shown,pure,aim;u32 now,level;};
static void RootRememberReloadPose(void* actor,void* weapon,const RootReloadPoseOutput& output,bool side){
 if(root_reload.actor==actor&&root_reload.weapon==weapon&&!root_reload.exiting){
  root_reload.presented=output.shown;root_reload.hasPresented=1;root_reload.presentedSide=side;
 }
 root_cache.lastShown=output.shown;root_cache.lastShownAt=output.now;root_cache.hasLastShown=1;
 root_cache.hasLastShownAim=output.level>0;
 if(root_cache.hasLastShownAim)root_cache.lastShownAim=output.aim;
 root_cache.hasLastAdsShown=output.level&&!root_reload.exiting;
 if(root_cache.hasLastAdsShown)root_cache.lastAdsShown=output.pure;
}
#include "AdsReloadGrip.h"
static void __cdecl RootLocalApplyCore(void* skeleton,void* actor,u32 caller,bool returnToMain,
                                     RootReloadSidePose* sidePose,RootReloadPoseOutput* deferredPose,AdsReloadGrip::Entry* grip){
 if(sidePose)*sidePose=RootReloadSidePose::None;
 if(!DisplayPoseCanEvaluate())return;

 RootPoseRow row={0};row.call=(u32)_InterlockedIncrement(&root_pose_calls);row.skeleton=(u32)skeleton;row.clockMs=clock_ms();row.actor=(u32)actor;row.rootBorrowActive=(u32)root_temporary.active;
 if(root_temporary.active)row.flags|=RootPoseBorrowAtEntry;
 if(RuntimeConfig.adsReloadAntiClipEnabled)row.flags|=RootPoseAntiClipOn;
 if(!RuntimeConfig.adsReloadAntiClipEnabled){RootArmContinuityReset(row.clockMs);
  if(root_reload.enterAdsHas)root_reload.enterRelative=root_reload.enterAdsRelative;else root_reload.enterHas=0;}
 RootSessionOwnerValidate();
 if(!NativeRootReloadMode||!RuntimeConfig.adsReloadEnabled||RuntimeConfig.aimMode>2||caller!=(u32)RootHierarchyReturnAddress||!actor||
   field<u32>(actor,0x2b8)!=0||field<void*>(actor,0x288)!=skeleton||!RootCurrentRig(actor,skeleton,false)){++NativeRootReloadDebug.denied;RootPoseCount(RootPoseProfile);return;}
 void* weapon=inspect_weapon(actor);void* ammo=reload_ammo(weapon);void* zoom=weapon?field<void*>(weapon,0x18c):0;void* ac=weapon?field<void*>(weapon,0x1a4):0;
 row.weapon=(u32)weapon;
 if(!weapon||!field<u8>(weapon,0x1cc)||!ammo||!zoom||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||!RootAimLevelAllowed(zoom)||!AdsReloadEnabledFor(weapon)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseWeaponContext);return;}
 u8* pose=field<u8*>(skeleton,4);row.pose=(u32)pose;void* defs=field<void*>(skeleton,8);void* ctx=field<void*>(ac,4);u32 now=row.clockMs,level=field<u32>(zoom,0xc),state=field<u32>(ammo,0x3c);
 row.context=(u32)ctx;row.instance=(u32)root_reload.instance;row.zoomLevel=level;row.ammoState=state;
 bool ownerReady=RootMechanicalOwnerReady(actor,weapon,ctx);if(ownerReady)row.flags|=RootPoseOwnerReady;
 bool accepted=ownerReady&&RootMechanicalContributes(ctx,&row);
 if(accepted)row.flags|=RootPoseMechanicalAccepted;
 if(root_reload.segmented)row.flags|=RootPoseSegmented;
 u32 acceptedStart=root_reload.start,acceptedEnd=root_reload.end;void* acceptedInstance=root_reload.instance;
 if(!accepted&&!RootOwnerBound(actor,weapon)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseNoBoundOwner);return;}
 SegmentedObserve(actor,weapon,ammo,2,0);
 if(!RootPrepare(actor,weapon,accepted)){RootPosePublish(row,RootPoseReferenceUnavailable);return;}
 const auto rig=root_cache.rig;
 row.reference=root_cache.relative;row.referenceSource=root_cache.valid?AdsPoseReference::source:0;if(root_cache.valid)row.flags|=RootPoseReferenceValid;
 PoseMatrix camera,root,mesh;
 for(u32 j=0;j<16;j++){camera.a[j]=field<float>(pose,j*4);root.a[j]=field<float>(pose,72+j*4);mesh.a[j]=field<float>(pose,rig.mesh*72+j*4);}
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(mesh)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseRawInvalid);return;}
 if(root_cache.actor!=actor||root_cache.weapon!=weapon||root_cache.ammo!=ammo||root_cache.context!=ctx||root_cache.skeleton!=skeleton||root_cache.pose!=pose||root_cache.definition!=defs){
  root_cache.actor=actor;root_cache.weapon=weapon;root_cache.ammo=ammo;root_cache.context=ctx;root_cache.skeleton=skeleton;root_cache.pose=pose;root_cache.definition=defs;
  root_cache.hasLastShown=root_cache.hasLastAdsShown=0;root_cache.valid=0;root_cache.settle=now;root_cache.from=(float)level;root_cache.reversal={};root_cache.level=level;root_cache.levelAt=now;PresentationTime::Begin(root_cache.visualClock,now,display_scope.serial,DisplayPoseCanEvaluate());RootArmContinuityReset(now);
 }
 const DisplayHistory::Key key={actor,weapon,ctx,skeleton,pose,defs,root_cache.sightActorEpoch,
    root_cache.sightWeaponEpoch,rig.revision,rig.mesh,rig.count,display_scope.thread};
 const bool mainLayers=!default_side.owns&&!side_temporary.active;
 const bool mainView=mainLayers&&!root_reload.segmented;
 const auto& history=DisplayHistory::history;
 const bool fresh=mainView&&DisplayHistory::recent(key,now,AdsPoseReference::aimEpoch);
 const bool sameAction=fresh&&history.last.action==acceptedStart&&history.last.instance==acceptedInstance;
 float rate=0;
 float mix=RootMix(now,rate);
 const bool zoomChanged=root_cache.level!=level;
 const bool continuing=accepted&&mainView&&history.valid&&DisplayHistory::same(history.last.key,key)&&
    history.last.instance==acceptedInstance&&history.last.action==acceptedStart&&now-history.last.stamp<=80;
 if(zoomChanged){
  root_reload.sightSwitch.duration=0;
  // A zoom edge invalidates pose history but not our own phase derivative.
  root_reload.zoomSeam.duration=0;
  root_cache.reversal.reverse(mix,continuing?rate:0,180.f);
  root_cache.from=mix;root_cache.level=level;root_cache.levelAt=now;root_cache.settle=now;PresentationTime::Begin(root_cache.visualClock,now,display_scope.serial,DisplayPoseCanEvaluate());}
 PoseMatrix gun=PoseMul(mesh,root),relative=PoseMul(gun,PoseInv(camera));
 row.flags|=RootPoseRawRigid;row.rawRelative=row.shownRelative=relative;
 // The ADS reference is the verified idle asset for this sight, never the currently
 // mixed native pose. A short ammo transaction or missed visual receipt can
 // leave a HIP reload sample here while the HUD/FOV are still ADS.
 if(state!=0)root_cache.settle=now;
 if(!root_reload.segmented&&root_reload.actor==actor&&root_reload.weapon==weapon&&field<u32>(ammo,0x20)!=root_reload.end){RootOwnerTrace(2,0,actor,weapon,field<u32>(ammo,0x20),state);root_reload.actor=0;root_reload.exiting=0;root_reload.hasPresented=0;root_cache.settle=now;}
 bool live=accepted&&root_cache.valid&&ActionOwnerLive(root_cache_owner,actor,weapon)&&root_reload.actor==actor&&root_reload.weapon==weapon&&root_reload.ammo==ammo&&(root_reload.segmented||(state==3&&field<u32>(ammo,0x20)==root_reload.end));
 float alpha=0;
 if(live)alpha=mix;
 else if(ownerReady&&root_reload.actor==actor&&root_reload.weapon==weapon&&root_cache.valid&&(root_reload.segmented?state<=6:(state<=1&&field<u32>(ammo,0x20)==root_reload.end))){
  if(!root_reload.exiting&&RootMechanicalContributes(ctx)){
   alpha=mix;++NativeRootContinuityDebug.tailHeld;++NativeRootVisualDebug.postAmmoFrames;
  }else{
   if(!root_reload.exiting){root_reload.exiting=1;root_reload.exitAt=now;PresentationTime::Begin(root_reload.exitClock,now,display_scope.serial,DisplayPoseCanEvaluate());
    if(root_reload.hasPresented)root_reload.exitRelative=root_reload.presented;
    root_reload.exitTangent.span=0;
    if(sameAction&&level&&root_reload.hasPresented&&!root_reload.presentedSide&&
       (!RuntimeConfig.adsReloadAntiClipEnabled||arm_continuity.gain>=.99999f)&&
       AdsPoseReference::nearPose(history.last.shown,root_reload.exitRelative)){
     root_reload.exitTangent.capture(history.previous,history.last.shown,history.interval,(float)RootReloadBlendMs(),(float)(now-history.last.stamp));
     root_reload.exitEpoch=AdsPoseReference::aimEpoch;
    }
    ++NativeRootContinuityDebug.tailReleased;}
   alpha=(root_reload.hasPresented?1.0f:mix)*(1-RootSmooth(PresentationTime::Elapsed(root_reload.exitClock,now,display_scope.serial,DisplayPoseCanEvaluate())/(float)RootReloadBlendMs()));
   // Retire only after the visible endpoint, not an early coarse tick. A
   // fault/suspend watchdog still bounds this display-only receipt.
   if((now-root_reload.exitAt>=RootReloadBlendMs()&&root_reload.exitClock.elapsed>=RootReloadBlendMs())||now-root_reload.exitAt>RootReloadBlendMs()+1000){RootOwnerTrace(3,0,actor,weapon,field<u32>(ammo,0x20),state);root_reload.actor=0;root_reload.exiting=0;root_cache.settle=now;alpha=0;}
  }
 }
 // A different skeleton can appear inside the same mechanical session.
 // Never carry the previous presentation across that change.
 if(root_reload.actor==actor&&root_reload.weapon==weapon&&root_reload.rigRevision!=rig.revision){
  RootPosePublish(row,RootPoseReferenceUnavailable);return;
 }
 if(rig.revision&&(returnToMain||(root_reload.actor==actor&&root_reload.weapon==weapon&&(root_reload.sightProof||root_reload.sightPending)))){
  RootPosePublish(row,RootPoseReferenceUnavailable);return;
 }
 // The SIDE display bridge owns this exit, while native receipt retirement
 // above remains independent of the native ammo/instance clocks.
 if(DefaultSideTailTakeOver(skeleton,actor,caller)){RootArmContinuityReset(now);return;}
 // On re-entry the display LOD can switch before the blend clock has
 // advanced. Do not leak one frame of the full-model reload into that view.
 const bool hiddenEntry=alpha==0&&root_cache.parkedHands&&level>0&&live&&!root_reload.exiting&&
    (!DefaultSideMechanicalPresentation(ctx)||DefaultSidePresentationKeepsScope());
 if((!(alpha>0&&alpha<=1)&&!hiddenEntry)||!root_cache.valid){
  RootArmContinuityReset(now);
  PoseMatrix trial;
  const PoseMatrix* shownRoot=&root;
 if(MountedAdsMotion::plan.status!=MountedAdsMotion::Status::Off&&mainLayers&&level>0&&state<=1&&
     !ownerReady&&!accepted&&root_cache.valid&&field<u32>(ctx,0x64)>1&&
     (field<u32>(ctx,8)&~1u)==4&&!DefaultSidePresentationOwns()&&
     !GestureOwnsPresentation()&&!GenericHolsterDisplayOwns(actor,weapon)){
   const float dz=MountedAdsMotion::correction(MountedAdsMotion::plan,ctx,root_cache.sightIdle,root_cache.relative,relative.a[14]);
   if(dz!=0&&SideZoomLodNativeMainPoseCompatible(actor)&&ActionOwnerLive(root_cache_owner,actor,weapon)&&
      root_cache.valid&&root_cache.context==ctx&&root_cache.pose==pose&&root_cache.skeleton==skeleton&&
      root_cache.definition==defs&&field<u32>(ctx,4)==root_cache.sightStance&&
      field<void*>(weapon,0x18c)==zoom&&field<u32>(zoom,0xc)>0&&DisplayMatrixEqual(pose,camera)&&
      DisplayMatrixEqual(pose+72,root)&&DisplayMatrixEqual(pose+54*72,mesh)){
    trial=root;AdsActionDepth::translate(trial,camera,dz);
    if(DisplayLocalsPublish(skeleton,pose,defs,RootBytesHash(pose,70*72),1,1,&trial)){
     shownRoot=&trial;relative.a[14]+=dz;row.shownRelative=relative;row.flags|=RootPoseOutputWritten;
    }
   }
  }
  root_cache.lastShown=relative;root_cache.lastShownAt=now;root_cache.hasLastShown=1;
 root_cache.hasLastShownAim=level>0&&root_cache.valid;
  if(root_cache.hasLastShownAim){
   root_cache.lastShownAim=root_cache.relative;
   if(default_side.owns&&!DefaultSidePresentationKeepsScope())
    root_cache.hasLastShownAim=DefaultSideReference(ctx,&root_cache.lastShownAim);
  }
  if(mainView&&level&&!accepted&&state<=1&&!root_reload.exiting)
   DisplayHistory::stage(key,now,AdsPoseReference::aimEpoch,0,nullptr,camera,mesh,root,*shownRoot,relative,relative);
  // Locomotion and recoil can seed display continuity but never become
  // a pure reload anchor, even when a mounted offset was removed.
  root_cache.hasLastAdsShown=0;
  if(root_reload.actor==actor&&root_reload.weapon==weapon&&!root_reload.exiting){root_reload.presented=relative;root_reload.hasPresented=1;root_reload.presentedSide=false;}
  row.alphaBits=*(u32*)&alpha;RootPosePublish(row,shownRoot==&root?RootPoseAlphaZero:RootPoseWritten);
  return;
 }
 const bool mechanicalSide=DefaultSideMechanicalPresentation(ctx)&&DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&!DefaultSidePresentationKeepsScope();
 const bool mechanicalMain=returnToMain&&accepted&&!root_reload.exiting&&level>0&&
  ctx==default_side.contract.context&&DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&
  DefaultSidePresentationKeepsScope()&&DefaultSidePresentationPhase()==1;
 // Remembering SIDE does not authorize the parked MAIN mesh as a root
 // target. Stage the matching idle only with its own LOD transaction.
 if(root_cache.rejectLift&&!mechanicalSide){RootPosePublish(row,RootPoseReferenceUnavailable);return;}
 if(root_cache.parkedIdle&&!mechanicalSide){
 if(level>0&&accepted&&!root_reload.exiting&&!side_temporary.active&&!GestureOwnsPresentation()&&
     (mechanicalMain||SideZoomLodNativeMainPoseCompatible(actor))&&!GenericHolsterDisplayOwns(actor,weapon)&&
     ScopedReloadPresentation::publish(skeleton,actor,true)){
   AdsReloadGrip::resetHistory();
   root_cache.hasLastShown=root_cache.hasLastAdsShown=0;
   root_reload.zoomSeam.duration=0;root_reload.sightSwitch.duration=0;
   if(!mechanicalMain)root_reload.hasPresented=0;
   if(mechanicalMain&&sidePose)*sidePose=RootReloadSidePose::ParkedMain;
  }
  return;
 }
 if(rig.revision&&(mechanicalSide||mechanicalMain))return;
 if((mechanicalSide||mechanicalMain)&&!DefaultSideMechanicalBatchReady(skeleton,pose)){++NativeRootReloadDebug.denied;return;}
 // During the native zoom delay, the ADS reference can precede its model.
 // Leave that frame to the native pose until the scoped model is visible.
 if(!mechanicalSide&&!mechanicalMain&&level>0&&!SideZoomLodNativeMainPoseCompatible(actor)){
  RootPosePublish(row,RootPoseReferenceUnavailable);return;
 }
 PoseMatrix adsReference=root_cache.relative,sideReference=PoseIdentity(),hipReference=PoseIdentity();
 if(mechanicalSide&&(!DefaultSideReference(ctx,&sideReference)||!DefaultSideHipReference(ctx,&hipReference))){++NativeRootReloadDebug.denied;return;}
 if(mechanicalSide)adsReference=hipReference;
 else if(!rig.revision)DefaultSideReference(ctx,&adsReference);
 if(root_reload.sightSwitch.duration>0)
  root_reload.sightSwitch.apply(adsReference,now,root_cache.sightBranch,
    live&&level>0&&!default_side.owns&&!mechanicalSide&&!mechanicalMain&&!root_reload.exiting);
 PoseMatrix desired;if(!RootReloadDesired(adsReference,relative,desired)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseRollInvalid);return;}
 row.alphaBits=*(u32*)&alpha;if(root_reload.exiting)row.flags|=RootPoseExiting;
 const float sidePhase=mechanicalSide?DefaultSidePresentationPhase():0;
 const bool scopeTransition=mechanicalMain||(mechanicalSide&&DefaultSidePresentationSeparateScope()&&
  (sidePhase>.5f||DefaultSidePendingScopeHandoff()));
 PoseMatrix aimBasis=mechanicalSide?sideReference:adsReference;
 if(mechanicalSide){
  desired=SideReloadReferenceMap(desired,hipReference,sideReference);
  // Bring the mechanical correction to the same MAIN endpoint as the scoped
  // model while the full model follows the authored transition.
  if(sidePhase>.5f&&scopeTransition&&!root_cache.parkedIdle&&!root_cache.rejectLift){
   PoseMatrix endpoint,mainDesired;
   if(!DefaultSideAssetReference(1,endpoint)||!RootReloadDesired(root_cache.relative,relative,mainDesired)){
    RootPosePublish(row,RootPoseReferenceUnavailable);return;
   }
   const PoseMatrix mainAtPhase=SideReloadReferenceMap(mainDesired,endpoint,sideReference);
   const float mainBlend=(sidePhase-.5f)*2;
   desired=RootArmInterpolate(desired,mainAtPhase,mainBlend);
   aimBasis=RootArmInterpolate(aimBasis,SideReloadReferenceMap(root_cache.relative,endpoint,sideReference),mainBlend);
  }
 }
 // Limit the mechanical offset only after mapping onto the visible sight.
 // Entry, reversal and exit interpolate this goal on their existing clocks.
 desired.a[14]=AdsActionDepth::goal(aimBasis.a[14],desired.a[14]);
 const float priorAge=root_reload.enterClock.elapsed;
 const float enterElapsed=PresentationTime::Elapsed(root_reload.enterClock,now,display_scope.serial,DisplayPoseCanEvaluate());
 // Keep the pre-entry target separate from the published pose. Feeding
 // an already faded position back into the fade makes it frame-rate dependent.
 const bool edgeEligible=live&&level>0&&alpha==1.f&&!mechanicalSide&&!mechanicalMain&&
    !root_reload.segmented&&!root_reload.exiting&&!root_reload.enterRebase&&
    !default_side.owns&&root_reload.instance&&root_reload.bundle;
 if(edgeEligible&&sameAction&&history.last.filtered&&root_reload.hasPresented&&!root_reload.presentedSide&&
    root_cache.hasLastAdsShown&&root_cache.hasLastShownAim&&now-root_cache.lastShownAt<=100&&
    AdsPoseReference::nearPose(root_cache.lastShownAim,aimBasis)){
  desired=RootReloadEdge(aimBasis,desired,history.last.goal,enterElapsed,
    enterElapsed-priorAge,root_reload.lastElapsed,field<float>(root_reload.bundle,0x1c),
    field<float>(root_reload.instance,0x38),(float)RootReloadBlendMs());
 }
 const PoseMatrix edgeGoal=desired;
 ActionInertia::Tangent tangent={};
 if(edgeEligible&&fresh&&root_reload.entryEpoch==AdsPoseReference::aimEpoch&&root_reload.enterHas&&!root_reload.enterAdsHas&&enterElapsed<RootReloadBlendMs()){
  if(sameAction)tangent=history.last.tangent;
  else if(!history.last.instance&&!root_reload.hasPresented&&AdsPoseReference::nearPose(history.last.shown,root_reload.enterRelative))
  {
   const float lead=(float)(now-history.last.stamp)-enterElapsed;
   tangent.capture(history.previous,history.last.shown,history.interval,(float)RootReloadBlendMs(),lead>0?lead:0);
  }
 }
 // Apply the finite correction in camera space before the arm envelope.
 // Once selected, retain the same anti-clip ordering for the whole entry,
 // even if the velocity term itself ends earlier than the blend.
 const bool inertialEntry=tangent.span>0;
 if(inertialEntry){
  desired=RootArmInterpolate(root_reload.enterRelative,desired,RootSmooth(enterElapsed/(float)RootReloadBlendMs()));
  tangent.offset(desired,enterElapsed);
 }
 if(root_reload.exiting&&root_reload.hasPresented){
  desired=root_reload.exitRelative;
  if(mainView&&level&&root_reload.exitEpoch==AdsPoseReference::aimEpoch)
   root_reload.exitTangent.offset(desired,root_reload.exitClock.elapsed);
  ++NativeRootVisualDebug.exitAnchorFrames;
 }
 PoseMatrix solved=PoseMul(PoseInv(mesh),PoseMul(desired,camera));
 if(!PoseRigid(solved)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseSolveInvalid);return;}
 PoseMatrix corrected=PoseFromQuat(PoseSlerp(PoseFromMatrix(root),PoseFromMatrix(solved),alpha));
 for(u32 j=0;j<3;j++)corrected.a[12+j]=root.a[12+j]+alpha*(solved.a[12+j]-root.a[12+j]);
 // A rapid zoom edge can also interrupt the original 180 ms entry
 // blend. Carry only its small discontinuity, before anti-clip correction.
 if(live&&continuing&&!mechanicalSide&&!mechanicalMain&&!root_reload.enterRebase&&
    (zoomChanged||(sameAction&&root_reload.zoomSeam.duration>0))){
  PoseMatrix target=PoseMul(PoseMul(mesh,corrected),PoseInv(camera));
  if(zoomChanged)SightInertia::beginReload(root_reload.zoomSeam,history.last.shown,target,history.last.stamp,now);
  if(SightInertia::apply(root_reload.zoomSeam,target,now)&&root_reload.zoomSeam.duration>0)
   corrected=PoseMul(PoseInv(mesh),PoseMul(target,camera));
 }else root_reload.zoomSeam.duration=0;
 PoseMatrix pureAds=corrected;
 // exitRelative is already the actual limited pose: do not limit it twice.
 if(root_reload.exiting){++NativeArmContinuityDebug.exitBypassed;RootArmContinuityReset(now);}
 else if(RuntimeConfig.adsReloadAntiClipEnabled&&NativeArmEnvelopeMode){
  RootArmTemporalLimit(pose,camera,root,corrected,now);
 }
 // Carry the remaining entry blend as a local offset from its original aim
 // reference. An absolute SIDE anchor cannot be used on a scoped MAIN pose.
 const bool rebaseEntry=scopeTransition||root_reload.enterRebase;
 const bool entryBlending=(!mainView||root_reload.entryEpoch==AdsPoseReference::aimEpoch)&&
  !inertialEntry&&!root_reload.exiting&&enterElapsed<RootReloadBlendMs()&&
  (!rebaseEntry||root_reload.enterAimKnown);
 if(root_reload.enterHas&&entryBlending){
  PoseMatrix nextRelative=PoseMul(PoseMul(mesh,corrected),PoseInv(camera));
  const PoseMatrix entry=rebaseEntry?SideReloadReferenceMap(root_reload.enterRelative,root_reload.enterAim,aimBasis):root_reload.enterRelative;
  PoseMatrix joined=RootArmInterpolate(entry,nextRelative,RootSmooth(enterElapsed/(float)RootReloadBlendMs()));
  corrected=PoseMul(PoseInv(mesh),PoseMul(joined,camera));
 }
 if(root_reload.enterAdsHas&&entryBlending){
  PoseMatrix nextRelative=PoseMul(PoseMul(mesh,pureAds),PoseInv(camera));
  const PoseMatrix entry=rebaseEntry?SideReloadReferenceMap(root_reload.enterAdsRelative,root_reload.enterAim,aimBasis):root_reload.enterAdsRelative;
  PoseMatrix joined=RootArmInterpolate(entry,nextRelative,RootSmooth(enterElapsed/(float)RootReloadBlendMs()));
  pureAds=PoseMul(PoseInv(mesh),PoseMul(joined,camera));
 }
 if(!root_reload.exiting){
  if(!RuntimeConfig.adsReloadAntiClipEnabled||!NativeArmEnvelopeMode)corrected=pureAds;
  else if(!RuntimeConfig.adsReloadAntiClipPlaneMm&&!RuntimeConfig.adsReloadAntiClipDepthMm&&!RuntimeConfig.adsReloadAntiClipAngleCapMilliDegrees)corrected=pureAds;
  else {
   PoseMatrix fullRelative=PoseMul(PoseMul(mesh,pureAds),PoseInv(camera));
   PoseMatrix limitedRelative=PoseMul(PoseMul(mesh,corrected),PoseInv(camera)),cappedRelative;
   if(RootArmMovementCap(&fullRelative,&limitedRelative,&cappedRelative)){
    cappedRelative.a[14]=AdsActionDepth::withExtra(aimBasis.a[14],fullRelative.a[14],cappedRelative.a[14]);
    corrected=PoseMul(PoseInv(mesh),PoseMul(cappedRelative,camera));
   }
   else {corrected=pureAds;RootArmContinuityReset(now);}
  }
 }
 // Reject only the extra limiter if the pure target is still usable.
 if(!PoseRigid(corrected)||PoseSafety::unsafe(camera,root,corrected,mesh)){
  RootArmContinuityReset(now);
  if(!PoseRigid(pureAds)||PoseSafety::unsafe(camera,root,pureAds,mesh)){
   ++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseOutputInvalid);return;
  }
  corrected=pureAds;
 }
 const u32 splitParts=accepted&&level>0&&!rig.revision&&!mechanicalMain&&!mechanicalSide&&
  !default_side.owns&&!root_reload.exiting&&!GestureOwnsPresentation()&&!GenericHolsterDisplayOwns(actor,weapon)?
  ReloadParts::select(actor,weapon,root_reload.instance,root_reload.start):0;
 // Resource sampling may have rebuilt the reference. Recheck the current
 // local hierarchy tuple and independent identities before borrowing Root1.
 if(accepted&&!RootMechanicalOwnerReady(actor,weapon,ctx)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseFinalOwner);return;}
 void* finalActor=local_actor();void* finalWeapon=finalActor?inspect_weapon(finalActor):0;
 if(finalActor!=actor||finalWeapon!=weapon||!ActionOwnerLive(root_cache_owner,actor,weapon)||!root_cache.valid||
    root_cache.actor!=actor||root_cache.weapon!=weapon||root_cache.ammo!=ammo||root_cache.context!=ctx||
    root_cache.skeleton!=skeleton||root_cache.pose!=pose||root_cache.definition!=defs||field<void*>(actor,0x288)!=skeleton||
    field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=defs||field<void*>(weapon,0x1a4)!=ac||
    field<void*>(ac,4)!=ctx||reload_ammo(weapon)!=ammo||!field<u8>(weapon,0x1cc)||
    (accepted&&(root_reload.actor!=actor||root_reload.weapon!=weapon||root_reload.ammo!=ammo||root_reload.context!=ctx||
      root_reload.start!=acceptedStart||root_reload.end!=acceptedEnd||root_reload.instance!=acceptedInstance||
      field<u32>(ammo,0x3c)!=state||(!root_reload.segmented&&field<u32>(ammo,0x20)!=acceptedEnd)||
      !ActionOwnerLive(root_reload_owner,actor,weapon)||!RootMechanicalContributes(ctx)))){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseFinalTuple);return;}
 if(rig.revision&&(!RootCurrentRig(actor,skeleton,true)||rig.revision!=root_cache.rig.revision)){
  RootPosePublish(row,RootPoseFinalTuple);return;
 }
 if(_InterlockedCompareExchange(&root_temporary.active,1,0)){++NativeRootReloadDebug.denied;RootPosePublish(row,RootPoseBorrowBusy);return;}
 typedef u32 (__stdcall* ThreadId)();root_temporary.thread=(*engine<ThreadId*>(0x87f104))();root_temporary.traceCall=row.call;root_temporary.skeleton=skeleton;root_temporary.pose=pose;root_temporary.definition=defs;root_temporary.bones=rig.count;
 for(u32 j=0;j<16;j++)root_temporary.original[j]=root.a[j];
 root_temporary.beforeHash=RootBytesHash(pose+72,64);root_temporary.mechanicalHash=RootBytesHash(pose+144,(root_temporary.bones-2)*72);
 PoseMatrix arm[AdsReloadGrip::Count];
 root_temporary.gripMask=!rig.revision&&grip&&accepted&&!mechanicalMain&&SideZoomLodHasDisplayedFullModel(actor)&&
  AdsReloadGrip::apply(grip,actor,weapon,ctx,pose,alpha,camera,corrected,now,arm)?static_cast<u8>(grip->mask):0;
 if(!root_temporary.gripMask)AdsReloadGrip::resetHistory();
 if(root_temporary.gripMask)for(u32 b=0;b<AdsReloadGrip::Count;++b)if(root_temporary.gripMask&(1u<<b))for(u32 j=0;j<16;++j){
  float& value=*(float*)(pose+(AdsReloadGrip::First+b)*72+j*4);
  root_temporary.originalArm[b].a[j]=value;value=arm[b].a[j];
 }
 root_temporary.partMask=splitParts?ReloadParts::apply(pose,mesh,splitParts,root_temporary.originalParts):0;
 for(u32 j=0;j<16;j++)*(float*)(pose+72+j*4)=corrected.a[j];
 const auto result=mechanicalMain?RootReloadSidePose::Main:
  mechanicalSide&&accepted&&!root_reload.exiting?RootReloadSidePose::Full:RootReloadSidePose::None;
 if(sidePose)*sidePose=result;

 const PoseMatrix invCamera=PoseInv(camera);
 const PoseMatrix shown=PoseMul(PoseMul(mesh,corrected),invCamera);
 const RootReloadPoseOutput output={shown,level&&!root_reload.exiting?PoseMul(PoseMul(mesh,pureAds),invCamera):shown,aimBasis,now,level};
 if(mainView&&result==RootReloadSidePose::None&&live&&!root_reload.exiting)
  DisplayHistory::stage(key,now,AdsPoseReference::aimEpoch,acceptedStart,acceptedInstance,
                        camera,mesh,root,corrected,shown,edgeGoal,tangent,edgeEligible);
 if(deferredPose&&result!=RootReloadSidePose::None)*deferredPose=output;
 else RootRememberReloadPose(actor,weapon,output,mechanicalSide);
 ++NativeRootReloadDebug.applied;NativeRootReloadDebug.weapon=(u32)weapon;NativeRootReloadDebug.ammo=(u32)ammo;NativeRootReloadDebug.level=level;
 NativeRootReloadDebug.alphaBits=*(u32*)&alpha;NativeRootReloadDebug.context=(u32)ctx;NativeRootReloadDebug.definition=(u32)defs;
 NativeRootReloadDebug.rootBeforeHash=root_temporary.beforeHash;NativeRootReloadDebug.mechanicalBeforeHash=root_temporary.mechanicalHash;
 row.rootBorrowActive=1;row.flags|=RootPoseOutputWritten;row.shownRelative=output.shown;RootPosePublish(row,RootPoseWritten);
}
static void RootLocalRestoreOwned(void* skeleton){
 if(!root_temporary.active)return;
 typedef u32 (__stdcall* ThreadId)();
 if(root_temporary.thread!=(*engine<ThreadId*>(0x87f104))()||skeleton!=root_temporary.skeleton){RootPoseCount(RootPoseRestoreMismatch);return;}
 u8* pose=(u8*)root_temporary.pose;
 if(field<void*>(skeleton,4)==pose&&field<void*>(skeleton,8)==root_temporary.definition&&field<u32>(skeleton,0x14)==root_temporary.bones){
  for(u32 j=0;j<16;j++)*(float*)(pose+72+j*4)=root_temporary.original[j];
  if(root_temporary.gripMask)for(u32 b=0;b<AdsReloadGrip::Count;++b)if(root_temporary.gripMask&(1u<<b))for(u32 j=0;j<16;++j)
   *(float*)(pose+(AdsReloadGrip::First+b)*72+j*4)=root_temporary.originalArm[b].a[j];
  if(root_temporary.partMask)ReloadParts::restore(pose,root_temporary.partMask,root_temporary.originalParts);
  ++NativeRootReloadDebug.restored;const u32 values[]={RootBytesHash(pose+72,64),RootBytesHash(pose+144,(root_temporary.bones-2)*72)};
  NativeRootReloadDebug.rootRestoredHash=values[0];NativeRootReloadDebug.mechanicalAfterHash=values[1];
  RootPoseBoundarySnapshot(skeleton,RootPoseRestored,0,0,values);
 }else {++NativeRootReloadDebug.restoreFailed;RootPoseCount(RootPoseRestoreMismatch);}
 _InterlockedExchange(&root_temporary.active,0);
}
#include "McxMirrorPresentation.h"
#include "AuthoredOpticRender.h"
static bool BoltFallbackMechanical(void*);
static bool DefaultSideReloadMechanical(void* context){
 return default_side.owns&&DefaultSideLive()&&root_reload.actor==default_side.actor&&root_reload.weapon==default_side.weapon&&
  root_reload.context==context&&!root_reload.exiting&&RootMechanicalContributes(context)&&
  RootMechanicalOwnerReady(default_side.actor,default_side.weapon,context);
}
static bool DefaultSideMechanicalPresentation(void* context){return BoltFallbackMechanical(context)||DefaultSideReloadMechanical(context);}
#include "DefaultSidePresentation.h"
#include "BoltFallbackPresentation.h"
#include "BoltAimPresentation.h"
#include "ScopedReloadPresentation.h"
namespace VaultPresentation {static void postBlend(void*,void*,u32);}
namespace SwimPresentation {static bool postBlend(void*,void*,u32);}
namespace SwimEntryHolster {
 static bool apply(void*,void*,u32);
 static void remember(void*,void*,u32);
 static void finishPalette(void*);
}
static void __cdecl RootLocalApply(void* skeleton,void* actor,u32 caller){
 if(SwimEntryHolster::apply(skeleton,actor,caller))return;
 if(SwimPresentation::postBlend(skeleton,actor,caller))return;
 // Only a missing generic idle can request a pre-writer endpoint sample.
 if(AdsPoseReference::pending&&actor&&actor==local_actor()&&caller==(u32)RootHierarchyReturnAddress&&
    DisplayPoseCanEvaluate()&&display_scope.skeleton==skeleton&&field<void*>(actor,0x288)==skeleton&&
    RootSkeletonProfile(skeleton)&&!GestureOwnsPresentation()){
  void* weapon=inspect_weapon(actor);
  if(weapon&&RootOwnerBound(actor,weapon)&&WeaponProfileIndex(weapon)<0&&
     !GenericHolsterDisplayOwns(actor,weapon)){
   void* ac=field<void*>(weapon,0x1a4);
   void* ctx=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)?field<void*>(ac,4):0;
   if(ctx==AdsPoseReference::pending)
    AdsPoseReference::observe(actor,weapon,ctx,skeleton,DefaultSideZoomComponent(weapon),reload_ammo(weapon),clock_ms());
  }
 }
 u32 boltRawHash=BoltFallbackRawHash(skeleton,actor,caller);
 GenericHolsterObserve(skeleton,actor,caller);
 DefaultSideTailBegin(skeleton,actor,caller);
 const bool sideOwner=actor&&actor==default_side.actor&&!field<u32>(actor,0x2b8)&&
  field<void*>(actor,0x288)==skeleton&&DisplayPoseCanEvaluate()&&display_scope.skeleton==skeleton&&
  caller==(u32)RootHierarchyReturnAddress&&!default_side.presentationOnly&&!SlideSideDefaultOwns();
 const bool scopeContext=sideOwner&&DefaultSidePresentationOwns()&&DefaultSidePresentationSeparateScope();
 const bool holsterOwns=scopeContext&&GenericHolsterDisplayOwns(actor,default_side.weapon);
 const bool pairContext=scopeContext&&!GestureOwnsPresentation()&&!holsterOwns;
 const bool keepScope=pairContext&&DefaultSidePresentationKeepsScope();
 const bool pairedSide=pairContext&&!keepScope;
 const bool fullPair=pairContext&&SideZoomLodHasFullModelPair(actor);
 bool boltFull=false;
 bool boltCarried=BoltAimApply(skeleton,actor,caller,boltFull,ScopedReloadPresentation::applyCarry,ReloadParts::align);
 if(boltCarried&&boltFull){
  const bool alreadyFull=SideZoomLodMechanicalHud(actor);
  const bool scopeHandoff=DefaultSidePendingScopeHandoff();
  if(!SideZoomLodShowMechanicalModel(actor)){
   DisplayLowerRestore(skeleton);DisplaySideRestore(skeleton);boltCarried=false;
  }else if(!alreadyFull){
   default_side.hudRefresh=true;
   if(scopeHandoff)default_side.needsSync=true;
  }
 }
 bool boltSideSample=false;
 const bool boltPublished=boltCarried||ScopedReloadPresentation::applyBolt(skeleton,actor,caller)||
  BoltFallbackApply(skeleton,actor,caller,&boltSideSample,ReloadParts::align);
 if(boltPublished&&root_reload.sightProof&&actor==root_reload.actor)
  root_reload.sightStatus=bf2oe_ads_sight::PresentationBlocked;
 if(!boltPublished&&ScopedReloadPresentation::apply(skeleton,actor,caller)){
  AdsReloadGrip::resetHistory();return;
 }
 bool retargeted=false;
 RootReloadSidePose reloadPose=RootReloadSidePose::None;
 RootReloadPoseOutput deferredPose;
 if(!boltPublished){
  auto* grip=AdsReloadGrip::prepare(actor,skeleton);
  retargeted=DefaultSideRetarget(skeleton,actor,caller);
  RootLocalApplyCore(skeleton,actor,caller,keepScope&&fullPair,&reloadPose,&deferredPose,grip);
 }
 const bool blockedReloadModel=scopeContext&&!pairContext&&!boltPublished&&
  (reloadPose==RootReloadSidePose::Full||
   (DefaultSidePresentationKeepsScope()&&SideZoomLodHasFullModelPair(actor)));
 if(blockedReloadModel){
  // A competing presentation can veto the paired model. Return this
  // candidate before another pose layer or the hierarchy consumes it.
  RootLocalRestoreOwned(skeleton);
  reloadPose=RootReloadSidePose::None;
 }
 McxMirrorApply(skeleton,actor,caller);DefaultSideTailRemember(skeleton,actor,caller,boltPublished);
 const bool parkedMain=reloadPose==RootReloadSidePose::ParkedMain;
 bool parkedCommitted=false;
 const bool mechanicalFull=reloadPose==RootReloadSidePose::Full;
 const bool requirePair=pairedSide&&!retargeted&&!mechanicalFull&&!boltPublished;
 // During a missed HIP-entry sample, keep the already matched full model
 // and gun pose. A MAIN-origin attempt gets its own fresh SIDE pair or
 // continues with the previously displayed MAIN pair.
 bool held=requirePair&&fullPair&&DefaultSideHoldModelPose(skeleton,actor,true,false);
 if(blockedReloadModel&&!holsterOwns){
  const bool full=SideZoomLodHasDisplayedFullModel(actor);
  if(full||SideZoomLodHasDisplayedScopeModel(actor))held=DefaultSideHoldModelPose(skeleton,actor,full,true);
 }
 const bool aligned=!held&&DefaultSideDisplay(skeleton,actor,caller,requirePair,boltCarried);
 if(requirePair&&!held&&!aligned){
  const bool full=SideZoomLodHasDisplayedFullModel(actor);
  if(full||SideZoomLodHasDisplayedScopeModel(actor))held=DefaultSideHoldModelPose(skeleton,actor,full,true);
 }
 bool rememberReload=mechanicalFull&&!pairContext;
 bool rebaseReloadEntry=false;
 if((default_side.valid||side_lod.mode!=SideLodNative)&&DisplayPoseCanEvaluate()&&display_scope.skeleton==skeleton&&
    caller==(u32)RootHierarchyReturnAddress&&actor&&actor==local_actor()&&
    !field<u32>(actor,0x2b8)&&field<void*>(actor,0x288)==skeleton){
  void* player=LocalInfantryAccess::currentLocalPlayer();
  if(PlayerFovAccess::validPlayerFovPath(player)&&method<BoolMethod>(player,0x184)(player)){
   const bool side=actor==default_side.actor&&DefaultSidePresentationOwns()&&!default_side.presentationOnly&&
                   !SlideSideDefaultOwns()&&!DefaultSidePresentationKeepsScope();
   const bool tail=side&&DefaultSideTailOwns(skeleton,field<void*>(skeleton,4))&&
                   (default_side_tail.fullSerial==display_scope.serial||
                    (lower_temporary.active&&lower_temporary.skeleton==skeleton));
   display_scope.sideLodActor=actor;
   display_scope.sideLodPhase=side?DefaultSidePresentationPhase():1;
   display_scope.sideLodReady=side&&!held&&!blockedReloadModel&&(retargeted||aligned||mechanicalFull||boltPublished||tail);
   // Change models while the bone locals can still be returned, before the
   // hierarchy consumes them. Native callbacks only maintain this pairing.
   if(blockedReloadModel){
    display_scope.sideLodCommitted=true;
   }else if(boltCarried&&boltFull){
    display_scope.sideLodCommitted=true;
    display_scope.sideLodReady=true;
   }else if(pairedSide&&!fullPair&&DefaultSidePolicy::FullModelTransitionPhase(display_scope.sideLodPhase)){
    // A late pose sample leaves the scoped model in place. Acquire a new
    // complete-model pair only before the hierarchy builds this palette.
    display_scope.sideLodCommitted=true;
    if(display_scope.sideLodReady){
     const bool matchedPose=display_scope.sideLodPhase==.5f||retargeted||aligned||boltSideSample||
      mechanicalFull;
     const bool scopeHandoff=matchedPose&&DefaultSidePendingScopeHandoff();
     if(matchedPose)SideZoomLodPresent(actor,display_scope.sideLodPhase,true);
     if(!matchedPose||!SideZoomLodHasFullModelPair(actor)){
      DisplayLowerRestore(skeleton);RootLocalRestoreOwned(skeleton);DisplaySideRestore(skeleton);
      const bool full=SideZoomLodHasDisplayedFullModel(actor);
      if(full||SideZoomLodHasDisplayedScopeModel(actor))DefaultSideHoldModelPose(skeleton,actor,full,true);
      display_scope.sideLodReady=false;
     }else{
      default_side.hudRefresh=true;
      if(scopeHandoff){default_side.needsSync=true;rebaseReloadEntry=mechanicalFull;}
     }
    }
   }else if((keepScope&&fullPair)||(!side&&SideZoomLodMechanicalHud(actor))){
    display_scope.sideLodCommitted=true;
    const bool mechanicalMain=reloadPose==RootReloadSidePose::Main;
    const bool mainReady=mechanicalMain||parkedMain||
     (!DefaultSideReloadMechanical(default_side.contract.context)&&DefaultSideNativeMainReady(skeleton));
    if(mainReady&&SideZoomLodCommitNativeMain(actor)){
     default_side.hudRefresh=true;
     display_scope.mainHudWeapon=default_side.weapon;
     display_scope.mainHudGeneration=default_side.generation;
     parkedCommitted=parkedMain;
     if(parkedMain)root_reload.hasPresented=0;
     rememberReload=rebaseReloadEntry=mechanicalMain;
     // The SIDE fade-out anchor belongs to the complete model. Once the
     // native MAIN model returns, its ordinary reload fade can no longer use it.
     if(!mechanicalMain&&root_reload.exiting&&root_reload.presentedSide&&
        root_reload.actor==actor&&root_reload.weapon==default_side.weapon&&root_reload.context==default_side.contract.context)
      root_reload.hasPresented=0;
    }
    else{
     if(parkedMain){DisplaySideRestore(skeleton);reloadPose=RootReloadSidePose::None;}
     if(mechanicalMain)RootLocalRestoreOwned(skeleton);
     if(SideZoomLodHasDisplayedFullModel(actor))DefaultSideHoldModelPose(skeleton,actor,true,true);
    }
   }
   if(mechanicalFull&&pairedSide&&display_scope.sideLodReady){
    rememberReload=true;
    if(display_scope.sideLodPhase>.5f)rebaseReloadEntry=true;
   }
  }
 }
 if(reloadPose==RootReloadSidePose::ParkedMain){
  if(!parkedCommitted)DisplaySideRestore(skeleton);
 }else if(reloadPose!=RootReloadSidePose::None){
  if(rememberReload){
   RootRememberReloadPose(actor,default_side.weapon,deferredPose,mechanicalFull);
   if(rebaseReloadEntry)root_reload.enterRebase=true;
  }else{
   RootLocalRestoreOwned(skeleton);
   if(default_side_tail.sampledSerial==display_scope.serial)default_side_tail.valid=false;
  }
 }
 BoltFallbackRemember(skeleton,actor,caller,boltRawHash);
 AuthoredOpticApply(skeleton,actor,caller);
 VaultPresentation::postBlend(skeleton,actor,caller);
 GesturePostBlend(skeleton,actor,caller);
 SwimEntryHolster::remember(skeleton,actor,caller);
}
// Only the verified MAIN commit may advance the normal input notification.
// Dispatch after restoring the palette, before the HUD traversal. Leave the
// input fallback intact on a failed handover or unavailable event manager.
static void RefreshCommittedMainHud(void* actor,void* weapon,u32 generation){
 if(!default_side.hudRefresh||default_side.needsSync||default_side.motion.side||
    default_side.presentationOnly||default_side.generation!=generation||
    default_side.actor!=actor||default_side.weapon!=weapon||!RootAdsSightMainThread()||
    !DefaultSideLive()||!SideZoomLodHasDisplayedScopeModel(actor))return;
 void* z=DefaultSideZoomComponent(weapon);
 if(!z||field<u32>(z,0xc)!=1||DefaultSideConsumerZoom(z)!=1||DefaultSideReticleHud())return;
 // The native event can synchronously revisit the HUD. Consume before dispatch.
 default_side.hudRefresh=false;
 if(!AimModeTryNotifyGuiIndex()&&default_side.generation==generation)default_side.hudRefresh=true;
}
// Return the final gesture or vault layer before the earlier pose borrows.
static void __cdecl RootLocalRestore(void* skeleton){
 u32 serial=display_scope.serial;bool outer=DisplayPoseCanEvaluate();
 SwimEntryHolster::finishPalette(skeleton);
 if(outer&&display_scope.skeleton==skeleton&&display_scope.sideLodActor){
  if(!display_scope.sideLodCommitted)
   SideZoomLodPresent(display_scope.sideLodActor,display_scope.sideLodPhase,display_scope.sideLodReady);
  DefaultSideRememberModelPose(skeleton,display_scope.sideLodActor,display_scope.sideLodReady);
  DefaultSideRememberSource(display_scope.sideLodActor,display_scope.sideLodReady);
 }
 const bool commitBolt=outer&&skeleton==display_scope.skeleton&&!DisplayHistory::pending.interrupted;
 void* mainWeapon=commitBolt?display_scope.mainHudWeapon:0;
 void* mainActor=mainWeapon?display_scope.sideLodActor:0;
 const u32 generation=mainWeapon?display_scope.mainHudGeneration:0;
 DisplayPoseEnd(skeleton);if(commitBolt)BoltFallbackCommit(skeleton,serial);GestureEnd(skeleton);
 if(mainWeapon&&mainActor&&display_scope.serial==serial)
  RefreshCommittedMainHud(mainActor,mainWeapon,generation);
}
extern "C" __declspec(naked) void RootHierarchyHook(){
 __asm {
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push dword ptr [ebp+44]
  push dword ptr [ebp+40]
  push dword ptr [ebp+36]
  push dword ptr [ebp+24]
  call MotionObserveEnter
  add esp,16
  push dword ptr [ebp+24]
  call DisplayPoseBegin
   add esp,4
   push dword ptr [ebp+24]
   call GestureBegin
  add esp,4
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  mov RootHierarchyReturnAddress,offset afterHierarchy
  push ecx
  push dword ptr [esp+12]
  push dword ptr [esp+12]
  push offset afterHierarchy
  push 0x7f5360
  ret
 afterHierarchy:
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push dword ptr [root_temporary]
  push dword ptr [ebp+40]
  push 0
  push dword ptr [ebp+36]
  push 4
  call MotionObserveBoundary
  add esp,20
  push dword ptr [ebp+36]
  call RootLocalRestore
  add esp,4
  push dword ptr [root_temporary]
  push dword ptr [ebp+40]
  push dword ptr [ebp+36]
  call MotionObserveLeave
  add esp,12
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  lea esp,[esp+4]
  ret 8
 }
}

extern "C" __declspec(naked) void LocalRootBoundaryHook(){
 __asm {
  push offset nativeReturned
  push 0x7f4e10
  ret
 nativeReturned:
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  mov eax,[ebp+8]
  mov eax,[eax+4]
  push dword ptr [root_temporary]
  push eax
  push dword ptr [ebp]
  push dword ptr [ebp+4]
  push 2
  call MotionObserveBoundary
  add esp,20
  mov eax,[ebp+8]
  mov eax,[eax+4]
  push eax
  push dword ptr [ebp]
  push dword ptr [ebp+4]
  call RootLocalApply
  add esp,12
  mov eax,[ebp+8]
  mov eax,[eax+4]
  push dword ptr [root_temporary]
  push eax
  push dword ptr [ebp]
  push dword ptr [ebp+4]
  push 3
  call MotionObserveBoundary
  add esp,20
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  ret
 }
}
