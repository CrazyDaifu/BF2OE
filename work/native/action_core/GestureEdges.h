#pragma once
// Normalized time is chronological on both edges. Alpha still means gesture
// weight, so the return runs from one to zero. No fixed per-frame damping.
struct GestureEdge {
 float phase;
 bool exiting;
 float travel;
};
static GestureEdge GestureEdgeAt(float elapsed,u32 enter,u32 exit){
 if(enter&&elapsed<enter)return {elapsed/enter,false,0};
 if(exit&&elapsed>1000-exit)return {(elapsed-(1000-exit))/exit,true,0};
 return {1.f,false,0};
}
static float GestureProgress(GestureEdge edge,float lead){
 float t=edge.phase;
 if(t<=0||t>=1)return t<=0?0.f:1.f;
 // Longer reaches spend more of the same interval moving. Keep both
 // endpoint velocities zero. Lift promptly, settle more gradually on return.
 float bias=edge.exiting?-.045f:.055f;
 float u=t+(bias+lead)*t*(1-t),v=u*(1-u);
 return u*u*(3-2*u)+(-1.1f+2.65f*edge.travel)*v*v*(1-2*u);
}
static float GestureJointWeight(GestureEdge edge,u32 bone,float turn){
 float lead=bone<2?.06f:bone<4?.01f:bone==4?-.045f:-.11f;
 if(bone>=6){
  u32 digit=(bone-6)/4,joint=(bone-6)%4;
  // Relax the fingers before closing around the original support grip.
  lead=(edge.exiting?.10f:-.12f)-.014f*digit-.022f*joint;
 }
 float progress=GestureProgress(edge,lead*(1.f-.52f*turn));
 return edge.exiting?1-progress:progress;
}
static PoseMatrix GestureJointBlend(const PoseMatrix& from,const PoseMatrix& to,GestureEdge edge,u32 bone){
 if(edge.phase>=1)return edge.exiting?from:to;
 if(edge.phase<=0)return edge.exiting?to:from;
 float trace=0;
 for(u32 r=0;r<3;r++)for(u32 c=0;c<3;c++)trace+=from.a[4*r+c]*to.a[4*r+c];
 float weight=GestureJointWeight(edge,bone,GestureLimit((3.f-trace)*.25f,0,1));
 return RootArmInterpolate(from,to,weight);
}
