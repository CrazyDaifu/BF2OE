#pragma once
#include "SightInertia.h"

namespace DefaultSideRootFallback {
// Only camera-relative presentation data. Keep the original motion as the
// residual from the authored source; no world, recoil or raycast writes.
struct Distance {float translationSquared,rotationSquared;};
static Distance Compare(const PoseMatrix& from,const PoseMatrix& to){
 Distance delta={};
 for(u32 axis=0;axis<3;++axis){
  float translation=from.a[12+axis]-to.a[12+axis];
  delta.translationSquared+=translation*translation;
  for(u32 column=0;column<3;++column){
   float rotation=from.a[axis*4+column]-to.a[axis*4+column];
   delta.rotationSquared+=rotation*rotation;
  }
 }
 return delta;
}
static float Score(const Distance& value){
 constexpr float rotationScale=.04f; // Compare rotation at a 0.20 m lever.
 return value.translationSquared+rotationScale*value.rotationSquared;
}
static bool Adapt(const PoseMatrix& actual,const PoseMatrix& hip,const PoseMatrix& main,
                  const PoseMatrix& side,float progress,PoseMatrix& output,bool requireFullMapping=false){
 if(!PoseRigid(actual)||!PoseRigid(hip)||!PoseRigid(main)||!PoseRigid(side)||!(progress>0&&progress<=1))return false;
 // A failed full-bone sample may leave native MAIN, mapped HIP, or a mix
 // of the two. Fit that continuous segment instead of switching anchors on
 // a per-frame nearest-HIP test. Scale rotation as in the residual metric.
 float projection=0,norm=0;
 for(u32 row=0;row<4;++row)for(u32 column=0;column<3;++column){
  u32 i=row*4+column;float scale=row==3?1.0f:.04f;
  float axis=main.a[i]-hip.a[i];
  projection+=scale*axis*(actual.a[i]-hip.a[i]);norm+=scale*axis*axis;
 }
 float part=norm>1.e-8f?projection/norm:0;
 if(part<0)part=0;else if(part>1)part=1;
 PoseMatrix source=RootArmInterpolate(hip,main,part);
 const Distance residual=Compare(actual,source);
 // The inner envelope includes the supported native walking cycles. Fade
 // outside it instead of turning the complete correction on at one limit.
 const float position=1-RootSmooth((residual.translationSquared-.075f*.075f)/(.14f*.14f-.075f*.075f));
 const float rotation=1-RootSmooth((residual.rotationSquared-.10f)/.14f);
 float confidence=position*rotation;
 const float span=Score(Compare(source,side));
 if(span>1.e-8f){
  // If the already displayed pose fits SIDE substantially better, the
  // residual belongs to that pose and must not be transported a second time.
  const Distance toSide=Compare(actual,side);
  const float preference=Score(toSide)-Score(residual);
  if(preference<=-.50f*span&&toSide.translationSquared<.04f*.04f&&toSide.rotationSquared<.039f){
   output=actual;return true;
  }
  confidence*=RootSmooth(1+preference/(.50f*span));
 }
 if(!(confidence>0)||(requireFullMapping&&confidence<1))return false;
 PoseMatrix mapped=PoseMul(PoseMul(actual,PoseInv(source)),side);
 output=RootArmInterpolate(actual,mapped,progress*confidence);
 return PoseRigid(output);
}

enum Path {Native=0,Root=1,Full=2};
struct Continuity {
 PoseMatrix displayed,raw,correction;
 SightInertia::Seam seam;
 u32 at,verifiedAt;float verifiedProgress;
 Path path;bool valid,verified,handoff;
};
// The full pose and Root1-only writer share one camera-space handoff. The
// carry uses the difference of a verified pose, not a frozen visible weapon;
// raw movement/recoil stays live even during a short missed sample.
static bool Continue(Continuity& state,const PoseMatrix& raw,const PoseMatrix& candidate,
                     Path path,u32 now,float progress,PoseMatrix& output,bool alreadyBridged=false){
 constexpr u32 CarryMs=90,HandoffMs=80;
 if(!(progress>0&&progress<=1)||!PoseRigid(raw)||!PoseRigid(candidate))return false;
 if(!state.valid||now-state.at>CarryMs)state={};
 PoseMatrix target=candidate;
 if(path!=Native){
  state.correction=PoseMul(PoseInv(raw),target);state.verifiedAt=now;
  state.verifiedProgress=progress;state.verified=true;
 }else if(state.valid&&state.verified&&now-state.verifiedAt<CarryMs){
  const Distance movement=Compare(raw,state.raw);
  if(movement.translationSquared<.04f*.04f&&movement.rotationSquared<.039f){
   float amount=progress<state.verifiedProgress?progress/state.verifiedProgress:1.0f;
   target=PoseMul(raw,RootArmInterpolate(PoseIdentity(),state.correction,amount));path=state.path;
  }
 }
 if(!state.valid&&path==Native)return false;
 if(alreadyBridged)state.seam.duration=0;
 else if(state.valid&&state.path!=path){
  // A small native motion is independent of the path change. A different
  // source baseline, however, must not be mistaken for that motion.
  const Distance step=Compare(raw,state.raw);
  const PoseMatrix from=step.translationSquared<.04f*.04f&&step.rotationSquared<.039f?
   PoseMul(raw,PoseMul(PoseInv(state.raw),state.displayed)):state.displayed;
  const Distance gap=Compare(from,target);
  state.seam.duration=0;
  if(gap.translationSquared>1.e-8f||gap.rotationSquared>1.e-6f){
   // Count the outgoing frame interval so rapid reversals cannot freeze
   // the handoff. A missing sample never consumes more than half the seam.
   const u32 dt=now-state.at;
   if(!SightInertia::begin(state.seam,from,target,now-(dt>HandoffMs/2?HandoffMs/2:dt),(float)HandoffMs))return false;
  }
 }
 if(state.seam.duration&&!SightInertia::apply(state.seam,target,now))return false;
 state.handoff=state.seam.duration>0;
 if(!PoseRigid(target))return false;
 state.displayed=target;state.raw=raw;state.path=path;state.at=now;state.valid=true;
 output=target;
 return true;
}
}
