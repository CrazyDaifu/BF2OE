#pragma once
namespace GestureTrajectory {
struct Carry {
 PoseMatrix rotation;
 float shift[3],interval;
};
struct History {
 Carry recent[2];
};
struct Path {
 Carry carry;
 PoseQuat direction,upperDirection,joints[6];
 bool bound,exiting,guideShoulder;
 float liftGain;
};
static PoseMatrix shoulderAt(const PoseMatrix* p){return PoseMul(p[1],p[0]);}
static PoseMatrix wrist(const PoseMatrix* p){
 PoseMatrix m=p[0];
 for(u32 i=1;i<6;i++)m=PoseMul(p[i],m);
 return m;
}
static float length(const float* a){
 return PoseSqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);
}
static void capture(Carry& c,const PoseMatrix& prev,const PoseMatrix& last,u32 dt){
 c.interval=0;
 if(!dt||dt>80)return;
 for(u32 i=0;i<3;i++)c.shift[i]=last.a[12+i]-prev.a[12+i];
 c.rotation=PoseMul(PoseInv(prev),last);
 if(length(c.shift)>.18f||!PoseRigid(c.rotation))return;
 c.interval=(float)dt;
}
static float dot(PoseQuat a,PoseQuat b){return a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;}
static PoseQuat flip(PoseQuat q){return {-q.x,-q.y,-q.z,-q.w};}
// Keep the signs of the short local joint arcs when composing the
// forearm chain. A shorter palm arc can otherwise force a full sleeve twist.
static PoseQuat compose(PoseQuat a,PoseQuat b){
 return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
         a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
         a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
         a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
static float chainDot(const PoseMatrix* raw,const PoseMatrix* sample){
 PoseQuat a={0,0,0,1},b=a;
 for(u32 i=0;i<6;i++){
  PoseQuat x=PoseFromMatrix(raw[i]),y=PoseFromMatrix(sample[i]);
  a=compose(a,x);b=compose(b,dot(x,y)<0?flip(y):y);
 }
 return dot(a,b);
}
static PoseQuat direction(Path& path,const PoseMatrix& a,const PoseMatrix& b,bool exiting,
                          const PoseMatrix* raw,const PoseMatrix* sample){
 PoseQuat q=PoseFromMatrix(PoseMul(PoseInv(a),b));
 // Latch the hemisphere through the edge. A moving grip may straddle 180 degrees.
 if(!path.bound||path.exiting!=exiting){
  path.bound=true;path.exiting=exiting;
  // Reject an extreme route on admission only. Re-selecting in mid-air
  // would flip the arm when a moving grip crosses the cutoff.
  if((q.w<0)!=(chainDot(raw,sample)<0))q=flip(q);
  // An extreme local route and the short palm arc wind in opposite
  // directions. Mixing them would switch hemispheres half way through.
  path.guideShoulder=q.w<-.65f;
  if(path.guideShoulder)q=flip(q);
  // A grip with the elbow behind the shoulder also needs the upper
  // arm solved in camera space to avoid an antiparallel elbow aim.
  const PoseMatrix shoulder=shoulderAt(raw);
  if(PoseMul(raw[2],shoulder).a[14]<shoulder.a[14]-.035f)path.guideShoulder=true;
  if(path.guideShoulder){
   path.upperDirection=PoseFromMatrix(PoseMul(PoseInv(shoulder),shoulderAt(sample)));
   if(path.upperDirection.w<0)path.upperDirection=flip(path.upperDirection);
  }
 }else if(dot(path.direction,q)<0)q=flip(q);
 path.direction=q;
 return q;
}
static PoseMatrix fraction(PoseQuat q,float amount){
 float sine=PoseSqrt(q.x*q.x+q.y*q.y+q.z*q.z);
 if(sine<.0001f)return PoseIdentity();
 float angle=PoseAcos(q.w)*amount,scale=PoseSin(angle)/sine;
 return PoseFromQuat(PoseUnit({q.x*scale,q.y*scale,q.z*scale,PoseSin(1.570796327f-angle)}));
}
// Estimate tangents over at most three presentation intervals. Compare
// translation and rotation independently so a turn does not erase motion.
static void record(History& history,Carry& velocity,const PoseMatrix& prev,const PoseMatrix& last,u32 dt){
 Carry current={};
 capture(current,prev,last,dt);
 velocity=current;
 if(!current.interval){
  history.recent[0].interval=history.recent[1].interval=0;
  return;
 }
 PoseQuat q=PoseFromMatrix(current.rotation);
 if(q.w<0)q=flip(q);
 float linear=1,age=current.interval;
 bool angular=false;
 PoseQuat rotation=q;
 for(int i=0;i<2;i++){
  const Carry& older=history.recent[i];
  if(!older.interval||age+older.interval>70.f)break;
  float weight=(i?.20f:.48f)*(1.f-age/70.f);
  float scale=current.interval/older.interval;
  if(scale<.25f||scale>4.f)break;
  float alignment=0;
  for(int j=0;j<3;j++)alignment+=current.shift[j]*older.shift[j];
  if(alignment>0){
   for(int j=0;j<3;j++)velocity.shift[j]+=weight*scale*older.shift[j];
   linear+=weight;
  }
  PoseQuat other=PoseFromMatrix(older.rotation);
  if(other.w<0)other=flip(other);
  if(q.x*other.x+q.y*other.y+q.z*other.z>0){
   PoseQuat step=PoseFromMatrix(fraction(other,scale));
   rotation.x+=weight*step.x;rotation.y+=weight*step.y;rotation.z+=weight*step.z;
   rotation.w+=weight*step.w;angular=true;
  }
  age+=older.interval;
 }
 for(float& v:velocity.shift)v/=linear;
 if(angular)velocity.rotation=PoseFromQuat(PoseUnit(rotation));
 history.recent[1]=history.recent[0];history.recent[0]=current;
}
static float settle(float t){
 // Broad crest: even a 30 Hz presentation has time to show the recoil.
 if(t<=.70f||t>=1)return 0;
 return GestureEase((t-.70f)/.17f)*(1-GestureEase((t-.87f)/.13f));
}
static void applyCarry(const Carry& c,PoseMatrix& hand,float t,float duration,float remaining=3.14159f){
 if(!(c.interval>0&&t>0&&t<1))return;
 // A decaying tangent preserves incoming linear and angular velocity at
 // the join, but cannot drag a reversing hand through the whole next cue.
 float rest=1-t;
 float gain=t*duration/c.interval*rest*rest*rest*(1+1.6f*t);
 float dist=length(c.shift);
 float scale=dist>.00001f?PoseClamp(gain*dist,.055f)/dist:0;
 PoseQuat q=PoseFromMatrix(c.rotation);if(q.w<0)q=flip(q);
 float angle=2*PoseAcos(q.w);
 PoseMatrix result=hand;
 // Near a half-turn there is little room to brake and turn back.
 // Reserve the angular distance for the new gesture, not the old spin.
 float limit=GestureLimit(.25f*remaining,0,.30f);
 if(angle>.0001f&&limit>.0001f)result=PoseMul(hand,fraction(q,PoseClamp(gain*angle,limit)/angle));
 for(u32 i=0;i<3;i++)result.a[12+i]=hand.a[12+i]+c.shift[i]*scale;
 hand=result;
}
// Distance from the supported hold, independent of the edge direction.
// Parked hands (grenades, knives) have no handguard to release.
static float support(const PoseMatrix& grip){
 return GestureLimit((grip.a[12]+.08f)/.075f,0,1)*GestureLimit((grip.a[13]+.36f)/.10f,0,1);
}
static PoseMatrix finger(const PoseMatrix& raw,const PoseMatrix& sample,GestureEdge edge,u32 bone,float contact){
 PoseMatrix initial=GestureJointBlend(raw,sample,edge,bone);
 if(contact<=0||bone<6||bone>=26||(bone-6)%4==3)return initial;
 float t=edge.exiting?1-edge.phase:edge.phase;
 if(t<=0||t>=.76f)return initial;
 // Open reference from the project's followme1 frame 30. Only the
 // rotations are used; keep the native segment lengths and end markers.
 static const PoseQuat open[15]={
  {0.0502331f,0.9688034f,-0.0617996f,-0.2346857f},
  {0.0002136f,0.1424920f,-0.1177718f,0.9827644f},
  {-0.2341399f,-0.6822469f,-0.0399491f,0.6914635f},
  {-0.0524621f,-0.7823843f,0.1210077f,0.6086704f},
  {-0.0065615f,0.1259199f,-0.0162054f,0.9918863f},
  {-0.0031129f,-0.1038864f,-0.0081486f,0.9945509f},
  {-0.0318008f,-0.6052217f,0.1481696f,0.7814993f},
  {0.0006409f,-0.0021973f,-0.0174565f,0.9998450f},
  {-0.0015869f,-0.2145724f,-0.0085756f,0.9766691f},
  {-0.0498672f,-0.6997271f,0.1567733f,0.6952103f},
  {-0.0029908f,0.0670801f,-0.0172125f,0.9975946f},
  {-0.0009155f,0.0000000f,-0.0086672f,0.9999620f},
  {-0.0334175f,-0.5138051f,0.1737403f,0.8394652f},
  {0.0015259f,-0.1971190f,-0.0174261f,0.9802235f},
  {-0.0001221f,0.0973543f,-0.0087283f,0.9952115f}
 };
 u32 digit=(bone-6)/4,joint=(bone-6)%4;
 float u=GestureLimit(t/(.30f+.006f*digit+.009f*joint),0,1);
 float release=u*u*(3-2*u);
 float relax=1-GestureEase((t-.22f)/.54f);
 float amount=contact*release*relax*(digit?.53f:.32f);
 PoseMatrix result=PoseFromQuat(PoseSlerp(PoseFromMatrix(initial),open[digit*3+joint],amount));
 for(u32 i=12;i<15;i++)result.a[i]=initial.a[i];
 return result;
}
// The shortest correction changes sign at 180 degrees. Fade its magnitude
// to zero there so consecutive frames stay on the articulated reference.
static PoseMatrix guideRotation(const PoseMatrix& reference,const PoseMatrix& goal,float weight){
 PoseQuat a=PoseFromMatrix(reference),b=PoseFromMatrix(goal);
 float d=dot(a,b);
 float trust=GestureEase(GestureLimit(d*d/.64f,0,1));
 PoseMatrix result=PoseFromQuat(PoseSlerp(a,b,weight*trust));
 for(u32 i=12;i<15;i++)result.a[i]=reference.a[i];
 return result;
}
// A folded grip can bring the requested elbow almost onto the shoulder.
// The aim direction is then ill-conditioned. Keep the articulated shoulder
// as the reference rather than turning the entire arm through a half turn.
static float steerShoulder(PoseMatrix& shoulder,const PoseMatrix& joint,const PoseMatrix& lower){
 auto a=ArmRetarget::between(shoulder,joint),b=ArmRetarget::between(shoulder,lower);
 float radius=PoseSqrt(b.x*b.x+b.y*b.y+b.z*b.z);
 float span=PoseSqrt(a.x*a.x+a.y*a.y+a.z*a.z);
 if(!(radius>.001f&&span>.001f))return 0;
 float cosine=(a.x*b.x+a.y*b.y+a.z*b.z)/(radius*span);
 float gain=GestureEase(GestureLimit(radius/(.75f*span),0,1))*
            GestureEase(GestureLimit((1+cosine)/.55f,0,1));
 PoseMatrix aimed=shoulder;
 if(!ArmRetarget::turn(aimed,a,b))return 0;
 shoulder=gain>=1?aimed:RootArmInterpolate(shoulder,aimed,gain);
 return gain;
}
// A moving grip can cross the half-turn on an individual joint even
// when the palm route is stable. Keep raw -> sample signs for this edge.
static PoseMatrix jointPose(const PoseMatrix& raw,const PoseMatrix& sample,PoseQuat delta,float weight){
 PoseMatrix pose=PoseMul(raw,fraction(delta,weight));
 for(int i=12;i<15;i++)pose.a[i]=raw.a[i]+weight*(sample.a[i]-raw.a[i]);
 return pose;
}
// Work in camera coordinates. Drive the palm as a single frame instead
// of accumulating several locally short rotations into a long flip.
static bool solve(Path& path,PoseMatrix* out,const PoseMatrix* raw,const PoseMatrix* sample,
                  GestureEdge edge,float duration,bool bridge){
 const PoseMatrix start=wrist(edge.exiting?sample:raw),end=wrist(edge.exiting?raw:sample);
 if(!PoseRigid(start)||!PoseRigid(end))return false;
 const bool firstFrame=!path.bound||path.exiting!=edge.exiting;
 PoseQuat q=direction(path,start,end,edge.exiting,raw,sample);
 float angle=2*PoseAcos(q.w),delta[3];
 for(u32 i=0;i<3;i++)delta[i]=end.a[12+i]-start.a[12+i];
 float distance=length(delta);
 float reach=GestureLimit(distance/.28f,0,1),turn=GestureLimit(angle/2.8f,0,1);
 edge.travel=reach>turn?reach:turn;
 float t=edge.phase,brake=0;
 // On a live hand-off let the incoming tangent dominate the first
 // samples. Recover the time inside this edge, not in the next body.
 if(bridge&&path.carry.interval>0){
  float moving=GestureLimit(length(path.carry.shift)*duration/(.025f*path.carry.interval),0,1);
  float alignment=0;
  for(int i=0;i<3;i++)alignment+=delta[i]*path.carry.shift[i];
  float denom=distance*length(path.carry.shift);
  if(denom>.00001f)brake=moving*GestureLimit(-alignment/denom,0,1);
  float rest=1-t;
  edge.phase-=.93f*moving*t*rest*rest*rest;
 }
 for(u32 i=0;i<6;i++){
  PoseQuat step=PoseFromMatrix(PoseMul(PoseInv(raw[i]),sample[i]));
  if(firstFrame?step.w<0:dot(path.joints[i],step)<0)step=flip(step);
  path.joints[i]=step;
  float weight=GestureJointWeight(edge,i,GestureLimit(1-step.w*step.w,0,1));
  out[i]=weight<=0?raw[i]:weight>=1?sample[i]:jointPose(raw[i],sample[i],step,weight);
 }
 if(edge.phase<=0||edge.phase>=1)return true;
 if(path.guideShoulder){
  const PoseMatrix base=shoulderAt(raw);
  PoseQuat deltaUpper=PoseFromMatrix(PoseMul(PoseInv(base),shoulderAt(sample)));
  if(dot(path.upperDirection,deltaUpper)<0)deltaUpper=flip(deltaUpper);
  path.upperDirection=deltaUpper;
  PoseMatrix upper=PoseMul(base,fraction(deltaUpper,GestureJointWeight(edge,1,turn)));
  PoseMatrix local=PoseMul(upper,PoseInv(out[0]));
  for(u32 i=12;i<15;i++)local.a[i]=out[1].a[i];
  out[1]=local;
 }
 // Deeply folded support hands (e.g. a parked grenade hand) unwind
 // before becoming visible and close only near the end of the return.
 if(!bridge){
  float folded=GestureLimit((.64f-raw[5].a[5])*1.1f,0,1);
  float gripPhase=edge.exiting?1-edge.phase:edge.phase;
  float early=gripPhase+.50f*folded*gripPhase*(1-gripPhase);
  if(folded>0){
   GestureEdge release={early,false,edge.travel};
   out[5]=jointPose(raw[5],sample[5],path.joints[5],GestureProgress(release,.06f*folded));
  }
 }
 // Finish the turn just before contact. A bounded pulse then settles
 // the wrist while the arm is still travelling. Keep translations inside
 // the grip, and reduce the pulse near half-turns and very short edges.
 float pulse=settle(t)*GestureLimit(duration/130.f,0,1);
 GestureEdge finish=edge;
 finish.phase=GestureLimit(edge.phase/(edge.exiting?.90f:.875f),0,1);
 float spin=GestureProgress(finish,-.09f*(1-.6f*turn));
 float extra=GestureLimit(angle*.09f,0,.035f)*GestureLimit((3.14159f-angle)/.18f,0,1)*pulse;
 PoseMatrix hand=PoseMul(start,fraction(q,spin+(angle>.001f?extra/angle:0)));
 float flex=2*PoseAcos(path.joints[5].w);
 if(flex>.001f){
  GestureEdge wristPhase=edge;
  wristPhase.phase=GestureLimit(edge.phase/(edge.exiting?.73f:.70f),0,1);
  float local=GestureProgress(wristPhase,-.11f)+GestureLimit(.035f/flex,0,.18f)*pulse;
  PoseMatrix settled=jointPose(raw[5],sample[5],path.joints[5],edge.exiting?1-local:local);
  for(u32 i=12;i<15;i++)settled.a[i]=out[5].a[i];
  if(!bridge&&raw[5].a[5]<.64f){
   float folded=GestureLimit((.64f-raw[5].a[5])*1.1f,0,1);
   settled=RootArmInterpolate(settled,out[5],folded);
  }
  out[5]=settled;
 }
 // Use the articulated arm as a guide, stronger for transitions
 // from the support grip where a rigid palm target over-drives the elbow.
 PoseMatrix natural=wrist(out);
 float guide=bridge?.16f+.20f*brake:.66f;
 hand=guideRotation(natural,hand,1-guide);
 // Ease the second sixth of the reach into its middle. Keep the
 // wrist turn, finger release, recoil and hand-off on the original clock.
 GestureEdge reachEdge=edge;
 if(!bridge&&!edge.exiting){
  float r=1-t;
  reachEdge.phase+=path.liftGain*t*r*r*r*(.50f-2.65f*t);
 }
 float travel=GestureProgress(reachEdge,0);
 for(u32 i=0;i<3;i++)hand.a[12+i]=start.a[12+i]+travel*delta[i];
 // Clear the support grip before lifting. On return approach from the left.
 const PoseMatrix& grip=edge.exiting?end:start;
 float low=bridge?0:GestureLimit((-.265f-grip.a[13])/.105f,0,1);
 float folded=low*GestureLimit((.28f-grip.a[14])/.15f,0,1);
 float closeGrip=bridge?0:GestureLimit((.47f-grip.a[14])/.075f,0,1)*GestureLimit((grip.a[12]+.02f)/.05f,0,1);
 float bell=reachEdge.phase*(1-reachEdge.phase);
 float bow=16*bell*bell*reach;
 hand.a[12]-=(bridge?.014f:.039f+.033f*closeGrip+.105f*low+.097f*(low-folded))*bow;
 // Parked hands leave the lower edge on the left. Clear a low-mounted
 // launcher sight laterally before lifting past it.
 hand.a[13]-=.04f*(low-folded)*bow;
 hand.a[13]+=(edge.exiting?.013f:.019f)*bow;
 if(!bridge){
  float away=edge.exiting?1-t:reachEdge.phase;
  float u=GestureLimit(away/.40f,0,1);
  float clear=support(grip)*u*u*(3-2*u)*(1-GestureEase((away-.31f)/.45f));
  // A deep, low support grip needs to pass left of the ammunition box.
  float box=GestureLimit((grip.a[14]-.505f)/.045f,0,1)*GestureLimit((-grip.a[13]-.175f)/.045f,0,1);
  float pistol=GestureLimit((.38f-grip.a[14])/.065f,0,1);
  hand.a[13]-=(.051f-.026f*box-.023f*pistol)*clear;
  hand.a[12]-=(.017f+.048f*box-.012f*pistol)*clear;
 }
 if(bridge){
  // A reversal draws the hand in slightly instead of changing direction
  // on the straight line between the two end poses.
  hand.a[14]-=.018f*brake*bow;
  hand.a[13]-=.012f*brake*bow;
  applyCarry(path.carry,hand,t,duration,3.14159265f-angle);
 }
 // Preserve local wrist flex and twist. Resolve the parent forearm in
 // world space, then steer the upper arm to the required elbow.
 PoseMatrix shoulder=PoseMul(out[1],out[0]);
 const PoseMatrix startS=shoulderAt(edge.exiting?sample:raw),endS=shoulderAt(edge.exiting?raw:sample);
 for(u32 i=12;i<15;i++){
  float centre=startS.a[i]+travel*(endS.a[i]-startS.a[i]);
  out[0].a[i]+=centre-shoulder.a[i];shoulder.a[i]=centre;
 }
 PoseMatrix elbow=PoseMul(out[2],shoulder);
 PoseMatrix lower=PoseMul(PoseInv(PoseMul(out[5],out[4])),hand);
 PoseMatrix joint=PoseMul(out[3],elbow);
 float steer=steerShoulder(shoulder,joint,lower);
 PoseMatrix upper=PoseMul(shoulder,PoseInv(out[0]));
 for(u32 i=12;i<15;i++)upper.a[i]=out[1].a[i];
 out[1]=upper;
 elbow=PoseMul(out[2],PoseMul(out[1],out[0]));
 joint=PoseMul(out[3],elbow);
 // Share the remaining reach discrepancy between shoulder and wrist.
 float diff[3];for(u32 i=0;i<3;i++)diff[i]=lower.a[12+i]-joint.a[12+i];
 float size=length(diff);
 float share=.56f/(1.f+size*3.f);
 if(bridge&&path.carry.interval>0){
  float retain=1-GestureEase(GestureLimit(t*3.f,0,1));
  share+=retain*(1-share);
 }
 for(u32 i=12;i<15;i++)out[0].a[i]+=(lower.a[i]-joint.a[i])*share;
 PoseMatrix local=PoseMul(lower,PoseInv(elbow));
 for(u32 i=12;i<15;i++)local.a[i]=out[3].a[i];
 // Let the sleeve follow the bend of the authored arm. Retain the
 // solved hand position by sharing the residual shift at the collar.
 PoseMatrix guideJoint=out[3];
 out[3]=local;
 if(!bridge){
  PoseMatrix before=wrist(out);
  // Low, deep or tucked grips put the elbow far off the rifle arc.
  // Increase the local guide there; leave ordinary reaches palm-led.
  float dz=grip.a[14]-.49f;
  float tuck=GestureLimit((dz<0?-dz:dz)/.09f,0,1);
  float drop=GestureLimit((-.18f-grip.a[13])/.075f,0,1);
  float weight=.065f+.39f*(drop>tuck?drop:tuck);
  out[3]=guideRotation(guideJoint,local,(1-weight)*steer);
  PoseMatrix after=wrist(out);
  for(int i=12;i<15;i++)out[0].a[i]+=.72f*(before.a[i]-after.a[i]);
 }
 for(u32 i=0;i<6;i++)if(!PoseRigid(out[i]))return false;
 return true;
}
// A 200 ms lift has six visible intervals at 30 Hz. Sample the actual
// arm once at admission. A deep or tucked grip can peak late instead;
// in that case do not move any of its early travel to the second half.
static float liftGain(const PoseMatrix* raw,const PoseMatrix* sample,float duration){
 float contact=support(wrist(raw));
 if(contact<=0)return 0;
 Path probe={};
 PoseMatrix pose[6],previous=PoseIdentity();
 float early=0,later=0;
 for(u32 i=1;i<=5;i++){
  if(!solve(probe,pose,raw,sample,{i/6.f,false,0},duration,false))return 0;
  PoseMatrix current=wrist(pose);
  if(i>1){
   float delta[3];
   for(u32 j=0;j<3;j++)delta[j]=current.a[12+j]-previous.a[12+j];
   float distance=length(delta);
   if(i==2)early=distance;
   else if(distance>later)later=distance;
  }
  previous=current;
 }
 // Leave a margin for gait and for a later peak between samples.
 if(early<=.001f)return 0;
 return contact*GestureLimit((early-1.18f*later)/(.12f*early),0,1);
}
static bool blend(Path& path,PoseMatrix* out,const PoseMatrix* raw,const PoseMatrix* sample,
                  GestureEdge edge,float duration,bool bridge){
 if(!path.bound&&!bridge&&!edge.exiting)path.liftGain=liftGain(raw,sample,duration);
 return solve(path,out,raw,sample,edge,duration,bridge);
}
}
