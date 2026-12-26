#pragma once
#include "SightInertia.h"

static bool BoltAimSampleBone(void* asset,u32 bone,float seconds,PoseMatrix& value){
 if(!asset||!field<u8>(asset,0))return false;
 const float length=field<float>(asset,8),maxFloat=3.402823466e38f;
 const u32 frames=field<unsigned short>(asset,0x3c);
 if(!frames||!(length>0&&length<=maxFloat)||!(seconds>=0&&seconds<=maxFloat))return false;

 const float sample=(seconds>=length?1.0f:seconds/length)*(frames-1);
 const u32 frame=static_cast<u32>(static_cast<int>(sample));
 PoseMatrix current;
 if(!RootReadAssetFrame(asset,bone,frame,&current))return false;
 const float fraction=sample-frame;
 if(fraction>0&&frame+1<frames){
  PoseMatrix next;
  if(!RootReadAssetFrame(asset,bone,frame+1,&next))return false;
  current=RootArmInterpolate(current,next,fraction);
 }
 if(!PoseRigid(current))return false;
 value=current;
 return true;
}

static bool BoltAimTransferBone(u32 bone,const PoseMatrix& source,const PoseMatrix& sourceRest,const PoseMatrix& base,
                               const PoseMatrix& sourceCamera,const PoseMatrix& restCamera,const PoseMatrix& baseCamera,
                               const PoseMatrix& liveCamera,PoseMatrix& value){
 if(!PoseRigid(source)||!PoseRigid(sourceRest)||!PoseRigid(base))return false;

 PoseMatrix result;
 if(bone==1){
  if(!PoseRigid(sourceCamera)||!PoseRigid(restCamera)||!PoseRigid(baseCamera)||!PoseRigid(liveCamera))return false;
  // Root1 carries the sampled shift relative to its camera into the live camera frame.
  const PoseMatrix sourceRelative=PoseMul(source,PoseInv(sourceCamera));
  const PoseMatrix restRelative=PoseMul(sourceRest,PoseInv(restCamera));
  const PoseMatrix baseRelative=PoseMul(base,PoseInv(baseCamera));
  const PoseMatrix delta=PoseMul(sourceRelative,PoseInv(restRelative));
  result=PoseMul(PoseMul(delta,baseRelative),liveCamera);
 }else{
  const PoseMatrix delta=PoseMul(source,PoseInv(sourceRest));
  result=PoseMul(delta,base);
 }
 if(!PoseRigid(result))return false;
 value=result;
 return true;
}
