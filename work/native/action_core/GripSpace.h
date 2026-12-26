#pragma once
#include "FirstPersonRig.h"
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
static bool follow(const PoseMatrix& liveMesh,const PoseMatrix& targetMesh,PoseMatrix& root){
 if(!PoseRigid(liveMesh)||!PoseRigid(targetMesh)||!PoseRigid(root))return false;
 root=PoseMul(PoseInv(liveMesh),PoseMul(targetMesh,root));
 return PoseRigid(root);
}
}
