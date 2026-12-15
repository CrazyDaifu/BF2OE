#pragma once
#include "PresentationClock.h"
// Temporary presentation lease. Native zoom, ammo, movement and permanent
// aim-memory remain separate. Enter only after SlideP1 reaches actual Active.
struct SlideSideLease {
 ActionOwnerSession owner;void *actor,*weapon,*context;u32 kind,active,releasing,zoom,generation,activationAt,exitAt;
 DefaultSidePolicy::State motion;float exitPhase,exitLower,reentryLower,reentrySeconds,exitOffset,reentryOffset;u32 exitDone,reentryActive;PresentationTime::State visualClock;
};
static SlideSideLease slide_side={0};
static const u32 SlideSideReturnMs=450,SlideSideSettleMs=40;
static void* slide_side_seen_actor=0;static u32 slide_side_seen_at=0;
static bool SlideSideIdentityLive(){
 SlideSideLease& s=slide_side;void* a=local_actor();void* w=a?inspect_weapon(a):0;
 if(!s.kind||a!=s.actor||w!=s.weapon||!a||!w||!LocalInfantryAccess::aliveAndControlled(a)||!ActionOwnerLive(s.owner,a,w))return false;
 void* ac=field<void*>(w,0x1a4);
 return field<u8>(w,0x1cc)&&!EquipmentReloadBlockedFor(a,w)&&ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)&&field<void*>(ac,4)==s.context;
}
static bool SlideSideLive(){return RuntimeConfig.slideEnabled&&SlideSideIdentityLive();}
static void SlideSideForget(){if(default_side.presentationOnly)DefaultSideReset();ActionOwnerClear(slide_side.owner);slide_side.kind=slide_side.active=slide_side.releasing=slide_side.reentryActive=0;}
static bool SlideSideProtected(){return slide_side.context&&playing_reload(slide_side.context);}
static bool SlideSideDefaultOwns(){
 return slide_side.kind==1&&!slide_side.exitDone&&SlideSideLive()&&!SlideSideProtected()&&DefaultSideLive()&&DefaultSideVisualZoomReady()&&slide_side.generation==default_side.generation;
}
static bool SlideSideRecoveryBlocksAim(void* actor){
 return actor&&slide_side.actor==actor&&slide_side.releasing&&SlideSideDefaultOwns();
}
static u32 SlideSideReturnStart(){
 return SlideP1::durationMs()-SlideSideReturnMs-SlideSideSettleMs;
}
static void SlideSideBeginReturn(SlideSideLease& s,u32 at,u32 now){
 // Preserve any missed start time while giving the return a fresh clock.
 PresentationTime::Begin(s.visualClock,now,DisplayPoseSerial(),DisplayPoseCanEvaluate());
 s.visualClock.elapsed=(float)(now-at);
 s.active=0;s.releasing=1;s.reentryActive=0;s.exitDone=0;s.exitAt=at;
 s.exitPhase=s.motion.phase;s.exitLower=s.motion.lowering;s.exitOffset=s.motion.offset;
}
static void SlideSideAdvance(){
 if(!SlideSideDefaultOwns())return;
 SlideSideLease& s=slide_side;u32 now=clock_ms();
 // Follow the physical timeline so a late input or render sample cannot
 // extend a normal return beyond the planned end of the slide.
 if(s.active&&SlideP1::state.mode==SlideP1::Active&&SlideP1::state.actor==s.actor&&
    SlideP1::state.activeAt==s.activationAt&&now-s.activationAt>=SlideSideReturnStart())
  SlideSideBeginReturn(s,s.activationAt+SlideSideReturnStart(),now);
 if(s.releasing){
  s.exitDone=now-s.exitAt>=SlideSideReturnMs;
  const float elapsed=PresentationTime::Elapsed(s.visualClock,now,DisplayPoseSerial(),DisplayPoseCanEvaluate());
  const float t=s.exitDone||elapsed>=SlideSideReturnMs?1.f:elapsed/SlideSideReturnMs;
  const float remaining=1-t*t*(3-2*t);
  s.motion.phase=s.exitPhase*remaining;
  s.motion.lowering=s.exitLower*remaining;
  s.motion.offset=s.exitOffset*remaining;
  s.motion.stamp=now;return;
 }
 float delta=PresentationTime::Step(s.visualClock,now,DisplayPoseSerial(),DisplayPoseCanEvaluate());
 s.motion.side=1;DefaultSidePolicy::Advance(s.motion,now,true,s.reentryActive?s.reentrySeconds:DefaultSideDuration(),delta);
 if(s.reentryActive){
  // Phase may already equal .5 while its offset is still partially released.
  // Recover the scalar offset independently; the normal policy would snap it
  // to one at that phase. No captured bone pose or synthetic phase detour.
  float t=s.visualClock.elapsed/(s.reentrySeconds*1000.0f);if(t>1)t=1;float smooth=t*t*(3-2*t);
  s.motion.lowering=s.reentryLower+(1-s.reentryLower)*smooth;
  s.motion.offset=s.reentryOffset+(1-s.reentryOffset)*smooth;if(t>=1)s.reentryActive=0;
 }
}
static float SlideSideDefaultPhase(float base){SlideSideAdvance();return SlideSideDefaultOwns()?slide_side.motion.phase:base;}
static float SlideSideDefaultLowering(float base){SlideSideAdvance();return SlideSideDefaultOwns()?slide_side.motion.lowering:base;}
static void SlideSideObserveAction(void* c){if(default_side.presentationOnly&&slide_side.context==c)SlideSideForget();}
static void SlideSideDefaultUserEdge(){
 if(!SlideSideDefaultOwns())return;if(default_side.presentationOnly){SlideSideForget();return;}SlideSideAdvance();
 if(SlideSideDefaultOwns()){
  default_side.motion=slide_side.motion;DefaultSidePolicy::ReanchorOffset(default_side.motion,1);default_side.motion.side=1;default_side.owns=1;DefaultSideStamp();
  SlideSideForget(); // the center dispatcher now toggles the actually shown SIDE
 }
}
static void SlideSideRelease(){
 SlideSideLease& s=slide_side;if(!s.kind||!s.active)return;
 if(!SlideSideIdentityLive()){SlideSideForget();return;}
 SlideSideAdvance();
 if(s.active){const u32 now=clock_ms();SlideSideBeginReturn(s,now,now);}
 if(!RuntimeConfig.slideEnabled||SlideSideProtected())SlideSideForget();
}
static void SlideSideUpdate(){
 SlideSideLease& s=slide_side;
 bool active=SlideP1::state.mode==SlideP1::Active;
 if(!active){slide_side_seen_actor=0;slide_side_seen_at=0;}
 if(s.kind){
  if(!SlideSideIdentityLive()||!DefaultSideLive()||!DefaultSideVisualZoomReady()||s.generation!=default_side.generation){SlideSideForget();return;}
  // A new reload during the return cancels the lease, not just its
  // current drawing. Never resume an old slide tail after that action ends.
  if(s.releasing&&(!RuntimeConfig.slideEnabled||SlideSideProtected())){SlideSideForget();return;}
  void* z=field<void*>(s.weapon,0x18c);
  if(s.active&&(!active||!RuntimeConfig.slideEnabled||SlideSideProtected()||!z||field<u32>(z,0xc)!=s.zoom))SlideSideRelease();
  if(s.kind){
   DefaultSideAdvance();
   // A distinct physical slide may start before the old visual return ends.
   // Reclaim only this same live owner, at its currently displayed progress;
   // never revive a canceled action or restart at HIP/full SIDE.
   if(s.releasing&&active&&RuntimeConfig.slideEnabled&&SlideP1::state.actor==s.actor&&SlideP1::state.weapon==s.weapon&&
      SlideP1::state.activeAt!=s.activationAt&&z&&SlideSideDefaultOwns()){
    SlideSideAdvance();s.active=1;s.releasing=0;s.exitDone=0;s.activationAt=SlideP1::state.activeAt;s.zoom=field<u32>(z,0xc);
    s.reentryLower=s.motion.lowering;s.reentryOffset=s.motion.offset;s.reentrySeconds=DefaultSideDuration();PresentationTime::Begin(s.visualClock,clock_ms(),DisplayPoseSerial(),DisplayPoseCanEvaluate());s.reentryActive=1;
    s.motion.side=1;s.motion.stamp=clock_ms();
    slide_side_seen_actor=s.actor;slide_side_seen_at=s.activationAt;
   }
   if(s.releasing&&s.exitDone){SlideSideForget();return;}SlideSideAdvance();
  }
  if(s.kind)return;
 }
 if(!active||!RuntimeConfig.slideEnabled||clock_ms()-SlideP1::state.activeAt>=SlideSideReturnStart())return;
 void* a=SlideP1::state.actor;void* w=SlideP1::state.weapon;
 if(!a||a!=local_actor()||w!=inspect_weapon(a)||!LocalInfantryAccess::aliveAndControlled(a)||!field<u8>(w,0x1cc))return;
 if(slide_side_seen_actor==a&&slide_side_seen_at==SlideP1::state.activeAt)return;
 void* ac=field<void*>(w,0x1a4);void* c=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)?field<void*>(ac,4):0;
 if(!c||EquipmentReloadBlockedFor(a,w)||playing_reload(c))return;
 void* z=DefaultSideZoomComponent(w);if(!z||DefaultSideConsumerZoom(z)>1)return;
 int profileIndex=WeaponProfileIndex(w);
 bool presentationOnly=profileIndex>=0;
 slide_side_seen_actor=a;slide_side_seen_at=SlideP1::state.activeAt;
 if(presentationOnly){
  DefaultSideContract reference;if(!DefaultSideSlideContract(w,reference))return;
  DefaultSideReset();ActionOwnerSession refOwner={0};if(!ActionOwnerCapture(refOwner,a,w))return;
  default_side.owner=refOwner;default_side.actor=a;default_side.weapon=w;default_side.contract=reference;default_side.valid=default_side.presentationOnly=1;default_side.entryRate=1;
  default_side.referenceProfile=(u32)profileIndex+1;default_side.referenceGeneration=WeaponProfiles[profileIndex].generation;
  DefaultSidePolicy::Reset(default_side.motion);default_side.motion.phase=field<u32>(z,0xc)?1.0f:0.0f;default_side.motion.target=default_side.motion.phase;default_side.motion.initialized=true;DefaultSideStamp();
 }else{
  if(!DefaultSideCanonical()&&!DefaultSideInput(0,0,a,w,false,false))return;
  if(!DefaultSideAdvance()||!DefaultSideGraphCurrent()||default_side.contract.context!=c)return;
 }
 ActionOwnerSession owner={0};if(!ActionOwnerCapture(owner,a,w)){if(presentationOnly)DefaultSideReset();return;}
 s.owner=owner;s.actor=a;s.weapon=w;s.context=c;s.kind=1;s.active=1;s.releasing=0;s.exitDone=0;s.reentryActive=0;
 s.zoom=field<u32>(z,0xc);
 s.activationAt=SlideP1::state.activeAt;s.generation=default_side.generation;s.motion=default_side.motion;DefaultSidePolicy::ReanchorOffset(s.motion,1);s.motion.side=1;s.motion.stamp=clock_ms();PresentationTime::Begin(s.visualClock,s.motion.stamp);
 // A fresh lease can inherit a partial release/reentry at phase .5, or
 // MAIN-to-HIP's exact midpoint. There is no authored phase span left to
 // recover its visible offset: reuse the existing reentry, not a dt=0 snap.
 if(s.motion.phase==.5f&&(s.motion.lowering<1||s.motion.offset<1)){
  s.reentryLower=s.motion.lowering;s.reentryOffset=s.motion.offset;s.reentrySeconds=DefaultSideDuration();s.reentryActive=1;
 }
}
