#pragma once
#include "PoseRotationBridge.h"
#include "ActionInertia.h"
// Display-entrance only. M40's right wrist crosses 180 degrees relative to
// ADS during a legal 600 ms bridge. Independently choosing the shortest arc
// each frame flips branches. Lift that relative quaternion continuously;
// native action samples and the full-weight body are not changed.
struct BoltFallbackLift {PoseQuat previous[69];u8 valid[69];};
static bool BoltFallbackBridge(const PoseMatrix& from,const PoseMatrix& to,float t,u32 bone,BoltFallbackLift& lift,PoseMatrix& out){
 return bone<69&&PoseRotationBridge(from,to,t,lift.previous[bone],lift.valid[bone],out);
}
