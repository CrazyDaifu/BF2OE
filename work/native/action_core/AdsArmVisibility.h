#pragma once
#include "AdsPoseBasis.h"
#include "FirstPersonRig.h"

// The mounted idle owns arm visibility. Never infer it from the weapon's
// origin, an action being blended, or a previous view of the same weapon.
namespace AdsArmVisibility {
struct Path {u8 count,slot[8];};
struct Paths {Path arm[2];};
static Paths fixed(void* defs){
 Paths paths={};
 for(u32 side=0;side<2;side++){
  const u32 first=side?FirstPersonRig::Right:FirstPersonRig::Left;
  const u32 mask=FirstPersonRig::armMask(defs,first);
  Path& path=paths.arm[side];
  for(u32 i=0;i<FirstPersonRig::ArmSlots;i++)if(mask&(1u<<i))path.slot[path.count++]=(u8)(first+i);
 }
 return paths;
}
// Semantic paths are read-only. Require the same inverse slot mapping
// as the camera/root/mesh before sampling any optional arm track.
template<class Rig> static Paths mapped(void* idle,const Rig& rig){
 Paths paths={};
 auto ids=field<unsigned short*>(idle,0x2c),map=field<unsigned short*>(idle,0x30);
 const u32 count=field<u32>(idle,0x28),last=field<u32>(idle,0x34);
 if(!ids||!map||!count||count>256||last>=256)return {};
 for(u32 side=0;side<2;side++){
  const auto& a=rig.arms[side];
  if(a.count<4||a.count>8)return {};
  for(u32 i=0;i<a.count;i++){
   const u32 k=a.slot[i];
   if(k>=rig.count||k>last||map[k]>=count||ids[map[k]]!=k)return {};
   paths.arm[side].slot[i]=(u8)k;
  }
  paths.arm[side].count=a.count;
 }
 return paths;
}
// Transform just the wrist point up its parent path. On ordinary weapons
// the first wrist rejects the candidate before sampling another frame.
template<class Read>
static bool behind(const Paths& paths,const PoseMatrix& base,Read read,bool evidence){
 for(int side=1;side>=0;--side){
  const Path& path=paths.arm[side];
  if(path.count<4||path.count>8)return false;
  float x=0,y=0,z=0;
  for(u32 i=path.count;i>0;--i){
   PoseMatrix m;
   if(!read(path.slot[i-1],m))return false;
   const float u=x*m.a[0]+y*m.a[4]+z*m.a[8]+m.a[12];
   const float v=x*m.a[1]+y*m.a[5]+z*m.a[9]+m.a[13];
   z=x*m.a[2]+y*m.a[6]+z*m.a[10]+m.a[14];x=u;y=v;
  }
  const float depth=x*base.a[2]+y*base.a[6]+z*base.a[10]+base.a[14];
  if(!(depth<(evidence?(side?-.10f:-.02f):-.01f)))return false;
 }
 return true;
}
static bool hidden(void* idle,const Paths& paths,u32 mesh=54,
                   const PoseMatrix* firstBase=nullptr,const PoseMatrix* firstGun=nullptr){
 if(!idle)return false;
 const u32 n=field<unsigned short>(idle,0x3c);
 if(!n||n>10000)return false;
 PoseMatrix gun;
 const u32 frames[]={0,n/2,n-1};
 for(u32 i=0;i<3;i++){
  const u32 frame=frames[i];
  if(i&&frame==frames[i-1])continue;
  auto read=[&](u32 k,PoseMatrix& m){return RootReadAssetFrame(idle,k,frame,&m);};
  if(!i&&firstBase&&firstGun){
   if(!behind(paths,*firstBase,read,true))return false;
   gun=*firstGun;continue;
  }
  PoseMatrix camera,root,part;
  if(!read(0,camera)||!read(1,root))return false;
  const PoseMatrix base=PoseMul(root,PoseInv(camera));
  if(!behind(paths,base,read,true)||!read(mesh,part))return false;
  const PoseMatrix sample=PoseMul(part,base);
  if(!i)gun=sample;
  else if(!PoseBaseline::agrees(gun,sample))return false;
 }
 return true;
}
static bool liveBehind(const Paths& paths,u8* pose,const PoseMatrix& base){
 return behind(paths,base,[pose](u32 k,PoseMatrix& m){
  m=field<PoseMatrix>(pose,k*72);return PoseRigid(m);
 },false);
}
static bool compatible(const Paths& paths,u8* pose,const PoseMatrix& camera,const PoseMatrix& target){
 const PoseMatrix base=PoseMul(field<PoseMatrix>(pose,72),PoseInv(camera));
 const PoseMatrix gun=PoseMul(field<PoseMatrix>(pose,54*72),base);
 return PoseBaseline::agrees(gun,target)&&liveBehind(paths,pose,base);
}
static bool safe(const Paths& paths,const PoseMatrix* out,const PoseMatrix& camera){
 return behind(paths,PoseMul(out[0],PoseInv(camera)),[out](u32 k,PoseMatrix& m){
  m=out[k-1];return true;
 },false);
}
}
