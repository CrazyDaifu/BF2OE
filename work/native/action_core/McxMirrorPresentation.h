#pragma once
// Private U6 extension: only local57, borrowed across the existing synchronous
// hierarchy scope, restored before native resumes. No persistent pose pointer.
#define FirstPersonDisplayMode 1
static bool McxMirrorAssetPair(void* bundle,float t,PoseMatrix& gun,PoseMatrix& mirror){
 void* animation=RootSingleAnimation(bundle);float length=bundle?field<float>(bundle,0x1c):0;
 if(!animation||!(length>0&&length<=60)||!(t>=0&&t<=length+2))return false;
 u32 count=field<unsigned short>(animation,0x3c);if(!count||count>10000)return false;
 float sample=(t<length?t:length)/length*(count-1);u32 frame=(u32)(int)sample;McxMirrorDebug.lastFrame=frame;
 if(!RootReadAssetFrame(animation,54,frame,&gun)||!RootReadAssetFrame(animation,57,frame,&mirror))return false;
 if(frame+1<count){PoseMatrix nextGun,nextMirror;if(!RootReadAssetFrame(animation,54,frame+1,&nextGun)||!RootReadAssetFrame(animation,57,frame+1,&nextMirror))return false;gun=RootArmInterpolate(gun,nextGun,sample-frame);mirror=RootArmInterpolate(mirror,nextMirror,sample-frame);}return true;
}
static void McxMirrorApply(void* skeleton,void* actor,u32 caller){
 // Radial gestures borrow bones 2–27. DisplayPoseEnd restores bone 57 before
 // GestureEnd checks the untouched bones, so both layers can render together.
 if(!FirstPersonDisplayMode||!display_scope.locked||display_scope.thread!=DisplayPoseThread()||display_scope.depth!=1||display_scope.skeleton!=skeleton||mirror_temporary.active||caller!=(u32)RootHierarchyReturnAddress||!actor||actor!=local_actor()||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton))return;
 void* w=inspect_weapon(actor);void* ac=w?field<void*>(w,0x1a4):0;void* ctx=ac?field<void*>(ac,4):0;if(!ActionOwnerLive(aim_switch_owner,actor,w)||!mcx_live(ctx)||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return;
 void* head=field<void*>(ctx,0x60);u32 count=field<u32>(ctx,0x64);if(!head||count>256){++McxMirrorDebug.missing;return;}
 // The attachment is independent of body motion. The supplied first draw
 // is BASE-authored even when ALT remains committed; universal holster adds
 // only a root display transform and does not select an authored instance.
 bool lifecycle=false,flip=false,tail=false,ambiguous=false;void* instance=0;
 const McxMirrorFlipReceipt& receipt=mcx_mirror_flip;u32 variant=mcx_variant(ctx);
 // Native update may reach/retire the endpoint before the next input pass
 // consumes its cue. Use that exact receipt, never stale input intent.
 if(receipt.work&&receipt.weapon==w&&receipt.context==ctx&&receipt.proxy==mcx_m3.weaponProxy&&aim_memory_live(receipt.proxy,w)&&mcx_m3.seen&&mcx_m3.endedWork==receipt.work)variant=receipt.targetVariant;
 void* node=field<void*>(head,0);
 for(u32 i=0;i<count;i++){
  if(!node||node==head){++McxMirrorDebug.missing;return;}void* inst=field<void*>(node,8);node=field<void*>(node,0);if(!inst){++McxMirrorDebug.missing;return;}
  void* b=field<void*>(inst,8);float weight=field<float>(inst,0x28),scale=field<float>(inst,0x24),factor=field<float>(inst,0x20);
  // +28 already contains native squared fade. These independent multipliers
  // gate real contribution; neither is a replacement fade curve.
  if(!(weight>=0&&weight<=1.01f&&scale>=0&&scale<=1.01f&&factor>=0&&factor<=1.01f)){++McxMirrorDebug.missing;return;}
  bool contributes=weight*scale*factor>.00001f;
  if(b&&(mcx_is_deploy(ctx,b)||WeaponProfileLifecycleInstance(ctx,inst))&&contributes)lifecycle=true;
  if(!contributes||!McxIsFlipBundle(ctx,b))continue;
  if(flip)ambiguous=true;flip=true;instance=inst;
  const float t=field<float>(inst,0x10),len=field<float>(b,0x1c),fade=field<float>(b,0x24);
  const McxMirrorFlipReceipt& r=mcx_mirror_flip;
  bool owned=r.work&&r.weapon==w&&r.context==ctx&&r.proxy==mcx_m3.weaponProxy&&aim_memory_live(r.proxy,w)&&
   r.instance==inst&&r.bundle==b&&r.trigger==field<void*>(inst,0xc);
  // All four verified nonloop clips settle at frame19 (.514583s), before
  // their .59s native tail. Preserve the authored/mixed action up to that
  // boundary, then exclude the old idle attachment leaking through its fade.
  // No sampled clock, native weight, event, other bone or Play is changed.
  tail=owned&&!field<u8>(b,0x29)&&!field<u8>(b,0x2b)&&weight>=0&&weight<=1.01f&&
   t>=0&&t<=len+2&&McxFlipPlaybackRateMatches(r,inst)&&fade>=0&&fade<len&&t>=len-fade;
  if(tail)variant=r.targetVariant;
 }
 if(node!=head){++McxMirrorDebug.missing;return;}
 // A lifecycle action must never replay even a stale/cancelled optical flip.
 // Unknown or simultaneous flips remain native, not adopted by name alone.
 if(flip&&!lifecycle&&(!tail||ambiguous)){++McxMirrorDebug.flipFrames;return;}
 if(lifecycle)variant=mcx_variant(ctx);
 void* bundle=mcx_named(ctx,variant?"ac_CQ300_stand_alt":"still");PoseMatrix gun,mirror;
 if(!McxMirrorAssetPair(bundle,0,gun,mirror)){++McxMirrorDebug.missing;return;}
 u8* pose=field<u8*>(skeleton,4);PoseMatrix nativeGun,raw;for(u32 j=0;j<16;j++){nativeGun.a[j]=field<float>(pose,54*72+j*4);raw.a[j]=field<float>(pose,57*72+j*4);}
 if(!PoseRigid(nativeGun)||!PoseRigid(raw))return;
 PoseMatrix output=PoseMul(PoseMul(mirror,PoseInv(gun)),nativeGun);
 if(DisplayMirrorPublish(skeleton,pose,field<void*>(skeleton,8),raw,output)){if(flip)++McxMirrorDebug.flipFrames;else ++McxMirrorDebug.canonicalFrames;McxMirrorDebug.lastInstance=(u32)instance;}else ++McxMirrorDebug.rejected;
}
