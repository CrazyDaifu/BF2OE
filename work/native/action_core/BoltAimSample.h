#pragma once
#include "SightInertia.h"
#include "AdsActionDepth.h"
#include "AdsPoseBasis.h"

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

// The ongoing shot and sway are already mixed into the live pose. Subtract
// only the measured shift layer, scaled by its actual native contribution.
struct BoltAdsReference {
 PoseMatrix idle,rest;
 bool active,rebase;
 bool bind(const PoseMatrix& aim,const PoseMatrix& start,const PoseMatrix& end){
  active=rebase=false;
  if(!PoseRigid(aim)||!PoseRigid(start)||!PoseRigid(end)||
     !(aim.a[14]>.05f&&aim.a[12]*aim.a[12]+aim.a[13]*aim.a[13]<.09f))return false;
  const float gap=PoseBaseline::separation2(start,aim);
  const float drift=PoseBaseline::separation2(start,end);
  const float angle=PoseBaseline::turn2(start,aim),turn=PoseBaseline::turn2(start,end);
  // A persistent offset between matching endpoints, not a deliberate
  // turn, hidden mesh or a one-way action that changes the grip.
  if(gap>.15f*.15f||drift>.005f*.005f||angle>.0025f||turn>.0025f)return false;
  // A remote scope pivot can still supply a reliable stroke about its own
  // rest. Only nearby sight geometry gets a lateral/rotational rebase.
  idle=aim;rest=start;active=true;rebase=aim.a[14]<.8f&&gap>.04f*.04f;
  return true;
 }
 bool correct(const PoseMatrix& sample,float weight,PoseMatrix& live)const{
  if(!active||!(weight>0&&weight<=1.01f)||!PoseRigid(sample)||!PoseRigid(live))return false;
  if(weight>1)weight=1;
  const float bias=rest.a[14]-idle.a[14];
  const float origin=(rebase||bias>.005f||bias<-.005f)?rest.a[14]:idle.a[14];
  const float dz=sample.a[14]-idle.a[14];
  const float goal=AdsActionDepth::mechanical(sample.a[14],origin,rebase?.5f:1.f);
  if(!rebase&&goal==dz)return false;
  PoseMatrix result=live;
  if(rebase){
   // Half the authored swing about the visible rest orientation. Do not
   // scale the live transform, which also contains recoil and movement.
   const PoseMatrix inverse=PoseMul(PoseInv(sample),rest);
   result=PoseMul(live,RootArmInterpolate(PoseIdentity(),inverse,weight*.5f));
   for(u32 j=12;j<14;j++)
    result.a[j]=live.a[j]-weight*((rest.a[j]-idle.a[j])+.5f*(sample.a[j]-rest.a[j]));
  }
  result.a[14]=live.a[14]+weight*(goal-dz);
  if(!PoseRigid(result))return false;
  live=result;return true;
 }
};
