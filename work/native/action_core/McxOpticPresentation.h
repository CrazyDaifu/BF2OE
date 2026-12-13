#pragma once
// The optic action always plays the HIP Bundle. Its ADS receipt supplies the
// ADS visual basis for this exact instance, including its native fade tail.
static bool McxOpticOwnsSample(const McxMirrorFlipReceipt& receipt,void* instance,void* skeleton){
 if(display_scope.locked||!receipt.anchors.ads||!receipt.work||receipt.work!=mcx_mirror_flip.work||
    receipt.instance!=instance||receipt.instance!=mcx_mirror_flip.instance||
    receipt.bundle!=field<void*>(instance,8)||receipt.trigger!=field<void*>(instance,0xc)||
    !McxFlipPlaybackRateMatches(receipt,instance)||!aim_memory_live(receipt.proxy,receipt.weapon))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!actor||weapon!=receipt.weapon||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton))return false;
 void* zoom=field<void*>(weapon,0x18c);
 return zoom&&field<u32>(zoom,0xc)&&mcx_live(receipt.context)&&DefaultSideMember(receipt.context,instance);
}
static bool McxOpticMirrorBasis(const McxMirrorFlipReceipt& receipt,float time,PoseMatrix& basis){
 const McxOpticAnchors& a=receipt.anchors;
 const u32 frames=field<unsigned short>(a.source,0x3c);
 const float settle=McxFlipSettledAt(field<float>(receipt.bundle,0x1c));
 if(frames<2||!(settle>0)||!a.adsTarget)return false;
 PoseMatrix hipGun,adsGun,sourceBegin,sourceEnd,adsBegin,adsEnd;
 if(!RootReadAssetFrame(a.hip,54,0,&hipGun)||!RootReadAssetFrame(a.ads,54,0,&adsGun)||
    !RootReadAssetFrame(a.source,57,0,&sourceBegin)||!RootReadAssetFrame(a.source,57,frames-1,&sourceEnd)||
    !RootReadAssetFrame(a.ads,57,0,&adsBegin)||!RootReadAssetFrame(a.adsTarget,57,0,&adsEnd))return false;
 basis=PoseMul(PoseInv(hipGun),adsGun);
 const PoseMatrix projectedBegin=PoseMul(sourceBegin,basis),projectedEnd=PoseMul(sourceEnd,basis);
 const float phase=time<settle?time/settle:1.0f;
 // Small differences between HIP and ADS rest offsets must converge to the
 // actual ADS endpoint before the native fade hands back to the idle pose.
 for(u32 axis=12;axis<15;axis++)basis.a[axis]+=(adsBegin.a[axis]-projectedBegin.a[axis])*(1-phase)+
                                           (adsEnd.a[axis]-projectedEnd.a[axis])*phase;
 return PoseRigid(basis);
}
static bool McxOpticApplyOwned(void* instance,void* skeleton){
 const McxMirrorFlipReceipt receipt=mcx_mirror_flip;
 if(!instance||!McxOpticOwnsSample(receipt,instance,skeleton))return false;
 u32 before=0;if(!DefaultSideQueueCount(skeleton,before))return false;
 typedef void (__thiscall* Sample)(void*,void*);
 engine<Sample>(0x7fe200)(instance,skeleton);
 u32 after=0;
 if(!DefaultSideQueueCount(skeleton,after)||after!=before+1||!McxOpticOwnsSample(receipt,instance,skeleton))return true;
 u8* queue=field<u8*>(skeleton,0x3c)+before*28;
 float time=field<float>(queue,8);
 if(field<void*>(queue,4)!=receipt.anchors.source||field<void*>(queue,0x14)||!(time>=0&&time<=60))return true;
 WeaponFirePose::View* view=WeaponFirePose::Acquire(skeleton);
 PoseMatrix mirrorBasis;
 if(!view||!McxOpticMirrorBasis(receipt,time,mirrorBasis)||
    !WeaponFireBuildView(*view,receipt.anchors.source,receipt.anchors.hip,receipt.anchors.ads,time,true,&mirrorBasis)){
  WeaponFirePose::Cancel(view);
  // The exact appended record would otherwise mix a HIP camera into ADS.
  *(float*)queue=0;
  return true;
 }
 *(void**)(queue+4)=view->asset;*(float*)(queue+8)=0;
 return true;
}
