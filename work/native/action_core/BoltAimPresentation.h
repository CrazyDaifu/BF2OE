#pragma once
#include "GripSpace.h"
#include "BoltAimSample.h"

// A switch can retire the native instance without retiring the bolt cycle.
// Keep the selected asset and its cursor, never a borrowed playback member.
struct BoltAimPlayback {
 ActionOwnerSession owner;
 void *actor,*weapon,*ammo,*context,*factory,*skeleton,*pose,*definition;
 void *instance,*trigger,*bundle,*asset;GripSpace::Layout sourceLayout;
 float elapsed,seconds,rate,assetScale,assetOffset,fadeIn,fadeOut;
 u32 thread,cycle;
 bool valid,carrying,scopeOrigin,holdGrip;
 bool armsChecked,hiddenHands;u32 armsStance;
 BoltAdsReference steady;u32 stance;
 u32 sightProof,sightSerial,sightSince;int sightEntry,sightStatus;bool sightPending;
 PresentationTime::State clock;
 // An interrupted bolt remains bound to this exact owner/clip/cycle.
 SightInertia::Seam seam,trial;
 PoseMatrix last,submitted,rawCamera,rawRoot,rawGun;
 u32 sampledAt,lastAt,serial;
 bool known,requested,pending,staged;
};
static BoltAimPlayback bolt_aim={};
static PoseMatrix bolt_aim_output[69];

static bool BoltAimNeedsNativeGrip(void* definition){
 return GripSpace::shortChain(definition);
}

static void BoltAimClear(BoltAimPlayback& s){
 ActionOwnerClear(s.owner);s={};
}

static void* BoltAimComponent(void* weapon,void* context){
 void* ac=weapon?field<void*>(weapon,0x1a4):0;
 void* tpl=ac?field<void*>(ac,0x10):0;
 return ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)&&field<void*>(ac,4)==context&&
        tpl&&field<u8>(tpl,0x10)?ac:0;
}
static bool BoltAimOwner(const BoltAimPlayback& s){
 if(!s.valid||s.thread!=DisplayPoseThread()||s.actor!=local_actor()||s.weapon!=inspect_weapon(s.actor)||
    !LocalInfantryAccess::aliveAndControlled(s.actor)||!field<u8>(s.weapon,0x1cc)||field<void*>(s.actor,0x1f4)||
    field<u32>(s.actor,0x2b8)||!SideZoomLodFirstPerson()||!ActionOwnerLive(s.owner,s.actor,s.weapon)||
    EquipmentReloadBlockedFor(s.actor,s.weapon))return false;
 void* ac=BoltAimComponent(s.weapon,s.context);void* ammo=reload_ammo(s.weapon);
 if(!ac||!ammo||ammo!=s.ammo||field<u32>(ammo,0x3c)>=2||field<void*>(s.context,0x48)!=s.factory||
    field<void*>(s.actor,0x288)!=s.skeleton||field<void*>(s.skeleton,4)!=s.pose||
    field<void*>(s.skeleton,8)!=s.definition)return false;
 const u32 cycle=field<u32>(ac,0x18);
 return !s.cycle||!cycle||s.cycle==cycle;
}
static bool BoltAimRefreshCursor(BoltAimPlayback& s){
 void* trigger=0;
 if(!s.instance||!RootPlayedMember(s.context,s.bundle,s.instance,trigger)||trigger!=s.trigger){s.instance=0;return false;}
 const float elapsed=field<float>(s.instance,0x10),rate=field<float>(s.instance,0x38);
 if(elapsed>=s.seconds){s.elapsed=s.seconds;s.instance=0;return false;}
 if(!(elapsed>=s.elapsed&&rate>0&&rate<=20)){s.instance=0;return false;}
 if(s.carrying&&!field<u8>(s.instance,0x34)){
  const float weight=field<float>(s.instance,0x28)*field<float>(s.instance,0x24)*field<float>(s.instance,0x20);
  if(!(weight>.00001f)){s.instance=0;return false;}
 }
 s.elapsed=elapsed;s.rate=rate;
 if(!s.cycle){void* ac=BoltAimComponent(s.weapon,s.context);if(ac)s.cycle=field<u32>(ac,0x18);}
 return true;
}
static void BoltAimRemember(void* skeleton,void* actor,u32 serial){
 auto& s=bolt_aim;
 if(!s.valid||!s.pending||s.serial!=serial||s.skeleton!=skeleton||s.actor!=actor)return;
 s.pending=false;
 if(s.pose!=field<void*>(skeleton,4)||s.definition!=field<void*>(skeleton,8)||
    s.thread!=DisplayPoseThread()||root_temporary.active||GestureOwnsPresentation()||
    SlideSideDefaultOwns()||GenericHolsterDisplayOwns(actor,s.weapon))return;
 // A model-pair veto may have returned this candidate before the hierarchy.
 if(s.carrying&&(!side_temporary.active||side_temporary.skeleton!=skeleton||
    side_temporary.pose!=s.pose||side_temporary.definition!=s.definition))return;
 const auto camera=field<PoseMatrix>(s.pose,0),root=BoltPreLowerRoot(skeleton,s.pose,s.definition);
 const auto gun=field<PoseMatrix>(s.pose,54*72);
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(gun))return;
 s.submitted=PoseMul(PoseMul(gun,root),PoseInv(camera));
 s.sampledAt=clock_ms();s.staged=PoseRigid(s.submitted);
}
static void BoltAimCommit(void* skeleton,u32 serial){
 auto& s=bolt_aim;
 if(!s.valid||!s.staged||s.serial!=serial||s.skeleton!=skeleton)return;
 s.staged=false;
 if(s.thread!=DisplayPoseThread()||field<void*>(skeleton,4)!=s.pose||field<void*>(skeleton,8)!=s.definition||
    field<u32>(skeleton,0x14)!=70||!BoltAimOwner(s))return;
 const auto* p=(const u8*)s.pose;
 if(!DisplayMatrixEqual(p,s.rawCamera)||!DisplayMatrixEqual(p+72,s.rawRoot)||
    !DisplayMatrixEqual(p+54*72,s.rawGun))return;
 s.last=s.submitted;s.lastAt=s.sampledAt;s.known=true;
 if(s.carrying){s.seam=s.trial;s.requested=false;}
}
static void BoltAimStartCarry(BoltAimPlayback& s){
 s.requested=true;
 if(s.carrying)return;
 s.carrying=true;PresentationTime::Begin(s.clock,clock_ms());
}
static float BoltAimAssetTime(const BoltAimPlayback& s,float elapsed){
 const float seconds=elapsed*s.assetScale-s.assetOffset;
 return seconds<0?0:seconds;
}
static void BoltAimBeforeSideSwitch(void* context){
 auto& s=bolt_aim;
 if(s.context!=context||!BoltAimOwner(s))return;
 if(BoltAimRefreshCursor(s)){
  s.carrying=true;PresentationTime::Begin(s.clock,clock_ms());
 }
 if(s.carrying)s.requested=true;
}
static bool BoltAimBeforePlay(void* context,void* trigger,u32 priority){
 auto& s=bolt_aim;
 if(s.context!=context||!SightSwitch::message(trigger,priority)||!BoltAimOwner(s))return false;
 const bool native=BoltAimRefreshCursor(s);
 if(native&&s.carrying)PresentationTime::Begin(s.clock,clock_ms());
 return native||(s.carrying&&s.elapsed<s.seconds);
}
static void BoltPrepareSteady(BoltAimPlayback& s,const PoseMatrix& rest){
 if(!AdsReloadEnabledFor(s.weapon)||s.assetOffset!=0||s.assetScale!=1||
    (field<u32>(s.context,8)&20)!=4)return;
 void* root=NativeAimRoot(s.context);
 void* branch=NativeAimMountedBranch(root,true);
 void *trigger=nullptr,*bundle=nullptr;
 if(!BoltShiftBranch(branch,trigger,bundle)||trigger!=s.trigger||bundle!=s.bundle)return;
 void* idle=RootSingleAnimation(RootMountedAdsIdle(s.context));
 const u32 frames=field<unsigned short>(s.asset,0x3c);
 PoseMatrix camera,aim,tail;
 if(!idle||frames<2||frames>10000||!PoseBaseline::sample(idle,0,camera,aim)||
    !PoseBaseline::sample(s.asset,frames-1,camera,tail))return;
 s.stance=field<u32>(s.context,4);
 if(!s.steady.bind(aim,rest,tail))return;
 s.hiddenHands=AdsArmVisibility::hidden(idle,AdsArmVisibility::fixed(s.definition));
 if(s.steady.rebase){
  // Only the independent scope needs lateral/rotation compensation.
  // Conflicting mounted endpoints retain native swing and depth-only control.
  void* entry=RootSingleAnimation(DefaultSideRootTransition(root));
  const u32 n=entry?field<unsigned short>(entry,0x3c):0;
  PoseMatrix end;
  s.steady.rebase=SideZoomLodHasDisplayedScopeModel(s.actor)&&entry&&entry!=idle&&entry!=s.asset&&
     n>=2&&n<=10000&&PoseBaseline::sample(entry,n-1,camera,end)&&PoseBaseline::agrees(aim,end);
 }
}

static void BoltAimAfterPlay(void* context,void* trigger,void* bundle,void* instance,bool switchSeen){
 if(!instance||!trigger)return;
 auto& s=bolt_aim;
 if(s.valid&&s.thread!=DisplayPoseThread())return;
 if(switchSeen){
  void* actual=0;
  if(s.context==context&&BoltAimOwner(s)&&RootPlayedMember(context,bundle,instance,actual)&&actual==trigger){
   SightSwitch::observe(context,field<u32>(trigger,0x30),field<u32>(instance,0x3c),
       SightSwitch::Decision::CarryBolt,trigger,bundle,s.instance);
   s.instance=0;BoltAimStartCarry(s);
  }
  return;
 }
 if(field<void*>(trigger,0)!=engine<void*>(0x941408))return;
 const u32 message=field<u32>(trigger,0x30);
 if(message!=32){
  if(message==1&&s.carrying&&s.context==context&&(field<u32>(context,0x10)&1))BoltAimClear(s);
  return;
 }
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 void* ac=BoltAimComponent(weapon,context);if(!ac||!SideZoomLodFirstPerson())return;
 const u32 cycle=field<u32>(ac,0x18);
 void* actual=0;
 if(!BoltShiftBundle(bundle)||!RootPlayedMember(context,bundle,instance,actual)||actual!=trigger)return;
 if(s.context==context&&BoltAimOwner(s)){
  if(s.carrying)return;
  if(s.instance==instance&&s.trigger==trigger&&s.bundle==bundle&&field<float>(instance,0x10)>=s.elapsed)return;
 }
 void* visualBundle=bundle;
 if(DefaultSideGraphCurrent()&&default_side.weapon==weapon&&default_side.owns&&default_side.motion.side){
  const auto* pair=DefaultSidePairFor(default_side.contract,bundle);
  if(pair&&pair->role==SideShift&&RootSingleAnimation(pair->target))visualBundle=pair->target;
 }
 void* asset=RootSingleAnimation(visualBundle);void* node=asset?field<void*>(field<void*>(visualBundle,4),0):0;
 const float seconds=field<float>(bundle,0x1c),visualSeconds=field<float>(visualBundle,0x1c);
 void* skeleton=field<void*>(actor,0x288);if(!node||!skeleton||!RootSkeletonProfile(skeleton)||!(visualSeconds>.001f&&visualSeconds<=30))return;
 BoltAimPlayback candidate={};
 if(!ActionOwnerCapture(candidate.owner,actor,weapon))return;
 candidate.actor=actor;candidate.weapon=weapon;candidate.ammo=reload_ammo(weapon);
 candidate.context=context;candidate.factory=field<void*>(context,0x48);
 candidate.skeleton=skeleton;candidate.pose=field<void*>(skeleton,4);candidate.definition=field<void*>(skeleton,8);
 candidate.instance=instance;candidate.trigger=trigger;candidate.bundle=bundle;candidate.asset=asset;candidate.sourceLayout=GripSpace::layout(asset);
 candidate.seconds=seconds;candidate.assetScale=visualSeconds/seconds;candidate.assetOffset=field<float>(node,8);
 candidate.fadeIn=field<float>(bundle,0x20);candidate.fadeOut=field<float>(bundle,0x24);
 candidate.thread=DisplayPoseThread();candidate.cycle=cycle;candidate.valid=true;
 PoseMatrix camera,root,mesh;
 const float restTime=BoltAimAssetTime(candidate,0);
 if(!candidate.factory||!candidate.pose||!candidate.definition||!BoltAimOwner(candidate)||!BoltAimRefreshCursor(candidate)||
    !BoltAimSampleBone(asset,0,restTime,camera)||!BoltAimSampleBone(asset,1,restTime,root)||
    !BoltAimSampleBone(asset,54,restTime,mesh)){BoltAimClear(candidate);return;}
 if(visualBundle==bundle)BoltPrepareSteady(candidate,PoseMul(PoseMul(mesh,root),PoseInv(camera)));
 BoltAimClear(s);s=candidate;
}
// Called only after the exact instance, owner, elapsed time and rig have
// been rechecked. A real zoom change continues through the carry path.
static bool BoltSteadyApply(BoltAimPlayback& s){
 if(!s.steady.active||!s.instance||field<u32>(s.context,4)!=s.stance||
    (field<u32>(s.context,8)&20)!=4||!AdsReloadEnabledFor(s.weapon)||
    GestureOwnsPresentation()||GenericHolsterDisplayOwns(s.actor,s.weapon)||SlideSideDefaultOwns()||
    !(s.steady.rebase?SideZoomLodHasDisplayedScopeModel(s.actor):SideZoomLodNativeMainPoseCompatible(s.actor)))return false;
 void* zoom=DefaultSideZoomComponent(s.weapon);
 if(!zoom||field<u32>(zoom,0xc)!=1||RootSingleAnimation(s.bundle)!=s.asset||
    !(GripSpace::layout(s.asset)==s.sourceLayout))return false;
 const float weight=AdsActionDepth::weight(s.instance);
 if(!(weight>0)||!PoseRigid(s.rawRoot)||!PoseRigid(s.rawGun)||!PoseRigid(s.rawCamera))return false;
 const u32 hash=RootBytesHash((u8*)s.pose,70*72);
 PoseMatrix camera,root,mesh;
 const float time=BoltAimAssetTime(s,s.elapsed);
 if(!BoltAimSampleBone(s.asset,0,time,camera)||!BoltAimSampleBone(s.asset,1,time,root)||
    !BoltAimSampleBone(s.asset,54,time,mesh))return false;
 PoseMatrix live=PoseMul(PoseMul(s.rawGun,s.rawRoot),PoseInv(s.rawCamera));
 if(!s.steady.correct(PoseMul(PoseMul(mesh,root),PoseInv(camera)),weight,live))return false;
 const PoseMatrix shown=PoseMul(PoseInv(s.rawGun),PoseMul(live,s.rawCamera));
 if(!PoseRigid(shown)||PoseSafety::unsafe(s.rawCamera,s.rawRoot,shown,s.rawGun))return false;
 // This path changes Root1 only. If it would expose the hands, keep
 // the original authored zoom_shift rather than replacing the action.
 if(s.hiddenHands&&!AdsArmVisibility::liveBehind(AdsArmVisibility::fixed(s.definition),
    (u8*)s.pose,PoseMul(shown,PoseInv(s.rawCamera))))return false;
 return DisplayLocalsPublish(s.skeleton,(u8*)s.pose,s.definition,hash,1,1,&shown);
}
static bool BoltAimApply(void* skeleton,void* actor,u32 caller,bool& fullModel,
                         bool (*holdScope)(BoltAimPlayback&,float)=nullptr,GunParts::Align alignParts=nullptr){
 auto& s=bolt_aim;
 if(!s.valid||s.thread!=DisplayPoseThread()||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    caller!=(u32)RootHierarchyReturnAddress||actor!=local_actor())return false;
 if(!BoltAimOwner(s)){BoltAimClear(s);return false;}
 s.pending=s.staged=false;
 if(!s.carrying){
  // Preserve native playback. A verified scoped shift can borrow Root1 only.
  if(!BoltAimRefreshCursor(s))BoltAimClear(s);
  else if(s.skeleton==skeleton&&RootSkeletonProfile(skeleton)){
   s.rawCamera=field<PoseMatrix>(s.pose,0);s.rawRoot=field<PoseMatrix>(s.pose,72);
   s.rawGun=field<PoseMatrix>(s.pose,54*72);s.serial=display_scope.serial;s.pending=true;
   if(BoltSteadyApply(s)){fullModel=false;return true;}
  }
  return false;
 }
 if(s.skeleton!=skeleton||!RootSkeletonProfile(skeleton)||GestureOwnsPresentation()||
    GenericHolsterDisplayOwns(actor,s.weapon)||SlideSideDefaultOwns())return false;
 if(!s.asset||!(GripSpace::layout(s.asset)==s.sourceLayout)){BoltAimClear(s);return false;}
 const float dt=PresentationTime::Step(s.clock,clock_ms(),display_scope.serial,true)*.001f;
 if(!BoltAimRefreshCursor(s))s.elapsed+=dt*s.rate;
 if(s.elapsed>=s.seconds){BoltAimClear(s);return false;}
 const bool graph=DefaultSideGraphCurrent()&&default_side.contract.context==s.context&&DefaultSideVisualZoomReady();
 // Continue the native cursor above even when this draw holds an optic.
 // A previously confirmed scope must first be allowed to return to its LOD.
 float weight=1;
 if(s.fadeIn>0.001f&&s.fadeIn<=s.seconds)weight=RootSmooth(s.elapsed/s.fadeIn);
 if(s.fadeOut>0.001f&&s.fadeOut<=s.seconds){float tail=RootSmooth((s.seconds-s.elapsed)/s.fadeOut);if(tail<weight)weight=tail;}
 if(holdScope&&holdScope(s,weight)){s.known=false;s.seam.duration=0;fullModel=false;return true;}
 fullModel=graph&&SideZoomLodHasSeparateScope()&&!(s.scopeOrigin&&s.sightPending&&!default_side.owns);
 // A surviving instance is already present in the native raw locals. Use
 // the active authored reference for these bones instead of adding twice.
 const bool reference=graph&&(fullModel||default_side.owns||s.instance!=0);
 if(!reference&&s.instance)return false;
 const float time=BoltAimAssetTime(s,s.elapsed),restTime=BoltAimAssetTime(s,0);
 u8* pose=(u8*)s.pose;
 if(!pose||!s.definition||field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=s.definition||
    field<u32>(skeleton,0x14)!=70)return false;
 const u32 rawHash=RootBytesHash(pose,70*72);
 // BAF slots alone do not prove that a borrowed source uses the live wrist
 // parents. For short chains carry the validated gun target with Root1.
 bool nativeGrip=s.holdGrip||BoltAimNeedsNativeGrip(s.definition);
 PoseMatrix camera,sourceCamera,restCamera,baseCamera,baseRoot,baseGun;
 for(u32 j=0;j<16;j++)camera.a[j]=field<float>(pose,j*4);
 if(!PoseRigid(camera)||!BoltAimSampleBone(s.asset,0,time,sourceCamera)||!BoltAimSampleBone(s.asset,0,restTime,restCamera))return false;
 baseCamera=camera;if(reference&&(!DefaultSideBasis()||!DefaultSideCachedBone(0,baseCamera)))return false;
 const PoseMatrix actionCamera=RootArmInterpolate(restCamera,sourceCamera,weight);
 GunParts::Basis parts;
 u32 last=69;
 for(u32 bone=1;bone<=last;bone++){
  if(nativeGrip&&bone!=FirstPersonRig::Root&&bone!=FirstPersonRig::Equipment)continue;
  PoseMatrix raw;for(u32 j=0;j<16;j++)raw.a[j]=field<float>(pose,bone*72+j*4);
  if(bone>54&&!DisplayNativeLocalMatrix(raw)){last=54;break;}
  PoseMatrix source,rest,base=raw;auto& shown=bolt_aim_output[bone-1];shown=raw;
  if(!BoltAimSampleBone(s.asset,bone,time,source)||!BoltAimSampleBone(s.asset,bone,restTime,rest)||
     (reference&&!DefaultSideCachedBone(bone,base))){
   if(bone==1||bone==54)return false;
   if(GripSpace::segment(bone))nativeGrip=true;
   // A sparse shift carries no delta for this part. Preserve the live
   // relation when moving mesh1, including an in-flight native cartridge.
   if(bone>54&&PoseRigid(raw))
    shown=GunParts::follow(raw,field<PoseMatrix>(pose,54*72),bolt_aim_output[53]);
   continue;
  }
  if(bone==1)baseRoot=base;
  if(bone==54){
   baseGun=base;
   if(!nativeGrip)parts.bind(source,rest,base);
  }
  if(bone>54){
   const auto target=PoseMul(base,parts.targetInv);
   const auto moved=parts.transfer(parts.local(source),rest,base);
   shown=PoseMul(weight>=1?moved:RootArmInterpolate(target,moved,weight),bolt_aim_output[53]);
   if(!PoseRigid(shown)){last=54;break;}
   continue;
  }
  if(GripSpace::segment(bone)&&(GripSpace::conflict(rest,base)||GripSpace::conflict(rest,raw))){
   nativeGrip=true;continue;
  }
  const PoseMatrix action=RootArmInterpolate(rest,source,weight);
  if(!BoltAimTransferBone(bone,action,rest,base,actionCamera,restCamera,baseCamera,camera,shown)){
   if(bone<=54)return false;
   last=54;break;
  }
 }
 if(nativeGrip){
  const PoseMatrix nativeGun=field<PoseMatrix>(pose,FirstPersonRig::Equipment*72);
  if(!GripSpace::follow(nativeGun,bolt_aim_output[FirstPersonRig::Equipment-1],bolt_aim_output[0]))return false;
  last=FirstPersonRig::Root;
 }
 s.rawCamera=camera;s.rawRoot=field<PoseMatrix>(pose,72);s.rawGun=field<PoseMatrix>(pose,54*72);
 if(field<u32>(s.context,8)&4)
  AdsActionDepth::constrain(bolt_aim_output[0],last==1?s.rawGun:bolt_aim_output[53],camera,
      AdsActionDepth::depth(baseGun,baseRoot,baseCamera),1.f);
 s.trial=s.seam;
 // Independent scope models already perform a coupled model/pose handoff.
 // Never blend the outgoing scope's axis into the complete weapon.
 if(s.scopeOrigin||(graph&&SideZoomLodHasSeparateScope()))s.trial.duration=0;
 else if(s.requested||s.trial.duration){
  const u32 now=clock_ms();
  const PoseMatrix& gun=last==1?s.rawGun:bolt_aim_output[53];
  PoseMatrix target=PoseMul(PoseMul(gun,bolt_aim_output[0]),PoseInv(camera));
  if(!s.known||now-s.lastAt>90u)s.trial.duration=0;
  else if(s.requested){
   const float left=s.rate>0?(s.seconds-s.elapsed)*1000.f/s.rate:0;
   const float duration=left<160.f?left*.5f:80.f;
   s.trial.duration=0;
   if(duration>1.f&&!SightInertia::begin(s.trial,s.last,target,s.lastAt,duration))return false;
  }
  if(s.trial.duration){
   if(!SightInertia::apply(s.trial,target,now))return false;
   if(s.trial.duration)bolt_aim_output[0]=PoseMul(PoseInv(gun),PoseMul(target,camera));
  }
 }
 if(!GripSpace::guard(pose,camera,bolt_aim_output,last,fullModel||(reference&&default_side.owns)))return false;
 if(alignParts&&!fullModel&&!default_side.owns&&(field<u32>(s.context,8)&20)==4)
  alignParts(actor,s.weapon,s.asset,s.cycle,bolt_aim_output,last);
 if(!BoltAimOwner(s)||!DisplayLocalsPublish(skeleton,pose,s.definition,rawHash,1,last,bolt_aim_output,true))return false;
 s.serial=display_scope.serial;s.pending=true;s.holdGrip=last==1;
 return true;
}
