#pragma once
#include "FirstPersonRig.h"
#include "GunParts.h"
#include "PoseSafety.h"
// Negative evidence only. Matching lengths do not prove ownership.
namespace GripSpace {
// Compare the current live header only. Never follow a cached track pointer.
struct Layout {
 void *data,*ids,*map;
 u32 count,last,format;
 bool operator==(const Layout& other)const{
  return data==other.data&&ids==other.ids&&map==other.map&&count==other.count&&last==other.last&&format==other.format;
 }
};
static Layout layout(void* clip){
 return {field<void*>(clip,0x40),field<void*>(clip,0x2c),field<void*>(clip,0x30),
         field<u32>(clip,0x28),field<u32>(clip,0x34),field<u32>(clip,0x3c)};
}
static bool segment(u32 bone){return bone==4||bone==7||bone==30||bone==33;}
static bool conflict(const PoseMatrix& a,const PoseMatrix& b){
 float aa=0,bb=0;
 for(u32 i=12;i<15;i++){aa+=a.a[i]*a.a[i];bb+=b.a[i]*b.a[i];}
 // Reject a scale change above 3:2, independent of flexion and absolute size.
 return aa*4>bb*9||bb*4>aa*9;
}
static bool shortChain(void* defs){
 return FirstPersonRig::armMask(defs,FirstPersonRig::Left)!=FirstPersonRig::FullArm||
        FirstPersonRig::armMask(defs,FirstPersonRig::Right)!=FirstPersonRig::FullArm;
}
static bool anchorMismatch(const PoseMatrix* reference,const u8* present,const u8* pose){
 const u32 slots[]={4,7,30,33};
 for(u32 i:slots)if(present[i]&&conflict(reference[i],field<PoseMatrix>((void*)pose,i*72)))return true;
 return false;
}
// Local segment length is independent of pose, recoil and deliberate
// hand release. Only a material change in both scale and absolute length
// justifies giving the chain back to the native animator.
static bool distorted(const u8* pose,const PoseMatrix* output){
 const u32 slots[]={4,7,30,33};
 for(u32 i:slots){
  const PoseMatrix& source=field<PoseMatrix>((void*)pose,i*72);
  const PoseMatrix& target=output[i-1];
  float a=0,b=0;
  for(u32 j=12;j<15;j++){a+=source.a[j]*source.a[j];b+=target.a[j]*target.a[j];}
  // A mixed pose can legitimately shorten a helper or cross the 3:2
  // asset test. Reserve late rejection for gross stretching or collapse.
  if(a>.0004f&&a<.25f&&(!(b>=0)||(b>.45f*.45f&&b>4*a)||(a>.12f*.12f&&b<.005f*.005f)))return true;
 }
 return false;
}
static bool follow(const PoseMatrix& liveMesh,const PoseMatrix& targetMesh,PoseMatrix& root){
 if(!PoseRigid(liveMesh)||!PoseRigid(targetMesh)||!PoseRigid(root))return false;
 root=PoseMul(PoseInv(liveMesh),PoseMul(targetMesh,root));
 return PoseRigid(root);
}
// Keep Root1 alone for a displaced local. For a bad arm chain with a good
// gun, first transport the gun endpoint onto the live grip.
static bool guard(u8* pose,const PoseMatrix& camera,PoseMatrix* output,u32& last,bool fullModel=true){
 if(last!=1&&last<54)return false;
 const auto& mesh=field<PoseMatrix>(pose,54*72);
 if(fullModel&&last>=54&&PoseSafety::detached(camera,output[0],mesh,output[53])){
  if(!PoseRigid(mesh))return false;
  last=1;
 }else if(last>=54&&distorted(pose,output)){
  if(!follow(mesh,output[53],output[0]))return false;
  last=1;
 }
 return !PoseSafety::unsafe(camera,field<PoseMatrix>(pose,72),output[0],last==1?mesh:output[53]);
}
}
