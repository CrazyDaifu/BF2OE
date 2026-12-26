#pragma once
// Transfer direction, not authored joint offsets. The detached helper
// tracks still skin the sleeve, so the whole forearm follows the elbow.
namespace ArmRetarget {
// A short wrist bypasses helper bones that still deform the sleeve.
// Transfer only the wrist local between the two parent spaces, in row order.
static bool skippedWristParents(const PoseMatrix& forearm,const PoseMatrix& twist,u32 mask,PoseMatrix& out){
 if(!PoseRigid(twist))return false;
 if(mask==(FirstPersonRig::DirectArm|8u)){out=twist;return true;}
 if(mask!=FirstPersonRig::DirectArm||!PoseRigid(forearm))return false;
 out=PoseMul(twist,forearm);
 return PoseRigid(out);
}
static bool wristToFullChain(PoseMatrix& wrist,const PoseMatrix& forearm,const PoseMatrix& twist,u32 mask){
 if(!PoseRigid(wrist))return false;
 if(mask==FirstPersonRig::FullArm)return true;
 PoseMatrix parents;
 if(!skippedWristParents(forearm,twist,mask,parents))return false;
 const PoseMatrix local=PoseMul(wrist,PoseInv(parents));
 if(!PoseRigid(local))return false;
 wrist=local;
 return true;
}
static bool wristFromFullChain(PoseMatrix& wrist,const PoseMatrix& forearm,const PoseMatrix& twist,u32 mask){
 if(!PoseRigid(wrist))return false;
 if(mask==FirstPersonRig::FullArm)return true;
 PoseMatrix parents;
 if(!skippedWristParents(forearm,twist,mask,parents))return false;
 const PoseMatrix local=PoseMul(wrist,parents);
 if(!PoseRigid(local))return false;
 wrist=local;
 return true;
}

struct Axis {float x,y,z;};
static Axis between(const PoseMatrix& a,const PoseMatrix& b){
 return {b.a[12]-a.a[12],b.a[13]-a.a[13],b.a[14]-a.a[14]};
}
static bool turn(PoseMatrix& joint,Axis a,Axis b){
 float length=PoseSqrt((a.x*a.x+a.y*a.y+a.z*a.z)*(b.x*b.x+b.y*b.y+b.z*b.z));
 float w=length+a.x*b.x+a.y*b.y+a.z*b.z;
 if(!(length>1.e-6f&&w>.005f*length))return false;
 PoseQuat q=PoseUnit({a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,w});
 PoseMatrix rotated=PoseMul(joint,PoseFromQuat(q));
 for(u32 i=12;i<15;i++)rotated.a[i]=joint.a[i];
 joint=rotated;return PoseRigid(joint);
}
// Target is a complete authored arm already compensated into root space.
// Native contains untouched target-rig locals; publish only after both solves.
static bool apply(PoseMatrix* target,void* native,u32 mask,float weight){
 if(mask==FirstPersonRig::FullArm)return true;
 if(!native||(mask!=FirstPersonRig::DirectArm&&mask!=(FirstPersonRig::DirectArm|8u))||!(weight>=0&&weight<=1))return false;
 PoseMatrix original[6];
 for(u32 i=0;i<6;i++){
  original[i]=field<PoseMatrix>(native,i*72);
  if(!PoseRigid(original[i])||!PoseRigid(target[i]))return false;
 }
 PoseMatrix goal=PoseMul(target[1],target[0]),bend=PoseMul(target[2],goal),tip=bend;
 for(u32 i=3;i<=5;i++)tip=PoseMul(target[i],tip);
 PoseMatrix collar=original[0],shoulder=PoseMul(original[1],collar);
 PoseMatrix elbow=PoseMul(original[2],shoulder);
 if(!turn(shoulder,between(shoulder,elbow),between(goal,bend)))return false;
 for(u32 i=12;i<15;i++){collar.a[i]+=goal.a[i]-shoulder.a[i];shoulder.a[i]=goal.a[i];}
 elbow=PoseMul(original[2],shoulder);
 PoseMatrix wrist=elbow;
 for(u32 i=3;i<=5;i++)if(mask&(1u<<i))wrist=PoseMul(original[i],wrist);
 if(!turn(elbow,between(elbow,wrist),between(bend,tip)))return false;
 PoseMatrix result[3]={collar,PoseMul(shoulder,PoseInv(collar)),PoseMul(elbow,PoseInv(shoulder))};
 for(u32 i=0;i<3;i++){
  if(i)for(u32 j=12;j<15;j++)result[i].a[j]=original[i].a[j];
  if(weight<1)result[i]=weight>0?RootArmInterpolate(original[i],result[i],weight):original[i];
  if(!PoseRigid(result[i]))return false;
 }
 for(u32 i=0;i<26;i++){
  PoseMatrix value=i<3?result[i]:field<PoseMatrix>(native,i*72);
  if(!PoseRigid(value))return false;
  target[i]=value;
 }
 return true;
}
}
