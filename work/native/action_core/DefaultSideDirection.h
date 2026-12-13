#pragma once
// Soft angular cone, not a finite-distance target or a ballistic correction.
// The authored ADS optical axis is +Z in its own camera frame. Correct only
// baseline swing; multiplying the live Root1 by the same rotation retains
// recoil/bob/reload deltas and roll. Camera-relative Root1 XYZ is bit-preserved.
static bool DefaultSideDirectionSwing(const PoseMatrix& line,float lowering,unsigned int limitMilliDegrees,PoseMatrix& swing){
 if(!PoseRigid(line)||!(lowering>=0&&lowering<=1))return false;
 swing=PoseIdentity();if(lowering==0)return true;
 float x=line.a[8],y=line.a[9],z=line.a[10],length=PoseSqrt(x*x+y*y+z*z);
 if(!(length>.99f&&length<1.01f))return false;x/=length;y/=length;z/=length;
 // Authored backwards axes are not a plausible ADS baseline. Fail open,
 // including the undefined antipodal swing, rather than flipping a weapon.
 if(!(z>0))return false;
 unsigned int setting=limitMilliDegrees>=500&&limitMilliDegrees<=15000?limitMilliDegrees:4000;
 float outer=(float)setting*.00001745329252f,inner=outer*.5f;
 float angle=PoseAcos(z);if(angle<=inner)return true;
 float keep=inner+PoseClamp(angle-inner,outer-inner);
 float radial=PoseSqrt(x*x+y*y);if(!(radial>.000001f))return false;
 float weight=lowering*lowering*(3-2*lowering),half=(angle-keep)*weight*.5f;
 float sine=PoseSin(half);PoseQuat q={y/radial*sine,-x/radial*sine,0,PoseSin(1.57079632679f-half)};
 swing=PoseFromQuat(PoseUnit(q));return PoseRigid(swing);
}
static PoseMatrix DefaultSideDirectionApply(const PoseMatrix& relative,const PoseMatrix& swing){
 PoseMatrix out=PoseMul(relative,swing);for(unsigned int i=12;i<15;i++)out.a[i]=relative.a[i];return out;
}
