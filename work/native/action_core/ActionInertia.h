#pragma once
#include "FinitePoseResidual.h"

// Display-only handoff. Secants of committed local samples are estimates,
// never exact engine velocities or proof of a rendered frame.
namespace ActionInertia {
using namespace FinitePose;
// The quintic velocity basis peaks below .2. Reserve half of the
// remaining headroom, limiting overshoot to .03 of a full reversal.
static float coastMs(float from,float rate,float duration){
 if(!rate||!(from>=0&&from<=1&&duration>0))return 0;
 const float speed=rate<0?-rate:rate,room=rate<0?from:1-from;
 const float limit=room<.06f?room*2.5f:.15f;
 const float span=duration<160?duration*.5f:80.f;
 return span*speed>limit?limit/speed:span;
}
struct Phase {
 float rate,span;
 void reverse(float from,float velocity,float ms){
  rate=velocity;span=coastMs(from,velocity,ms);
 }
 float sample(float from,float end,float elapsed,float ms,float& velocity)const{
  if(elapsed>=ms){velocity=0;return end;}
  const float u=elapsed/ms;
  velocity=(end-from)*6*u*(1-u)/ms;
  float result=from+(end-from)*(u*u*(3-2*u));
  if(elapsed<span){
   Vec3 pos,vel;
   Quintic({0,0,0},{rate,0,0},span,elapsed/span,pos,vel);
   result+=pos.x;velocity+=vel.x;
  }
  return result<0?0:result>1?1:result;
 }
};
static float ease(float t){
 if(t<=0)return 0;
 if(t>=1)return 1;
 const float u=t>.5f?1.f-t:t;
 const float low=u*u*u*(10.f+u*(6.f*u-15.f));
 return t>.5f?1.f-low:low;
}
static bool bridge(const PoseMatrix& from,const PoseMatrix& to,float phase,PoseMatrix& out){
 if(!(phase>=0&&phase<=1)||!PoseRigid(from)||!PoseRigid(to))return false;
 if(phase==0){out=from;return true;}
 if(phase==1){out=to;return true;}
 const float f=ease(phase);
 PoseMatrix p=PoseFromQuat(PoseSlerp(PoseFromMatrix(from),PoseFromMatrix(to),f));
 for(u32 j=12;j<15;j++)p.a[j]=from.a[j]+(to.a[j]-from.a[j])*f;
 if(!PoseRigid(p))return false;
 out=p;return true;
}
static Vec3 bounded(Vec3 rate,float duration,float limit){
 const float travel=Dot(rate,rate)*duration*duration;
 return travel>limit*limit?Scale(rate,limit/PoseSqrt(travel)):rate;
}
// Transfer the outgoing velocity only. The caller already owns the pose
// blend, so applying a second position fade would delay the native action.
struct Tangent {
 Vec3 linear,angular;
 float span,lead;
 void capture(const PoseMatrix& previous,const PoseMatrix& shown,u32 interval,float windowMs,float leadMs=-1.f){
  span=lead=0;
  if(leadMs>80.f)return;
  if(interval<2||interval>80||!(windowMs>0)||!PoseRigid(previous)||!PoseRigid(shown))return;
  const Vec3 dp=Sub(Position(shown),Position(previous));
  Vec3 dr;
  if(!LogSO3(PoseUnit(Mul(PoseFromMatrix(shown),Inverse(PoseFromMatrix(previous)))),dr))return;
  const float p=Dot(dp,dp),a=Dot(dr,dr);
  // Suppress quantization noise and discontinuities. At maximum gain the
  // velocity basis contributes at most 4 mm and 0.4 degrees.
  if((p<1.e-10f&&a<1.e-8f)||p>.0025f||a>.04f)return;
  // With a timestamped outgoing endpoint the velocity starts there,
  // not one display tick later. Never extend the action clock.
  const float maximum=leadMs>=0?180.f:80.f;
  span=windowMs<maximum?windowMs:maximum;
  if(leadMs>0)lead=leadMs;
  linear=bounded(Scale(dp,1.f/interval),span,.020f);
  angular=bounded(Scale(dr,1.f/interval),span,.035f);
 }
 bool offset(PoseMatrix& pose,float age)const{
  if(!(span>0))return false;
  age+=lead;
  if(!(age>0&&age<span))return false;
  Vec3 pos,rot,unused;
  Quintic({0,0,0},linear,span,age/span,pos,unused);
  Quintic({0,0,0},angular,span,age/span,rot,unused);
  PoseQuat q;
  if(!ExpSO3(rot,q))return false;
  PoseMatrix result=PoseFromQuat(PoseUnit(Mul(q,PoseFromMatrix(pose))));
  result.a[12]=pose.a[12]+pos.x;result.a[13]=pose.a[13]+pos.y;result.a[14]=pose.a[14]+pos.z;
  if(!PoseRigid(result))return false;
  pose=result;return true;
 }
};
}
