#pragma once
#include "ActionInertia.h"

// Camera-relative seam only. Anchor the difference at the edge, not
// the old absolute gun: all subsequent native recoil and travel pass through.
namespace SightInertia {
// A dedicated sight switch normally plays a full-body clip. During reload
// move only the camera-relative aim basis. Reversals start at the last output.
struct Branch {
 PoseMatrix from;
 u32 start,target;
 float duration;
 void begin(const PoseMatrix& aim,u32 stamp,u32 now,u32 branch,float seconds){
  duration=0;
  if(now-stamp>80||!PoseRigid(aim)||!(seconds>0&&seconds<=30))return;
  from=aim;start=now;target=branch;duration=seconds>.3f?300.f:seconds*1000.f;
 }
 void apply(PoseMatrix& aim,u32 now,u32 branch,bool compatible){
  const float age=(float)(now-start);
  if(!(duration>0)||!compatible||branch!=target||age>=duration||
     !ActionInertia::bridge(from,aim,age/duration,aim))duration=0;
 }
};
struct Seam {
 PoseMatrix offset;
 u32 start;
 float duration;
};
static bool begin(Seam& s,const PoseMatrix& from,const PoseMatrix& target,u32 now,float ms){
 if(!(ms>0.f&&ms<=100.f)||!PoseRigid(from)||!PoseRigid(target))return false;
 s.offset=PoseMul(PoseInv(target),from);
 for(u32 i=12;i<15;++i)s.offset.a[i]=from.a[i]-target.a[i];
 if(!PoseRigid(s.offset))return false;
 s.start=now;s.duration=ms;
 return true;
}
// Same weapon, same visible model only. Do not blur a true LOD change
// or turn a skipped observation into a large borrowed pose.
static bool beginReload(Seam& s,const PoseMatrix& from,const PoseMatrix& target,u32 stamp,u32 now){
 s.duration=0;
 const u32 dt=now-stamp;
 if(dt>80)return false;
 float position=0,rotation=0;
 for(u32 i=0;i<3;i++){
  const float p=from.a[12+i]-target.a[12+i];position+=p*p;
  for(u32 j=0;j<3;j++){
   const float r=from.a[i*4+j]-target.a[i*4+j];rotation+=r*r;
  }
 }
 if(position>0.03f*0.03f||rotation>.022f||(position<=1.e-8f&&rotation<=1.e-6f))return false;
 return begin(s,from,target,now-(dt<40?dt:40),80.f);
}
static bool apply(Seam& s,PoseMatrix& target,u32 now){
 const float age=(float)(now-s.start);
 if(!(s.duration>0)||age>=s.duration){s.duration=0;return true;}
 PoseMatrix offset;
 if(!ActionInertia::bridge(s.offset,PoseIdentity(),age/s.duration,offset))return false;
 PoseMatrix shown=PoseMul(target,offset);
 for(u32 i=12;i<15;++i)shown.a[i]=target.a[i]+offset.a[i];
 if(!PoseRigid(shown))return false;
 target=shown;return true;
}
}
