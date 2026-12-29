#pragma once

static void RootBoltSightZoom(void* actor,void* weapon,u32 level){
 auto& carry=bolt_aim;
 if(carry.valid&&carry.actor==actor&&carry.weapon==weapon)RootSightEdge(carry,level);
 auto& bolt=bolt_fallback_receipt;
 if(bolt.valid&&bolt.actor==actor&&bolt.weapon==weapon&&bolt.instance)RootSightEdge(bolt,level);
}

namespace ScopedReloadPresentation {
constexpr u32 MeshRoot=54,LastBone=69;
struct Reference {
 void *actor,*weapon,*skeleton,*definition,*animation,*instance;
 GripSpace::Layout storage;
 u32 start;
 bool usable,holdGrip,armReady;u32 contiguous;
 AdsArmVisibility::Paths paths;
 PoseMatrix locals[LastBone+1];
 u8 present[LastBone+1];
};
static Reference reference={};
static PoseMatrix output[LastBone];

static void* mainIdle(void* context){
 void* idle=0;
 const bool side=(field<u32>(context,8)&16)!=0;
 if(!RootAuthoredAdsIdle(context,side,nullptr,idle)){
  void* branch=NativeAimMountedBranch(NativeAimRoot(context),true);
  if(void** pair=AuthoredAimPair(branch,16))branch=pair[side?0:1];
  if(branch)idle=DefaultSideSingle(DefaultSideAdsIdleTrigger(branch,context),context);
  else idle=RootMountedAdsIdle(context);
 }
 u32 kind=0;return AdsPoseReference::idleClip(idle,context,kind);
}

static bool prepare(void* actor,void* weapon,void* skeleton,void* definition,void* animation,void* instance,u32 start){
 if(!animation||!field<u8>(animation,0))return false;
 const auto storage=GripSpace::layout(animation);
 if(reference.actor==actor&&reference.weapon==weapon&&reference.skeleton==skeleton&&
    reference.definition==definition&&reference.animation==animation&&reference.storage==storage&&
    reference.instance==instance&&reference.start==start)return reference.usable;
 reference.holdGrip=false;reference.actor=actor;reference.weapon=weapon;reference.skeleton=skeleton;
 reference.definition=definition;reference.animation=animation;reference.storage=storage;
 reference.instance=instance;reference.start=start;
 for(u32 bone=0;bone<=LastBone;++bone)
  reference.present[bone]=RootReadAssetPose(animation,bone,&reference.locals[bone]);
 reference.paths=AdsArmVisibility::fixed(definition);
 reference.contiguous=0;
 while(reference.contiguous<=LastBone&&reference.present[reference.contiguous])++reference.contiguous;
 // A direct wrist bypasses one or both forearm helpers. Missing helpers
 // outside that path keep their live locals, as do absent equipment slots.
 reference.armReady=true;
 for(u32 i=2;i<MeshRoot;i++)if(!reference.present[i]){
  const u32 first=i<FirstPersonRig::Right?FirstPersonRig::Left:FirstPersonRig::Right;
  const u32 offset=i-first;
  if((offset!=3&&offset!=4)||(FirstPersonRig::armMask(definition,first)&(1u<<offset))){
   reference.armReady=false;break;
  }
 }
 reference.usable=reference.present[0]&&reference.present[1]&&reference.present[MeshRoot];
 return reference.usable;
}

// Camera-relative model movement only. Keep the native sight and animation
// clocks independent from the displayed, temporarily held arm locals.
static PoseMatrix feedback(PoseMatrix idle,float phase,float weight){
 const float envelope=RootSmooth(phase*3.f)*RootSmooth((1.f-phase)*3.f)*weight;
 const float pitch=.0015f*envelope*(1.f-2.f*phase);
 PoseMatrix tilt=PoseFromQuat(PoseUnit({pitch*.5f,0,0,1}));
 tilt.a[12]=idle.a[12];tilt.a[13]=idle.a[13]-.0006f*envelope;tilt.a[14]=idle.a[14];
 idle.a[12]=idle.a[13]=idle.a[14]=0;
 return PoseMul(idle,tilt);
}

// Return the number of locals to borrow. A short-wrist rig keeps its whole
// live grip and follows the same ADS mesh target through the shared root.
static u32 build(u8* pose,void* definition,const PoseMatrix& camera,const PoseMatrix* locals,const u8* present,
                 u32 last,float phase,float weight,bool holdGrip=false,bool parked=false){
 if(last<MeshRoot||last>LastBone)return 0;
 const PoseMatrix idle=PoseMul(PoseMul(locals[MeshRoot],locals[1]),PoseInv(locals[0]));
 const PoseMatrix shown=feedback(idle,phase,MovementMath::clamp01(weight));
 const bool nativeGrip=!parked&&(holdGrip||BoltAimNeedsNativeGrip(definition)||GripSpace::anchorMismatch(locals,present,pose));
 const PoseMatrix mesh=nativeGrip?field<PoseMatrix>(pose,MeshRoot*72):locals[MeshRoot];
 if(!PoseRigid(mesh))return 0;
 output[0]=PoseMul(PoseInv(mesh),PoseMul(shown,camera));
 if(!PoseRigid(output[0])||(nativeGrip&&PoseSafety::unsafe(camera,field<PoseMatrix>(pose,72),output[0],mesh)))return 0;
 const u32 count=nativeGrip?1:last;
 for(u32 bone=2;bone<=count;++bone){
  if(present[bone])output[bone-1]=locals[bone];
  else for(u32 j=0;j<16;++j)output[bone-1].a[j]=field<float>(pose,bone*72+j*4);
 }
 return count;
}

// Reject only the feedback if it would bring a hidden wrist forward.
static bool protectedOutput(const PoseMatrix& camera){
 if(AdsArmVisibility::safe(reference.paths,output,camera))return true;
 output[0]=PoseMul(reference.locals[1],PoseMul(PoseInv(reference.locals[0]),camera));
 return PoseRigid(output[0])&&AdsArmVisibility::safe(reference.paths,output,camera);
}

// Evaluate only on a carried or substituted shift, never during native
// zoom_shift. A new receipt or a change of view invalidates the negative cache.
template<class Action>
static bool hiddenBolt(Action& a,void* defs,void* member,u32 cycle,float phase,float weight){
 const u32 stance=field<u32>(a.context,4);
 if(a.armsChecked&&a.armsStance==stance&&!a.hiddenHands)return false;
 void* zoom=DefaultSideZoomComponent(a.weapon);
 if(!zoom||field<u32>(zoom,0xc)!=1||(field<u32>(a.context,8)&20)!=4||
    !SideZoomLodNativeMainPoseCompatible(a.actor)){
  a.armsChecked=false;return false;
 }
 void* idle=mainIdle(a.context);
 if(!idle||!field<u8>(idle,0)){a.armsChecked=false;return false;}
 if(!a.armsChecked||a.armsStance!=stance||reference.animation!=idle||reference.definition!=defs||
    !(reference.storage==GripSpace::layout(idle))){
  a.armsStance=stance;a.armsChecked=true;
  a.hiddenHands=AdsArmVisibility::hidden(idle,AdsArmVisibility::fixed(defs));
 }
 if(!a.hiddenHands||!prepare(a.actor,a.weapon,a.skeleton,defs,idle,member,cycle)||
    !reference.armReady)return false;
 auto pose=static_cast<u8*>(a.pose);
 const PoseMatrix camera=field<PoseMatrix>(pose,0);
 if(!PoseRigid(camera))return false;
 const u32 hash=RootBytesHash(pose,70*72);
 const auto& m=reference.locals;
 const PoseMatrix target=PoseMul(PoseMul(m[MeshRoot],m[1]),PoseInv(m[0]));
 if(a.instance&&AdsArmVisibility::compatible(reference.paths,pose,camera,target)){
  a.sightStatus=bf2oe_ads_sight::Ordinary;return true;
 }
 const u32 n=build(pose,defs,camera,m,reference.present,ParkedAds::Last,phase,weight,false,true);
 if(!n||!protectedOutput(camera)||
    !ActionOwnerLive(a.owner,a.actor,a.weapon)||DefaultSideZoomComponent(a.weapon)!=zoom||
    field<u32>(zoom,0xc)!=1||(field<u32>(a.context,8)&20)!=4||
    field<u32>(a.context,4)!=stance||mainIdle(a.context)!=idle||!(GripSpace::layout(idle)==reference.storage))return false;
 const bool written=DisplayLocalsPublish(a.skeleton,pose,defs,hash,1,n,output,true);
 if(written)a.sightStatus=bf2oe_ads_sight::Published;
 return written;
}

// Retry only at action entry or after an explicit new ADS edge. Once a
// confirmed view is lost, a different weapon/LOD cannot inherit its hold.
template<class Action> static bool verify(Action& action,u32& parts){
 using namespace bf2oe_ads_sight;
 if(!action.sightProof&&!action.sightPending)return false;
 const bool resume=action.sightProof==ResumeRequest;
 const bool waiting=action.sightPending;
 // Do not replace a visible action long after its entrance.
 if(waiting&&clock_ms()-action.sightSince>(resume?250u:120u)){
  action.sightPending=false;action.sightProof=0;return false;
 }
 u32 proof=action.sightProof;
 int& status=action.sightStatus;
 const bool ready=RootAdsSightProof(action.actor,action.weapon,proof,status,&parts);
 if(action.sightEntry==NotChecked)action.sightEntry=status;
 if(ready){
  action.sightProof=proof;action.sightPending=false;return true;
 }
 if(status==Busy||(waiting&&RootSightRetryable(status)))return false;
 action.sightProof=0;action.sightPending=false;return false;
}

// A missing zoom-shift route can play a normal shift under the scope.
// Hold the verified ADS locals without changing the native playback member.
static bool applyBolt(void* skeleton,void* actor,u32 caller){
 auto& r=bolt_fallback_receipt;
 auto& c=bolt_fallback_cache;
 if(!r.valid||!actor||actor!=r.actor||skeleton!=r.skeleton||
    caller!=(u32)RootHierarchyReturnAddress||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    !c.valid||c.actor!=actor||c.weapon!=r.weapon||c.context!=r.context||c.skeleton!=skeleton||!RootSkeletonProfile(skeleton)||
    c.pose!=r.pose||c.defs!=r.defs||c.bundle!=r.bundle||c.trigger!=r.trigger||
    GestureOwnsPresentation()||GenericHolsterDisplayOwns(actor,r.weapon)||DefaultSidePresentationOwns())return false;
 float weight=0;
 if(!BoltFallbackCacheLive()||(!r.sightPending&&!r.sightProof&&r.armsChecked&&!r.hiddenHands&&
    r.armsStance==field<u32>(r.context,4))||!BoltFallbackContributes(r.context,&weight))return false;
 const float seconds=field<float>(r.bundle,0x1c);
 if(!(seconds>0&&seconds<=60))return false;
 if(hiddenBolt(r,r.defs,r.instance,r.sightSince,MovementMath::clamp01(r.elapsed/seconds),weight)){
  r.hasEntry=0;r.routeKnown=false;bolt_fallback_shown.valid=0;
  return true;
 }
 if(!r.sightPending&&!r.sightProof)return false;
 r.sightSerial=display_scope.serial;
 int& status=r.sightStatus;
 u32 parts=0,confirmed=0;
 if(!verify(r,parts))return false;
 status=bf2oe_ads_sight::InvalidPose;
 auto* pose=static_cast<u8*>(r.pose);
 const u32 hash=RootBytesHash(pose,70*72);
 const PoseMatrix camera=field<PoseMatrix>(pose,0);
 const u32 last=MeshRoot+parts-1;
 if(!PoseRigid(camera))return false;
 const u32 count=build(pose,r.defs,camera,c.aim,c.bones,last,MovementMath::clamp01(r.elapsed/seconds),weight,r.holdGrip||c.rootOnly);
 if(!count||
    !BoltFallbackCacheLive()||!BoltFallbackContributes(r.context)||
    !verify(r,confirmed)||parts!=confirmed)return false;
 const bool written=DisplayLocalsPublish(skeleton,pose,r.defs,hash,1,count,output,true);
 if(written)r.holdGrip=count==1;
 status=written?bf2oe_ads_sight::Published:bf2oe_ads_sight::PublishFailed;
 if(written&&bolt_aim.valid&&bolt_aim.actor==actor&&bolt_aim.weapon==r.weapon&&
    bolt_aim.context==r.context&&bolt_aim.instance==r.instance&&bolt_aim.bundle==r.bundle)
  bolt_aim.scopeOrigin=true;
 return written;
}

// A real sight switch can retire the shift member. Use the independently
// validated carry receipt and its own clock; never read the retired member.
static bool applyCarry(BoltAimPlayback& s,float weight){
 if(!s.carrying||DefaultSidePresentationOwns()||!s.pose||!s.definition||!(s.seconds>0))return false;
 if(hiddenBolt(s,s.definition,s.asset,s.cycle,MovementMath::clamp01(s.elapsed/s.seconds),weight)){
  s.scopeOrigin=true;return true;
 }
 if(!s.sightProof&&!s.sightPending)return false;
 s.sightSerial=display_scope.serial;
 u32 parts=0,confirmed=0;
 if(!verify(s,parts))return false;
 s.sightStatus=bf2oe_ads_sight::MissingIdle;
 if(!prepare(s.actor,s.weapon,s.skeleton,s.definition,mainIdle(s.context),s.asset,s.cycle))return false;
 s.sightStatus=bf2oe_ads_sight::InvalidPose;
 auto* pose=static_cast<u8*>(s.pose);
 if(field<u32>(s.skeleton,0x14)!=70)return false;
 const u32 hash=RootBytesHash(pose,70*72),last=MeshRoot+parts-1;
 const PoseMatrix camera=field<PoseMatrix>(pose,0);
 if(!PoseRigid(camera))return false;
 const u32 count=build(pose,s.definition,camera,reference.locals,reference.present,last,MovementMath::clamp01(s.elapsed/s.seconds),weight,s.holdGrip);
 if(!count||
    !BoltAimOwner(s)||!s.carrying||!verify(s,confirmed)||confirmed!=parts)return false;
 const bool written=DisplayLocalsPublish(s.skeleton,pose,s.definition,hash,1,count,output,true);
 if(written)s.holdGrip=count==1;
 if(written)s.scopeOrigin=true;
 s.sightStatus=written?bf2oe_ads_sight::Published:bf2oe_ads_sight::PublishFailed;
 return written;
}

static bool publish(void* skeleton,void* actor,bool parked){
 void* weapon=root_reload.weapon;
 void* context=root_reload.context;
 u32 parts=0,confirmed=0;
 if(!RootMechanicalOwnerReady(actor,weapon,context)||!RootMechanicalContributes(context)||
    !root_reload.instance||(!parked&&!verify(root_reload,parts)))return false;
 auto* pose=field<u8*>(skeleton,4);
 void* definition=field<void*>(skeleton,8);
 root_reload.sightStatus=bf2oe_ads_sight::MissingIdle;
 void* idle=mainIdle(context);
 if(parked&&(!idle||idle!=root_cache.parkedIdle||!(root_cache.parkedStorage==GripSpace::layout(idle)))){
  root_cache.valid=0;return false;
 }
 if(!prepare(actor,weapon,skeleton,definition,idle,root_reload.instance,root_reload.start)){
  root_reload.sightProof=0;return false;
 }
 root_reload.sightStatus=bf2oe_ads_sight::InvalidPose;
 if(!pose||!definition||field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=definition||
    field<u32>(skeleton,0x14)!=70)return false;
 const u32 rawHash=RootBytesHash(pose,70*72);
 PoseMatrix camera;for(u32 j=0;j<16;++j)camera.a[j]=field<float>(pose,j*4);
 if(!PoseRigid(camera))return false;
 const float seconds=field<float>(root_reload.bundle,0x1c);
 const float elapsed=field<float>(root_reload.instance,0x10);
 const float weight=field<float>(root_reload.instance,0x28);
 float phase=MovementMath::clamp01(elapsed/seconds);
 const auto& w=root_reload.cycle;
 if(root_reload.segmented&&w.begin>0&&w.end>w.begin&&seconds>w.end){
  // The native elapsed clock wraps inside the middle clip.
  phase=elapsed<w.begin?.5f*elapsed/w.begin:
        elapsed<=w.end?.5f:.5f+.5f*MovementMath::clamp01((elapsed-w.end)/(seconds-w.end));
 }
 const u32 last=parked?root_cache.parkedLast:MeshRoot+parts-1;
 u32 nativeParts=0;
 if(parked){
  if(!(root_cache.parkedStorage==reference.storage)){root_cache.valid=0;return false;}
  if(root_cache.parkedHands){
   if(last!=ParkedAds::Last||!reference.armReady)return false;
   // An authored mounted action can already be at the correct optic.
   // Keep its locals byte-for-byte, including native release and recoil.
   if(AdsArmVisibility::compatible(reference.paths,pose,camera,root_cache.relative)){
    root_reload.sightStatus=bf2oe_ads_sight::Ordinary;return false;
   }
  }else{
   if(last<56||last>ParkedAds::Last||reference.contiguous<=last)return false;
   const u32 slots=last-MeshRoot,all=(1u<<slots)-1;
   nativeParts=all^root_cache.parkedMask;
   if(nativeParts&&((nativeParts&~all)||ParkedAds::votes(root_cache.parkedMask)<=slots/2))return false;
  }
 }
 const u32 count=build(pose,definition,camera,reference.locals,reference.present,last,phase,weight,reference.holdGrip,parked);
 if(parked&&root_cache.parkedHands&&(!count||!protectedOutput(camera)))return false;
 // A dissenting movable attachment keeps the current native local.
 if(nativeParts&&count)for(u32 i=55;i<=last;i++)if(nativeParts&(1u<<(i-55)))
  output[i-1]=field<PoseMatrix>(pose,i*72);
 void* zoom=parked?field<void*>(weapon,0x18c):nullptr;
 if(!count||
    !RootMechanicalOwnerReady(actor,weapon,context)||
    !RootMechanicalContributes(context)||reference.instance!=root_reload.instance||
    (parked?(!root_cache.valid||idle!=root_cache.parkedIdle||!zoom||field<u32>(zoom,0xc)!=1||
       root_cache.actor!=actor||root_cache.weapon!=weapon||root_cache.context!=context||
       root_cache.skeleton!=skeleton||root_cache.pose!=pose||root_cache.definition!=definition||
       !ActionOwnerLive(root_cache_owner,actor,weapon)||!RootSkeletonProfile(skeleton)):
       (!verify(root_reload,confirmed)||parts!=confirmed)))return false;
 const bool written=DisplayLocalsPublish(skeleton,pose,definition,rawHash,1,count,output,true);
 if(written)reference.holdGrip=count==1;
 root_reload.sightStatus=written?bf2oe_ads_sight::Published:bf2oe_ads_sight::PublishFailed;
 return written;
}

static bool apply(void* skeleton,void* actor,u32 caller){
 if((!root_reload.sightProof&&!root_reload.sightPending)||!actor||actor!=root_reload.actor)return false;
 root_reload.sightStatus=bf2oe_ads_sight::PresentationBlocked;
 if(root_reload.exiting||caller!=(u32)RootHierarchyReturnAddress||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    field<void*>(actor,0x288)!=skeleton)return false;
 // The root-only fallback cannot publish a fixed 70-slot scope hold.
 // Still retire a pending sight check on re-entry or a normal optic would
 // remain blocked for the remainder of this reload.
 if(root_reload.rigRevision){
  if(root_cache.valid&&root_cache.rig.revision==root_reload.rigRevision&&root_cache.actor==actor&&
     root_cache.skeleton==skeleton&&root_cache.weapon==root_reload.weapon&&RootCurrentRig(actor,skeleton,true)){
   u32 parts=0;verify(root_reload,parts);
  }
  return false;
 }
 if(!default_side.owns&&root_cache.valid&&root_cache.parkedIdle&&root_cache.actor==actor&&root_cache.weapon==root_reload.weapon)return false;
 return RootSkeletonProfile(skeleton)&&!GestureOwnsPresentation()&&
    !GenericHolsterDisplayOwns(actor,root_reload.weapon)&&publish(skeleton,actor,false);
}
}
