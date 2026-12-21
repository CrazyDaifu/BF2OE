#pragma once
// Only raw animation tracks cross this boundary. B420 6D9180 and generated
// poses are already local matrices. Conjugate the rotation alone:
// translation is stored in the same axes on both sides.
namespace BafLocalPose {
static bool decode(PoseQuat stored,const float* position,PoseMatrix& out){
 const float n=stored.x*stored.x+stored.y*stored.y+stored.z*stored.z+stored.w*stored.w;
 if(!(n>.98f&&n<1.02f))return false;
 out=PoseFromQuat(PoseUnit({-stored.x,-stored.y,-stored.z,stored.w}));
 for(u32 i=0;i<3;i++)out.a[12+i]=position[i];
 return PoseRigid(out);
}
static void rotation(const PoseMatrix& local,float (&stored)[4]){
 const PoseQuat q=PoseFromMatrix(local);
 // Match PoseFromMatrix(transposed rotation) even for large angles.
 // Its nonpositive trace branches choose a positive dominant XYZ component.
 if(local.a[0]+local.a[5]+local.a[10]>0){
  stored[0]=-q.x;stored[1]=-q.y;stored[2]=-q.z;stored[3]=q.w;
 }else{
  stored[0]=q.x;stored[1]=q.y;stored[2]=q.z;stored[3]=-q.w;
 }
}
}
