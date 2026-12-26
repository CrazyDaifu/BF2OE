#pragma once
#include "GripSpace.h"
// Some HIP fire clips begin and end in a separate raised firing stance.
// SIDE already sets the hold. Keep only the clip's motion relative to that
// stance, before native fades and overlapping random shots are mixed.
namespace SideFirePose {
struct Basis {
 void *asset;GripSpace::Layout storage;void* hip;GripSpace::Layout hipStorage;void *context,*weapon;
 u32 generation,frames,armShape;
 bool adjust;
 PoseMatrix cameraInv,gunInv;
};
static Basis cache[8]={};
static u32 cursor;

static bool sample(void* clip,u32 frame,PoseMatrix& camera,PoseMatrix& gun){
 PoseMatrix root,mesh;
 if(!RootReadAssetFrame(clip,0,frame,&camera)||!RootReadAssetFrame(clip,1,frame,&root)||
    !RootReadAssetFrame(clip,54,frame,&mesh))return false;
 gun=PoseMul(PoseMul(mesh,root),PoseInv(camera));
 return PoseRigid(gun);
}
static float alignment(const PoseMatrix& a,const PoseMatrix& b){
 float sum=0;
 for(u32 row=0;row<3;row++)for(u32 col=0;col<3;col++)sum+=a.a[row*4+col]*b.a[row*4+col];
 return (sum-1)*.5f;
}
static bool raised(const PoseMatrix& idle,const PoseMatrix& start,const PoseMatrix& end){
 // Require a sustained lateral offset and a change of orientation.
 // Ordinary recoil or a clip that returns to idle must stay native.
 const float x=start.a[12]-idle.a[12],y=end.a[12]-idle.a[12];
 if(!(x*y>0&&(x>.10f||x<-.10f)&&(y>.10f||y<-.10f)))return false;
 float drift=0;
 for(int i=12;i<15;i++){const float delta=end.a[i]-start.a[i];drift+=delta*delta;}
 const float angle=alignment(idle,start);
 return drift*4<x*x&&angle>0&&angle<.8660254f&&alignment(start,end)>.9659258f;
}
// A raised gun alone does not prove that both hands stay on their grips.
// Check only positive candidates, once per cached clip and arm topology.
static bool gripClose(const PoseMatrix& a,const PoseMatrix& b){
 float drift=0;
 for(int i=12;i<15;i++){const float d=a.a[i]-b.a[i];drift+=d*d;}
 return drift<=.03f*.03f&&alignment(a,b)>=.92718385f;
}
static bool fixedGrips(void* asset,u32 frames,u32 left,u32 right,const PoseMatrix* hip=nullptr){
 if(!left||!right)return false;
 PoseMatrix first[2];u32 previous=~0u;
 for(u32 step=0;step<=4;step++){
  const u32 frame=((frames-1)*step+2)/4;
  if(frame==previous)continue;
  previous=frame;
  PoseMatrix gun;
  if(!RootReadAssetFrame(asset,FirstPersonRig::Equipment,frame,&gun))return false;
  for(u32 side=0;side<2;side++){
   const u32 mask=side?right:left,base=side?FirstPersonRig::Right:FirstPersonRig::Left;
   PoseMatrix hand=PoseInv(gun);
   for(u32 i=0;i<FirstPersonRig::ArmSlots;i++)if(mask&(1u<<i)){
    PoseMatrix local;
    if(!RootReadAssetFrame(asset,base+i,frame,&local))return false;
    if(hip&&GripSpace::segment(base+i)&&GripSpace::conflict(local,hip[base+i]))return false;
    hand=PoseMul(local,hand);
   }
   if(!frame)first[side]=hand;
   else if(!gripClose(first[side],hand))return false;
  }
 }
 return true;
}
// Only a positive candidate needs this independent frame/time check.
// At t=0 the motion delta must be identity. Reject mismatched anchors
// before publishing a cached correction, never during an active blend.
static bool sameAnchor(const PoseMatrix& a,const PoseMatrix& b){
 for(u32 i=0;i<16;i++){
  const float d=a.a[i]-b.a[i];
  if(!(d>=-.001f&&d<=.001f))return false;
 }
 return true;
}
static bool startsAt(void* asset,const PoseMatrix& camera,const PoseMatrix& gun){
 PoseMatrix c,r,g;
 return WeaponFireRead(asset,0,0,c)&&sameAnchor(c,camera)&&
        WeaponFireRead(asset,1,0,r)&&WeaponFireRead(asset,54,0,g)&&
        sameAnchor(PoseMul(PoseMul(g,r),PoseInv(c)),gun);
}
static const Basis* reference(void* asset,const DefaultSideBasisCache& b,void* definition){
 const u32 left=FirstPersonRig::armMask(definition,FirstPersonRig::Left);
 const u32 right=FirstPersonRig::armMask(definition,FirstPersonRig::Right);
 const u32 shape=left|(right<<FirstPersonRig::ArmSlots);
 const u32 frames=field<unsigned short>(asset,0x3c);
 const auto storage=GripSpace::layout(asset),hipStorage=GripSpace::layout(b.hip);
 for(const auto& item:cache)if(item.asset==asset&&item.storage==storage&&item.frames==frames&&item.armShape==shape&&
    item.hip==b.hip&&item.hipStorage==hipStorage&&item.context==b.context&&
    item.weapon==default_side.weapon&&item.generation==b.generation)return item.adjust?&item:nullptr;
 PoseMatrix cam,first,unused,last;
 if(!sample(asset,0,cam,first)||!sample(asset,frames-1,unused,last))return nullptr;
 const PoseMatrix idle=PoseMul(PoseMul(b.hipPose[54],b.hipPose[1]),PoseInv(b.hipPose[0]));
 bool adjust=raised(idle,first,last);
 if(adjust&&frames>2){
  PoseMatrix middle;
  if(!sample(asset,frames/2,unused,middle))return nullptr;
  adjust=raised(idle,first,middle);
 }
 // For an unproved arm space leave the native shot contribution intact.
 if(adjust)adjust=left==FirstPersonRig::FullArm&&right==FirstPersonRig::FullArm&&
   b.hipBone[4]&&b.hipBone[7]&&b.hipBone[30]&&b.hipBone[33]&&
   fixedGrips(asset,frames,left,right,b.hipPose)&&startsAt(asset,cam,first);
 Basis& item=cache[cursor++%8];
 item={asset,storage,b.hip,hipStorage,b.context,default_side.weapon,b.generation,frames,shape,adjust,PoseInv(cam),PoseInv(first)};
 return item.adjust?&item:nullptr;
}

static bool build(WeaponFirePose::View& view,const Basis& basis,const DefaultSideBasisCache& b,float time){
 void* asset=basis.asset;
 PoseMatrix camera,root,gun;
 if(!WeaponFireRead(asset,0,time,camera)||!WeaponFireRead(asset,1,time,root)||!WeaponFireRead(asset,54,time,gun))return false;
 const PoseMatrix delta=PoseMul(basis.gunInv,PoseMul(PoseMul(gun,root),PoseInv(camera)));
 const PoseMatrix shownCamera=PoseMul(PoseMul(camera,basis.cameraInv),b.hipPose[0]);
 const PoseMatrix shownRoot=PoseMul(PoseMul(b.hipPose[1],PoseInv(b.hipPose[0])),PoseMul(delta,shownCamera));
 const PoseMatrix parts=PoseMul(PoseInv(gun),b.hipPose[54]);
 const u32 count=field<u32>(asset,0x28);
 const auto* ids=field<unsigned short*>(asset,0x2c);
 u32 tracks=0,limit=0;
 for(u32 i=0;i<70;i++)view.map[i]=65535;
 for(u32 i=0;i<count;i++){
  const u32 bone=ids[i];
  if(bone>=70||view.map[bone]!=65535||!WeaponFireTrackMatches(asset,bone,i))return false;
  PoseMatrix out;
  if(bone>54){
   // The active belt, case and bolt tracks move in the gun's own space.
   if(!WeaponFireRead(asset,bone,time,out)){
    if(!WeaponEmptyRotationTrack(asset,i))return false;
    if(!limit)limit=WeaponFirstPersonPartLimit(basis.weapon);
    if(!limit||bone-54<limit)return false;
    continue;
   }
   out=PoseMul(out,parts);
  }else{
   if(!b.hipBone[bone])return false;
   out=bone==0?shownCamera:bone==1?shownRoot:b.hipPose[bone];
  }
  if(!PoseRigid(out))return false;
  float rotation[4];BafLocalPose::rotation(out,rotation);
  if(!WeaponFirePose::Encode(view,tracks,rotation,out.a+12,14))return false;
  view.ids[tracks]=(unsigned short)bone;view.map[bone]=(unsigned short)tracks++;
 }
 if(view.map[0]==65535||view.map[1]==65535||view.map[54]==65535)return false;
 WeaponFireFinishView(view,asset,tracks,14);
 return true;
}

static bool current(void* skeleton){
 const auto& pass=default_side_pass;
 return pass.depth==1&&!pass.failed&&!pass.slide&&!pass.mechanical&&pass.owns&&pass.side&&
  pass.skeleton==skeleton&&pass.pose==field<void*>(skeleton,4)&&pass.thread==DisplayPoseThread()&&
  pass.generation==default_side.generation&&pass.context==default_side.contract.context;
}

static bool apply(void* instance,void* skeleton){
 const auto& c=default_side.contract;
 if(!instance||!skeleton||!default_side.valid||!c.genericGrip||!c.hipFire||!c.adsFire||
    !default_side.motion.side||default_side.presentationOnly||display_scope.locked||
    !current(skeleton)||GestureOwnsPresentation())return false;
 void* bundle=field<void*>(instance,8);void* trigger=field<void*>(instance,12);
 if(!trigger||!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||
    !DefaultSideHud()||!WeaponNativeFireOwns(c.hipFire,trigger,bundle)||
    WeaponNativeFireOwns(c.adsFire,trigger,bundle)||DefaultSidePendingScopeHandoff()||
    !DefaultSidePoseActive()||field<void*>(default_side.actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton)||
    !DefaultSideMember(c.context,instance))return false;
 void* asset=DefaultSideNativeAnimation(bundle);
 if(!WeaponFireAsset(asset)||!WeaponFireAsset(c.hipAnimation)||asset==c.hipAnimation||
    field<float>(field<void*>(field<void*>(bundle,4),0),8)!=0||!DefaultSideBasis())return false;
 const auto& b=default_side_basis;
 if(b.morphActive||b.hip!=c.hipAnimation)return false;
 const auto* basis=reference(asset,b,field<void*>(skeleton,8));if(!basis)return false;
 u32 before=0,after=0;if(!DefaultSideQueueCount(skeleton,before))return false;
 typedef void (__thiscall* Sample)(void*,void*);
 engine<Sample>(0x7fe200)(instance,skeleton);
 // Once sampled, every failure leaves that one native contribution alone.
 if(!DefaultSideQueueCount(skeleton,after)||after!=before+1||display_scope.locked||!current(skeleton)||
    !DefaultSideHud()||basis->generation!=default_side.generation||basis->weapon!=default_side.weapon||
    basis->context!=c.context||!DefaultSideMember(c.context,instance)||field<void*>(instance,8)!=bundle||
    field<void*>(instance,12)!=trigger||!(GripSpace::layout(asset)==basis->storage)||b.hip!=basis->hip||
    !(GripSpace::layout(b.hip)==basis->hipStorage))return true;
 auto* queue=field<u8*>(skeleton,0x3c)+before*28;
 const float time=field<float>(queue,8);
 if(field<void*>(queue,4)!=asset||field<void*>(queue,0x14)||!(time>=0&&time<=60))return true;
 auto* view=WeaponFirePose::Acquire(skeleton);if(!view)return true;
 if(!build(*view,*basis,b,time)||!current(skeleton)||!DefaultSideHud()||
    !DefaultSideQueueCount(skeleton,after)||after!=before+1||
    field<u8*>(skeleton,0x3c)+before*28!=queue||field<void*>(queue,4)!=asset||field<float>(queue,8)!=time||
    field<void*>(queue,0x14)||display_scope.locked||field<void*>(instance,8)!=bundle||
    field<void*>(instance,12)!=trigger||!DefaultSideMember(c.context,instance)){
  WeaponFirePose::Cancel(view);return true;
 }
 *reinterpret_cast<void**>(queue+4)=view->asset;*reinterpret_cast<float*>(queue+8)=0;
 return true;
}
}
