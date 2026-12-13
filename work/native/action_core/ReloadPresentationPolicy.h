#pragma once
extern "C" bool __cdecl RootReloadRoll(const PoseMatrix* reference,const PoseMatrix* current,PoseMatrix* desired){
 if(!reference||!current||!desired||!PoseRigid(*reference)||!PoseRigid(*current)||!PoseRigid(*desired))return false;
 PoseQuat delta=PoseFromMatrix(PoseMul(PoseInv(*reference),*current));
 float norm=PoseSqrt(delta.z*delta.z+delta.w*delta.w);if(!(norm>.00001f))return true;
 PoseQuat twist={0,0,delta.z/norm,delta.w/norm};if(twist.w<0){twist.z=-twist.z;twist.w=-twist.w;}
 float angle=2*PoseAcos(twist.w),fraction=(float)RuntimeConfig.adsReloadRollPercent*.01f;
 float rollCap=(float)RuntimeConfig.adsReloadRollCapMilliDegrees*.00001745329252f;
 if(angle>.00001f&&angle*fraction>rollCap)fraction=rollCap/angle;
 PoseQuat neutral={0,0,0,1};*desired=PoseMul(*desired,PoseFromQuat(PoseSlerp(neutral,twist,fraction)));
 return PoseRigid(*desired);
}
static bool RootReloadDesired(const PoseMatrix& reference,const PoseMatrix& current,PoseMatrix& desired){
 PoseQuat qr=PoseFromMatrix(reference),qc=PoseFromMatrix(current);float dot=qr.x*qc.x+qr.y*qc.y+qr.z*qc.z+qr.w*qc.w;if(dot<0)dot=-dot;
 float angle=2*PoseAcos(dot),f=.08f;if(angle>.00001f&&f*angle>.0042878f)f=.0042878f/angle;
 desired=PoseFromQuat(PoseSlerp(qr,qc,f));if(!RootReloadRoll(&reference,&current,&desired))return false;
 desired.a[12]=reference.a[12]+.5527125f*((float)RuntimeConfig.adsReloadPlanePercent*.01f)*PoseClamp((current.a[12]-reference.a[12])*.1f,.004f);
 desired.a[13]=reference.a[13]+.5527125f*((float)RuntimeConfig.adsReloadPlanePercent*.01f)*PoseClamp((current.a[13]-reference.a[13])*.1f,.003f);
 desired.a[14]=reference.a[14]+.85f*((float)RuntimeConfig.adsReloadDepthPercent*.01f)*PoseClamp((current.a[14]-reference.a[14])*.35f,.015f);
 return PoseRigid(desired);
}
static PoseMatrix SideReloadReferenceMap(const PoseMatrix& desired,const PoseMatrix& hip,const PoseMatrix& side){return PoseMul(PoseMul(desired,PoseInv(hip)),side);}
