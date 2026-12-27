#pragma once
// Use actual first-person movement, never a free-running synthetic sine.
// The anchor is in camera coordinates. Only the gesture collar receives it.
struct GestureMotion {
 float centre[2],sway[2],clearance;
 u32 stamp;
 bool ready;
};
static GestureMotion gesture_motion;
static float GestureLimit(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}
static float GestureClearance(float x,float gripX,float gripY){
 // Include shoulder launchers with low grips and protruding sights.
 float gun=.095f-x,grip=.130f-gripX,low=-gripY-.34f;
 if(low>gun)gun=low;
 return GestureLimit(gun>grip?gun:grip,0,.055f);
}
static void GestureMotionStep(GestureMotion& m,u32 now,bool walking,float x,float y,float gripX,float gripY){
 u32 dt=now-m.stamp;
 float clearance=GestureClearance(x,gripX,gripY);
 if(!m.ready||dt>160){
  m.ready=true;m.stamp=now;m.centre[0]=x;m.centre[1]=y;
  m.sway[0]=m.sway[1]=0;m.clearance=clearance;
  return;
 }
 if(!dt)return;
 m.stamp=now;
 // Respond faster when space is closing. Limit a single abnormal pose
 // to 0.14 mm/ms. A persistent new grip still moves the baseline.
 float error=clearance-m.clearance;
 float correction=error*dt/((error>0?54.f:180.f)+dt);
 m.clearance+=GestureLimit(correction,-(float)dt*.00014f,dt*.00014f);
 float slow=dt/(145.f+dt),fast=dt/(28.f+dt);
 for(u32 i=0;i<2;i++){
  float delta=(i?y:x)-m.centre[i];
  bool stride=walking&&delta>-.045f&&delta<.045f;
  m.centre[i]+=slow*GestureLimit(delta,-.045f,.045f);
  float target=stride?GestureLimit(delta*(1-slow),-.012f,.012f):0;
  m.sway[i]+=fast*(target-m.sway[i]);
 }
}
static void GestureMotionOffset(u8* pose,const PoseMatrix& compensation,u32 now,float* offset){
 auto& s=gesture_session;
 if(!s.params.fit&&!s.params.follow)return;
 const PoseMatrix toCamera=PoseInv(compensation);
 PoseMatrix gun=PoseMul(field<PoseMatrix>(pose,54*72),toCamera),wrist=toCamera;
 const u32 mask=FirstPersonRig::armMask(s.definition,FirstPersonRig::Right);
 if(!mask||!PoseRigid(gun))return;
 for(u32 i=0;i<6;i++)if(mask&(1u<<i))wrist=PoseMul(field<PoseMatrix>(pose,(28+i)*72),wrist);
 if(!PoseRigid(wrist)||!(gun.a[14]>.02f&&gun.a[14]<1.5f&&gun.a[12]>-.3f&&gun.a[12]<.6f))return;
 GestureMotionStep(gesture_motion,now,s.walking,gun.a[12],gun.a[13],wrist.a[12],wrist.a[13]);
 if(s.params.fit)offset[0]-=gesture_motion.clearance;
 for(u32 i=0;i<2;i++)offset[i]+=gesture_motion.sway[i]*(s.params.follow*.01f);
}
