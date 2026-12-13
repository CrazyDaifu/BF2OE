#pragma once
#include "UniversalRigidPose.h"

// SOURCE research kernel. Input velocities are explicit caller facts, never
// estimates made from two different action generations. No engine calls,
// clocks, admission, writer ownership, clipping, or animation playback here.
namespace FinitePose {
struct Vec3 { float x,y,z; };
enum VelocityKnown { LinearKnown=1, SpatialAngularKnown=2,
                     RequiredVelocity=LinearKnown|SpatialAngularKnown };
struct Motion {
 PoseMatrix pose;
 Vec3 linear;         // metres/second in this relative-pose coordinate chart
 Vec3 spatialAngular;// radians/second; qdot = 0.5 * omega_quat * q
 u32 velocityKnown;
};
struct State {
 Vec3 position0,positionRate0,rotation0,rotationRate0;
 float durationSeconds;
 u32 valid,active;
};
static Vec3 Add(Vec3 a,Vec3 b){Vec3 r={a.x+b.x,a.y+b.y,a.z+b.z};return r;}
static Vec3 Sub(Vec3 a,Vec3 b){Vec3 r={a.x-b.x,a.y-b.y,a.z-b.z};return r;}
static Vec3 Scale(Vec3 a,float s){Vec3 r={a.x*s,a.y*s,a.z*s};return r;}
static float Dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static Vec3 Cross(Vec3 a,Vec3 b){Vec3 r={a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};return r;}
static bool Finite(float f){union Bits{float f;u32 u;}b;b.f=f;return (b.u&0x7f800000u)!=0x7f800000u;}
static bool Finite(Vec3 v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
static bool Zero(Vec3 v){return v.x==0&&v.y==0&&v.z==0;}
static float Cos(float x){float r;__asm {
 fld x
 fcos
 fstp r
 }return r;}
static float Atan2(float y,float x){float r;__asm {
 fld y
 fld x
 fpatan
 fstp r
 }return r;}

// Standard Hamilton product. For the included row-vector matrices:
// Matrix(Mul(a,b)) == Matrix(b) * Matrix(a), NOT Matrix(a) * Matrix(b).
static PoseQuat Mul(PoseQuat a,PoseQuat b){
 PoseQuat r={a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
             a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
             a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
             a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};return r;
}
static PoseQuat Inverse(PoseQuat q){PoseQuat r={-q.x,-q.y,-q.z,q.w};return r;}
static bool Unit(PoseQuat q){
 if(!Finite(q.x)||!Finite(q.y)||!Finite(q.z)||!Finite(q.w))return false;
 float squared=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
 return squared>=.9999f&&squared<=1.0001f;
}
static Vec3 Rotate(PoseQuat q,Vec3 v){
 Vec3 a={q.x,q.y,q.z};
 return Add(v,Add(Scale(Cross(a,v),2*q.w),Scale(Cross(a,Cross(a,v)),2)));
}
// Full-angle SO(3) exponential, not a half-angle quaternion logarithm chart.
static bool ExpSO3(Vec3 rotation,PoseQuat& q){
 if(!Finite(rotation))return false;
 float squared=Dot(rotation,rotation);if(!Finite(squared))return false;
 float scale,w;
 if(squared<.0001f){
  scale=.5f-squared/48+squared*squared/3840;
  w=1-squared/8+squared*squared/384;
 }else{
  float theta=PoseSqrt(squared);scale=PoseSin(theta*.5f)/theta;w=Cos(theta*.5f);
 }
 PoseQuat result={rotation.x*scale,rotation.y*scale,rotation.z*scale,w};
 if(!Unit(result))return false;q=PoseUnit(result);return true;
}
static bool LogSO3(PoseQuat q,Vec3& rotation){
 if(!Unit(q))return false;
 if(q.w<0){q.x=-q.x;q.y=-q.y;q.z=-q.z;q.w=-q.w;}
 // Deliberately exclude the ambiguous pi seam (within 2e-6 radians), rather
 // than choosing an arbitrary 180-degree axis for a new transition.
 if(q.w<=.000001f)return false;
 Vec3 v={q.x,q.y,q.z};float squared=Dot(v,v);
 if(squared==0){Vec3 zero={0,0,0};rotation=zero;return true;}
 float length=PoseSqrt(squared),scale;
 if(squared<.00000001f)scale=2+ squared/3+3*squared*squared/20;
 else scale=2*Atan2(length,q.w)/length;
 Vec3 result=Scale(v,scale);if(!Finite(result))return false;rotation=result;return true;
}
static Vec3 LeftJacobian(Vec3 r,Vec3 rate){
 float squared=Dot(r,r),a,b;
 if(squared<.01f){
  a=.5f-squared/24+squared*squared/720;
  b=1.0f/6-squared/120+squared*squared/5040;
 }else{
  float theta=PoseSqrt(squared);
  a=(1-Cos(theta))/squared;b=(theta-PoseSin(theta))/(squared*theta);
 }
 return Add(rate,Add(Scale(Cross(r,rate),a),Scale(Cross(r,Cross(r,rate)),b)));
}
static Vec3 LeftJacobianInverse(Vec3 r,Vec3 omega){
 float squared=Dot(r,r),c;
 if(squared<.01f)c=1.0f/12+squared/720+squared*squared/30240;
 else{
  float theta=PoseSqrt(squared),half=theta*.5f;
  c=(1-half*Cos(half)/PoseSin(half))/squared;
 }
 return Add(omega,Add(Scale(Cross(r,omega),-.5f),Scale(Cross(r,Cross(r,omega)),c)));
}
static bool ValidMotion(const Motion& m){
 return (m.velocityKnown&RequiredVelocity)==RequiredVelocity&&
  PoseRigid(m.pose)&&Finite(m.linear)&&Finite(m.spatialAngular);
}
static Vec3 Position(const PoseMatrix& p){Vec3 v={p.a[12],p.a[13],p.a[14]};return v;}
static void Clear(State& s){State empty={0};s=empty;}
static bool Begin(State& s,const Motion& outgoingAtEdge,const Motion& nativeAtEdge,float durationSeconds){
 Clear(s);
 if(!ValidMotion(outgoingAtEdge)||!ValidMotion(nativeAtEdge)||
    !Finite(durationSeconds)||!(durationSeconds>0))return false;
 PoseQuat oldQ=PoseFromMatrix(outgoingAtEdge.pose),nativeQ=PoseFromMatrix(nativeAtEdge.pose);
 PoseQuat delta=PoseUnit(Mul(oldQ,Inverse(nativeQ)));
 State next={0};
 if(!LogSO3(delta,next.rotation0))return false;
 next.position0=Sub(Position(outgoingAtEdge.pose),Position(nativeAtEdge.pose));
 next.positionRate0=Sub(outgoingAtEdge.linear,nativeAtEdge.linear);
 next.rotationRate0=LeftJacobianInverse(next.rotation0,
  Sub(outgoingAtEdge.spatialAngular,Rotate(delta,nativeAtEdge.spatialAngular)));
 if(!Finite(next.position0)||!Finite(next.positionRate0)||!Finite(next.rotationRate0))return false;
 next.durationSeconds=durationSeconds;next.valid=1;
 next.active=!(Zero(next.position0)&&Zero(next.positionRate0)&&Zero(next.rotation0)&&Zero(next.rotationRate0));
 s=next;return true;
}
static void Quintic(Vec3 value0,Vec3 rate0,float duration,float u,Vec3& value,Vec3& rate){
 // Factored basis avoids subtracting nearly equal large terms near u=1.
 float tail=1-u,tail2=tail*tail,tail3=tail2*tail,u2=u*u;
 float a=tail3*(1+3*u+6*u2),b=u*tail3*(1+3*u);
 float da=-30*u2*tail2,db=tail2*(1+2*u-15*u2);
 value=Add(Scale(value0,a),Scale(rate0,duration*b));
 rate=Add(Scale(value0,da/duration),Scale(rate0,db));
}
// Absolute-time, pure evaluation. Native pose keeps running unchanged. Caller
// must supply nativeNow's velocity in the same chart at this exact time.
static bool Evaluate(const State& s,const Motion& nativeNow,float elapsedSeconds,Motion& shown){
 if(!s.valid||!Finite(s.durationSeconds)||!(s.durationSeconds>0)||
    !Finite(elapsedSeconds)||elapsedSeconds<0||!ValidMotion(nativeNow))return false;
 if(!s.active||elapsedSeconds>=s.durationSeconds){shown=nativeNow;return true;}
 Vec3 position,positionRate,rotation,rotationRate;
 float u=elapsedSeconds/s.durationSeconds;
 Quintic(s.position0,s.positionRate0,s.durationSeconds,u,position,positionRate);
 Quintic(s.rotation0,s.rotationRate0,s.durationSeconds,u,rotation,rotationRate);
 if(!Finite(position)||!Finite(positionRate)||!Finite(rotation)||!Finite(rotationRate))return false;
 PoseQuat delta;if(!ExpSO3(rotation,delta))return false;
 Motion out={0};out.pose=PoseFromQuat(PoseUnit(Mul(delta,PoseFromMatrix(nativeNow.pose))));
 Vec3 p=Add(Position(nativeNow.pose),position);
 out.pose.a[12]=p.x;out.pose.a[13]=p.y;out.pose.a[14]=p.z;
 out.linear=Add(nativeNow.linear,positionRate);
 out.spatialAngular=Add(LeftJacobian(rotation,rotationRate),Rotate(delta,nativeNow.spatialAngular));
 out.velocityKnown=RequiredVelocity;
 if(!ValidMotion(out))return false;shown=out;return true;
}
}
