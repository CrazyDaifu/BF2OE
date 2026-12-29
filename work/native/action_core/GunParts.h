#pragma once
#include "UniversalRigidPose.h"

// Equipment slots are siblings of mesh1. Do all transfers and fades in
// its frame, then attach once to the final displayed gun (row vectors).
namespace GunParts {
using Align=void (*)(void*,void*,void*,u32,PoseMatrix*,u32);
struct Basis {
 PoseMatrix liveInv,restInv,targetInv;
 void bind(const PoseMatrix& live,const PoseMatrix& rest,const PoseMatrix& target){
  liveInv=PoseInv(live);restInv=PoseInv(rest);targetInv=PoseInv(target);
 }
 PoseMatrix local(const PoseMatrix& part)const{return PoseMul(part,liveInv);}
 PoseMatrix transfer(const PoseMatrix& relative,const PoseMatrix& rest,const PoseMatrix& target)const{
  const PoseMatrix from=PoseMul(rest,restInv),to=PoseMul(target,targetInv);
  return PoseMul(PoseMul(relative,PoseInv(from)),to);
 }
};
static PoseMatrix follow(const PoseMatrix& part,const PoseMatrix& source,const PoseMatrix& shown){
 return PoseMul(PoseMul(part,PoseInv(source)),shown);
}
}
