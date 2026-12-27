#pragma once
#include "UniversalRigidPose.h"
namespace PoseBaseline {
// All comparisons use row-vector equipment transforms in camera space.
static bool sample(void* clip,u32 frame,PoseMatrix& camera,PoseMatrix& gun,u32 slot=54){
 PoseMatrix root,mesh;
 if(!RootReadAssetFrame(clip,0,frame,&camera)||!RootReadAssetFrame(clip,1,frame,&root)||
    !RootReadAssetFrame(clip,slot,frame,&mesh))return false;
 gun=PoseMul(PoseMul(mesh,root),PoseInv(camera));
 return PoseRigid(gun);
}
static float separation2(const PoseMatrix& a,const PoseMatrix& b){
 float d=0;for(u32 i=12;i<15;i++){const float v=a.a[i]-b.a[i];d+=v*v;}return d;
}
static float turn2(const PoseMatrix& a,const PoseMatrix& b){
 float d=0;
 for(u32 i=0;i<3;i++)for(u32 j=0;j<3;j++){
  const float v=a.a[4*i+j]-b.a[4*i+j];d+=v*v;
 }
 return d;
}
static bool agrees(const PoseMatrix& a,const PoseMatrix& b){
 return separation2(a,b)<=.000025f&&turn2(a,b)<=.00060922f;
}
static bool visible(const PoseMatrix& p){
 return p.a[12]*p.a[12]+p.a[13]*p.a[13]<.09f&&p.a[14]>-.1f&&p.a[14]<.6f;
}
}
