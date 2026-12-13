#pragma once
#include <cstdint>

// Optional value-only observations from the same fresh layout traversal. They
// never authorize placement and are populated only for a candidate carrier.
namespace hudtextedge {
enum class Reject : uint32_t {
 None, Topology, SplitCallbackRead, SplitCallback, ShowFade, ShowCapacity,
 ContextRead, ContextEffect, ContextCapacity, PictureAddress, PictureAngleRead,
 PictureAngle, PictureBindingRead, PictureBinding, PictureModeRead, PictureMode,
 PictureCapacity, LeafArea, LeafType, PictureBounds, TextBounds,
 MissingPrerequisite, PictureRecheckRead, PictureRecheckChanged,
 ShowRecheckRead, ShowRecheckChanged, ContextRecheckRead, ContextRecheckChanged, NativeColorCode
};
struct Evidence {
 Reject reason=Reject::None;uint32_t node=0,vptr=0,draw=0;
 uint32_t data0=0,data1=0,data2=0,data3=0;
 float rect[4]{};unsigned pictures=0,texts=0,angleCount=0,showCount=0,contextCount=0;
 bool pictureAnchor=false,overhang=false,weaponGui=false,flow=false,fullCanvas=false;
 float maxOverhang=0;
 void reject(Reject why,uint32_t n=0,uint32_t v=0,uint32_t d=0,
             uint32_t a=0,uint32_t b=0,uint32_t c=0,uint32_t e=0,
             const float* bounds=nullptr)noexcept {
  if(reason!=Reject::None)return;reason=why;node=n;vptr=v;draw=d;
  data0=a;data1=b;data2=c;data3=e;
  if(bounds)for(unsigned i=0;i<4;++i)rect[i]=bounds[i];
 }
};
}
