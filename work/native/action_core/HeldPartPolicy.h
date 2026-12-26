#pragma once
// Only on the first settled frame of a requested visual gesture. Never infer
// attachment from a stationary pair, or retain an old asset pointer.
namespace HeldPartPolicy {
struct Observation {PoseMatrix wrist[2],part[2];};
static bool local(void* pose,void* clip,u32 frame,u32 bone,PoseMatrix& value){
 if(!clip){
  for(u32 i=0;i<16;i++)value.a[i]=field<float>(pose,72*bone+4*i);
  return PoseRigid(value);
 }
 // A sparse BAF maps slots to tracks. Confirm the inverse before sampling.
 const u32 count=field<u32>(clip,0x28),last=field<u32>(clip,0x34);
 auto* ids=field<unsigned short*>(clip,0x2c);
 auto* map=field<unsigned short*>(clip,0x30);
 return bone<=last&&last<70&&count&&count<=70&&ids&&map&&map[bone]<count&&ids[map[bone]]==bone&&
        RootReadAssetFrame(clip,bone,frame,&value);
}
static bool read(void* pose,void* clip,u32 frame,const u32* masks,u32 parts,Observation& out){
 for(u32 side=0;side<2;side++){
  const u32 first=side?FirstPersonRig::Right:FirstPersonRig::Left;
  PoseMatrix m=PoseIdentity();
  for(u32 i=0;i<FirstPersonRig::ArmSlots;i++)if(masks[side]&(1u<<i)){
   PoseMatrix p;
   if(!local(pose,clip,frame,first+i,p))return false;
   if(i==FirstPersonRig::Wrist&&masks[side]==FirstPersonRig::DirectArm&&
      p.a[12]*p.a[12]+p.a[13]*p.a[13]+p.a[14]*p.a[14]<.18f*.18f)return false;
   m=PoseMul(p,m);
  }
  out.wrist[side]=m;
 }
 for(u32 i=0;i<parts;i++)if(!local(pose,clip,frame,FirstPersonRig::Equipment+i,out.part[i]))return false;
 return true;
}
// Return the near wrist only if the other is distinctly farther away.
// These are coarse candidates, never a decision about occupancy.
static int nearSide(const Observation& s,u32 part){
 const float l=AdsReloadGrip::distance2(s.wrist[0],s.part[part]),r=AdsReloadGrip::distance2(s.wrist[1],s.part[part]);
 if(l<.22f*.22f&&r>.30f*.30f)return 0;
 if(r<.22f*.22f&&l>.30f*.30f)return 1;
 return -1;
}
// Compare the wrist in the moving part's own space. Require rigid linkage
// across deployment AND a positive release of the opposite wrist.
static bool follows(const Observation& live,const Observation* deploy,u32 part,u32 side){
 const PoseMatrix inv=PoseInv(live.part[part]);
 const PoseMatrix held=PoseMul(live.wrist[side],inv),other=PoseMul(live.wrist[1-side],inv);
 bool separate=false;
 for(u32 i=0;i<3;i++){
  const PoseMatrix ref=PoseInv(deploy[i].part[part]);
  const PoseMatrix a=PoseMul(deploy[i].wrist[side],ref);
  float dot=0;
  for(u32 r=0;r<3;r++)for(u32 j=0;j<3;j++)dot+=held.a[r*4+j]*a.a[r*4+j];
  if(!(dot>2.995128f&&AdsReloadGrip::distance2(held,a)<.008f*.008f))return false;
  const PoseMatrix b=PoseMul(deploy[i].wrist[1-side],ref);
  if(AdsReloadGrip::classify(other,b)==2)separate=true;
 }
 return separate;
}
static bool blocksLeft(void* weapon,void* context,void* skeleton){
 void* pose=field<void*>(skeleton,4);void* defs=field<void*>(skeleton,8);
 const u32 masks[]={FirstPersonRig::armMask(defs,FirstPersonRig::Left),FirstPersonRig::armMask(defs,FirstPersonRig::Right)};
 if(!pose||!masks[0]||!masks[1])return false;
 Observation live;
 if(!read(pose,nullptr,0,masks,1,live))return false;
 const int primary=nearSide(live,0);if(primary<0)return false;
 // A long gun can be braced against the left wrist during deployment.
 // Require a parked right hand or a second, independently held part.
 bool parked=false;
 if(primary==0){
  PoseMatrix camera,root;
  if(!local(pose,nullptr,0,0,camera)||!local(pose,nullptr,0,1,root))return false;
  const PoseMatrix basis=PoseMul(root,PoseInv(camera));
  const PoseMatrix right=PoseMul(live.wrist[1],basis);
  parked=right.a[13]<-.40f&&right.a[14]>=0&&
   VaultPresentation::handPose((u8*)pose,basis,FirstPersonRig::Right,masks[1])==VaultPresentation::HandPose::Parked;
 }
 if(!parked&&(!local(pose,nullptr,0,55,live.part[1])||nearSide(live,1)!=1-primary||WeaponFirstPersonPartLimit(weapon)<2))return false;
 void* clip=RootSingleAnimation(RootSingleBundle(RootNamedTrigger(context,"startup")));
 if(!clip||!field<u8>(clip,0))return false;
 const u32 frames=field<unsigned short>(clip,0x3c);if(frames<3||frames>10000)return false;
 Observation deployment[3];const u32 times[]={0,frames/2,frames-1};
 for(u32 i=0;i<3;i++)if(!read(nullptr,clip,times[i],masks,parked?1:2,deployment[i]))return false;
 return follows(live,deployment,0,primary)&&(parked||follows(live,deployment,1,1-primary));
}
}
