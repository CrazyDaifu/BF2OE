#pragma once

namespace ScopedReloadPresentation {
constexpr u32 MeshRoot=54,LastBone=69;
struct Reference {
 void *actor,*weapon,*skeleton,*definition,*animation,*storage,*instance;
 u32 start;
 bool usable;
 PoseMatrix locals[LastBone+1];
 bool present[LastBone+1];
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

static bool prepare(void* actor,void* weapon,void* skeleton,void* definition,void* animation){
 if(!animation||!field<u8>(animation,0))return false;
 void* storage=field<void*>(animation,0x40);
 if(reference.actor==actor&&reference.weapon==weapon&&reference.skeleton==skeleton&&
    reference.definition==definition&&reference.animation==animation&&reference.storage==storage&&
    reference.instance==root_reload.instance&&reference.start==root_reload.start)return reference.usable;
 reference.actor=actor;reference.weapon=weapon;reference.skeleton=skeleton;
 reference.definition=definition;reference.animation=animation;reference.storage=storage;
 reference.instance=root_reload.instance;reference.start=root_reload.start;
 for(u32 bone=0;bone<=LastBone;++bone)
  reference.present[bone]=RootReadAssetPose(animation,bone,&reference.locals[bone]);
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

static bool verify(void* actor,void* weapon,u32& parts){
 if(!root_reload.sightProof)return false;
 const bool resuming=root_reload.sightProof==bf2oe_ads_sight::ResumeRequest;
 if(RootAdsSightProof(actor,weapon,root_reload.sightProof,root_reload.sightStatus,&parts)){
  if(resuming)root_reload.checkSightDraw=true;
  return true;
 }
 // The zoom setter runs before the renderer switches to its ADS model.
 if(resuming&&(root_reload.sightStatus==bf2oe_ads_sight::InvalidOwner||
               root_reload.sightStatus==bf2oe_ads_sight::ChangedView))return false;
 // A transient display veto may retry the same proof. Never reacquire a lost view.
 if(root_reload.sightStatus!=bf2oe_ads_sight::Busy)root_reload.sightProof=0;
 return false;
}

static bool publish(void* skeleton,void* actor){
 void* weapon=root_reload.weapon;
 void* context=root_reload.context;
 u32 parts=0,confirmed=0;
 if(!RootMechanicalOwnerReady(actor,weapon,context)||!RootMechanicalContributes(context)||
    !root_reload.instance||!verify(actor,weapon,parts))return false;
 auto* pose=field<u8*>(skeleton,4);
 void* definition=field<void*>(skeleton,8);
 root_reload.sightStatus=bf2oe_ads_sight::MissingIdle;
 if(!prepare(actor,weapon,skeleton,definition,mainIdle(context))){
  root_reload.sightProof=0;return false;
 }
 root_reload.sightStatus=bf2oe_ads_sight::InvalidPose;
 if(!pose||!definition||field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=definition||
    field<u32>(skeleton,0x14)!=70)return false;
 const u32 rawHash=RootBytesHash(pose,70*72);
 const auto& locals=reference.locals;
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
 const PoseMatrix idle=PoseMul(PoseMul(locals[MeshRoot],locals[1]),PoseInv(locals[0]));
 const PoseMatrix shown=feedback(idle,phase,MovementMath::clamp01(weight));
 output[0]=PoseMul(PoseInv(locals[MeshRoot]),PoseMul(shown,camera));
 // Only the verified LOD's consecutive mesh tracks belong to this view.
 const u32 last=MeshRoot+parts-1;
 for(u32 bone=2;bone<=last;++bone){
  if(reference.present[bone])output[bone-1]=locals[bone];
  else for(u32 j=0;j<16;++j)output[bone-1].a[j]=field<float>(pose,bone*72+j*4);
 }
 if(!PoseRigid(output[0])||!RootMechanicalOwnerReady(actor,weapon,context)||
    !RootMechanicalContributes(context)||reference.instance!=root_reload.instance||
    !verify(actor,weapon,confirmed)||parts!=confirmed)return false;
 const bool written=DisplayLocalsPublish(skeleton,pose,definition,rawHash,1,last,output,true);
 root_reload.sightStatus=written?bf2oe_ads_sight::Published:bf2oe_ads_sight::PublishFailed;
 return written;
}

static bool apply(void* skeleton,void* actor,u32 caller){
 if(!root_reload.sightProof||!actor||actor!=root_reload.actor)return false;
 root_reload.sightStatus=bf2oe_ads_sight::PresentationBlocked;
 if(root_reload.exiting||caller!=(u32)RootHierarchyReturnAddress||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    field<void*>(actor,0x288)!=skeleton)return false;
 return RootSkeletonProfile(skeleton)&&!GestureOwnsPresentation()&&
    !GenericHolsterDisplayOwns(actor,root_reload.weapon)&&publish(skeleton,actor);
}
}
