#pragma once
#include "DefaultSidePolicy.h"
enum DefaultSideRole {SideBase=1,SideMove=2,SideFire=3,SideShift=4};
struct DefaultSidePair {void *source,*target;u32 role;};
struct DefaultSideGraphRef {void *bundle,*trigger;u32 role;bool poseSelected;};
struct DefaultSideContract {
 void *context,*root,*still,*transition,*idle,*animation,*factory,*hipIdle,*hipAnimation,*hipFire,*adsFire;
 u32 pose,endpointReference,detachedIdle,genericGrip;float duration,exitDuration;float movementVisualScale;DefaultSidePair pairs[32];u32 pairCount;void* nodes[96];u32 nodeCount;
};
