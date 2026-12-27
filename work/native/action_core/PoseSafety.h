#pragma once
#include "UniversalRigidPose.h"

// Camera-space evidence shared by asset admission and the last writer.
// Compare the proposed correction to the live pose, never to a previous
// frame: authored recoil, reload travel and equipment removal can be large.
namespace PoseSafety {
static bool lifted(float shown,float source){
 return shown>.65f&&shown-source>.7f;
}
static float axis(const PoseMatrix& p,const PoseMatrix& camera,u32 row){
 float v=0;
 for(u32 j=0;j<3;j++)v+=(p.a[12+j]-camera.a[12+j])*camera.a[4*row+j];
 return v;
}
static bool large(const PoseMatrix& a,const PoseMatrix& b){
 const float x=a.a[12]-b.a[12],y=a.a[13]-b.a[13],z=a.a[14]-b.a[14];
 return x*x+y*y+z*z>=.45f*.45f;
}
// Only a full-model writer can discard a dislocated equipment local.
// The matching scoped snapshot bypasses this policy.
static bool detached(const PoseMatrix& camera,const PoseMatrix& root,
                     const PoseMatrix& live,const PoseMatrix& proposed){
 if(!large(live,proposed))return false;
 const PoseMatrix shown=PoseMul(proposed,root);
 const float up=axis(shown,camera,1),depth=axis(shown,camera,2);
 if(up<=.65f&&depth>=-.25f)return false;
 const PoseMatrix source=PoseMul(live,root);
 return lifted(up,axis(source,camera,1))||(depth<-.25f&&axis(source,camera,2)>.05f);
}
static bool unsafe(const PoseMatrix& camera,const PoseMatrix& raw,const PoseMatrix& root,
                   const PoseMatrix& gun){
 if(!large(raw,root))return false;
 // Compare the SAME equipment local on both roots. A part deliberately
 // moved by the asset is not by itself a reason to reject a native pose.
 const PoseMatrix shown=PoseMul(gun,root);
 const float up=axis(shown,camera,1),depth=axis(shown,camera,2);
 if(up<=.65f&&depth>=-.25f)return false;
 const PoseMatrix source=PoseMul(gun,raw);
 return (lifted(up,axis(source,camera,1))&&axis(root,camera,1)-axis(raw,camera,1)>.45f)||
        (depth<-.25f&&axis(source,camera,2)>.05f&&axis(raw,camera,2)-axis(root,camera,2)>.45f);
}
}
