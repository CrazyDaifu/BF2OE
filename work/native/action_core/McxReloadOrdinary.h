#pragma once
#include "ReloadTimingPlan.h"
// Local receipt captured before the one native Start call.
// Per-weapon timing commits only after an owned native acceptance and Play.
// Legacy symbol names remain private integration seams, not authoring syntax.
#define McxOrdinaryReloadMode (RuntimeConfig.modernReload)
#define McxTacticalTempoMode (RuntimeConfig.modernReload)
#define McxDoubleReloadMode (RuntimeConfig.modernReload)
#define McxReloadContinuityMode (1)
struct McxReloadAdmissionTrace {volatile u32 reason,bundle,count,flags,lengthBits,expectedBits,contextMask,stage,capabilityReason;};
extern "C" McxReloadAdmissionTrace McxReloadAdmissionDebug={0};
struct ReloadSoundReceipt {void* component;u32 serial;};
static bool ReloadSoundPrepare(void*,u32,u32,u32,float,float,float,float,u32&,float&,ReloadSoundReceipt&);
static void ReloadSoundAbandon(const ReloadSoundReceipt&);
static void ReloadSoundAbandonCurrent(void*);
enum {ReloadSoundAlternateFirst=WeaponProfile::SoundCount,
 ReloadSoundNative=ReloadSoundAlternateFirst+WeaponProfile::SoundCount,ReloadSoundOff=ReloadSoundNative+1,ReloadSoundSilent=ReloadSoundOff+1};
static u32 ReloadProfileSlot(bool fast){
 return fast?WeaponProfile::SoundReloadFast:WeaponProfile::SoundReloadNormal;
}
struct McxReloadReceipt {void *actor,*weapon,*ammo,*context,*bundle,*instance,*trigger;u32 start,commit,end,empty,variant,accepted,applied,earlyVisual;float seconds,rate;u32 originalCommit,originalEnd,timingApplied,tempoPending,fast,profileTicks,profileCommit,soundIndex;float sourceSeconds,nativeSeconds,soundRate;u32 reusedFast,profileIndex,generation;ReloadSoundReceipt audio;WeaponProfile::ActionFades fades;bool retimed;};
static McxReloadReceipt mcx_reload={0};
static ActionOwnerSession mcx_reload_owner={0};
static bool McxMechanicalOwnerBound(void* a,void* w){return a&&a==local_actor()&&LocalInfantryAccess::aliveAndControlled(a)&&inspect_weapon(a)==w&&field<u8>(w,0x1cc)&&ActionOwnerLive(mcx_reload_owner,a,w);}
static bool ReloadReceiptGenerationLive(){McxReloadReceipt& r=mcx_reload;return r.profileIndex<WeaponProfileCount&&WeaponProfileBinding(r.weapon,r.context)==(int)r.profileIndex&&WeaponProfiles[r.profileIndex].generation==r.generation;}
struct McxReloadDebugData {volatile u32 captures,accepted,plays,duplicates,denied,empty,variant,start,commit,end,rateBits,instance,attempts,reason,boundActor,boundWeapon,originalCommit,originalEnd,tempoApplied,soundSelections,soundComponent,fastSoundHandle,fast,profileTicks;};
extern "C" McxReloadDebugData McxReloadDebug={0};
static void McxReloadCancel(){
 McxReloadReceipt& r=mcx_reload;
 const auto audio=r.audio;r.audio={};
 r.actor=0;r.accepted=r.applied=r.earlyVisual=r.timingApplied=r.tempoPending=r.fast=0;
 r.retimed=false;
 ActionOwnerClear(mcx_reload_owner);
 ReloadSoundAbandon(audio);
}
static void McxReloadCapture(void* actor,void* weapon,void* ammo,u32 start,bool fast=false){
 // Only a current local Start may replace the local receipt. Foreign AI is inert.
 if(!actor||actor!=local_actor()||!weapon||inspect_weapon(actor)!=weapon||reload_ammo(weapon)!=ammo)return;
 McxReloadCancel();
 if(mcx_reload.actor||actor!=local_actor()||inspect_weapon(actor)!=weapon)return;
 ReloadSoundAbandonCurrent(weapon);
 if(mcx_reload.actor||actor!=local_actor()||inspect_weapon(actor)!=weapon||reload_ammo(weapon)!=ammo)return;
 if(!McxOrdinaryReloadMode||WeaponProfileIndex(weapon)<0)return;
 ++McxReloadDebug.attempts;McxReloadDebug.reason=1;
 McxReloadDebug.boundActor=pose_binding.actor;McxReloadDebug.boundWeapon=pose_binding.weapon;
 void* ac=field<void*>(weapon,0x1a4);void* z=field<void*>(weapon,0x18c);void* temp=field<void*>(ammo,0x4c);
 McxReloadDebug.reason=2;
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||!z||field<u32>(z,0xc)>1||!temp||field<u32>(temp,0x3c)||field<u32>(ammo,0x3c)>2)return;
 void* context=field<void*>(ac,4);bool empty=false;
 McxReloadDebug.reason=3;
 const int index=context?WeaponProfileBinding(weapon,context):-1;
 if(index<0||((field<u32>(context,8)&16)&&!McxReloadContinuityMode)||!reload_empty(ammo,empty)||empty||(mcx_template(weapon)&&mcx_m3.stage))return;
 if(!ActionOwnerCapture(mcx_reload_owner,actor,weapon)||!McxMechanicalOwnerBound(actor,weapon)){ActionOwnerClear(mcx_reload_owner);return;}
 mcx_reload.actor=actor;mcx_reload.weapon=weapon;mcx_reload.ammo=ammo;mcx_reload.context=context;
 mcx_reload.start=start;mcx_reload.fast=fast&&McxDoubleReloadMode;mcx_reload.empty=0;mcx_reload.variant=mcx_template(weapon)?mcx_variant(context):0;mcx_reload.profileIndex=(u32)index;mcx_reload.generation=WeaponProfiles[mcx_reload.profileIndex].generation;++McxReloadDebug.captures;McxReloadDebug.reason=0;
}
struct ReloadProfileCandidate {
 void* bundle;
 float sourceLength,requestedLength;
 u32 soundIndex;
 WeaponProfile::ActionFades fades;
};

static bool ReloadReadCandidate(void* bundle,void* native,u32 soundIndex,float requestedLength,
                                const WeaponProfile::ActionFades& fades,ReloadProfileCandidate& out){
 if(!bundle||field<void*>(bundle,0)!=field<void*>(native,0)||!RootSingleAnimation(bundle)||
    field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))return false;
 float length=field<float>(bundle,0x1c);
 if(!ReloadTiming::Duration(length))return false;
 // A source that forces its own speed cannot safely accept a different clock.
 if(field<u8>(bundle,0x28))return false;
 out={bundle,length,requestedLength,soundIndex,fades};
 return true;
}

static u32 ReloadAlternateSound(const WeaponProfile::Profile& profile,u32 branch,u32 inheritedBranch){
 if(profile.alternateReloadSounds[branch].mode!=WeaponProfile::Base)return ReloadSoundAlternateFirst+branch;
 // Fast can borrow the nonempty animation. Its authored sound (or off)
 // still wins over anything declared for the borrowed branch.
 if(profile.sounds[branch].mode!=WeaponProfile::Base)return branch;
 if(inheritedBranch!=branch&&profile.alternateReloadSounds[inheritedBranch].mode!=WeaponProfile::Base)return ReloadSoundAlternateFirst+inheritedBranch;
 return inheritedBranch;
}

static const WeaponProfile::SoundReference& ReloadSoundReference(const WeaponProfile::Profile& profile,u32 index){
 return index<ReloadSoundAlternateFirst?profile.sounds[index]:profile.alternateReloadSounds[index-ReloadSoundAlternateFirst];
}

static bool ReloadSamePairSound(const WeaponProfile::Profile& profile,u32 branch,u32 primary,u32 alternate){
 if(profile.sounds[branch].mode!=WeaponProfile::Base)primary=branch;
 if(primary==alternate)return true;
 if(primary>=ReloadSoundNative||alternate>=ReloadSoundNative)return false;
 const auto& first=ReloadSoundReference(profile,primary);
 const auto& second=ReloadSoundReference(profile,alternate);
 return first.mode==second.mode&&(first.mode==WeaponProfile::Off||
        (first.mode==WeaponProfile::Explicit&&WeaponProfile::Equal(first.name,second.name)));
}

// Resolve the current branch without drawing. Capability and audio fallback
// callers can inspect these candidates without changing later playback choices.
static u32 ReloadProfileCandidates(void* context,bool empty,bool fast,u32 variant,ReloadProfileCandidate (&out)[2],u32& reused){
 if(empty)return 0;
 int index=WeaponProfileContextIndex(context);if(index<0)return 0;
 const WeaponProfile::Profile& p=WeaponProfiles[index].profile;
 const u32 ordinary=WeaponProfile::ReloadNormal;
 const u32 slot=fast?WeaponProfile::ReloadFast:ordinary;
 void* native=RootSingleBundle(RootResolveReload(context));if(!native)return 0;
 for(u32 source=slot;;source=ordinary){
  reused=source!=slot;
  const auto& primary=p.actions[source];
  if(primary.mode==WeaponProfile::Off)return 0;
  const u32 soundIndex=ReloadProfileSlot(fast&&!reused);
  u32 count=0;
  if(primary.mode==WeaponProfile::Explicit){
   const char* name=primary.paired&&variant?primary.alt:primary.base;
   void* bundle=name[0]?mcx_named(context,name):native;
   if(ReloadReadCandidate(bundle,native,soundIndex,p.actionLengths[source],p.fades[source],out[0]))++count;
  }
  if(const char* name=WeaponProfile::SelectAlternate(p,source,variant)){
   void* bundle=mcx_named(context,name);
   const u32 branch=ReloadProfileSlot(fast);
   const u32 alternateSound=ReloadAlternateSound(p,branch,soundIndex);
   const auto fades=WeaponProfile::AlternateActionFades(p,source);
   const float requestedLength=WeaponProfile::AlternateActionLength(p,source);
   const bool duplicate=count&&bundle==out[0].bundle&&requestedLength==out[0].requestedLength&&
      ReloadSamePairSound(p,branch,out[0].soundIndex,alternateSound)&&
      WeaponProfile::SameActionFades(out[0].fades,fades);
   if(!duplicate&&ReloadReadCandidate(bundle,native,alternateSound,requestedLength,fades,out[count]))++count;
  }
  if(count)return count;
  if(primary.mode==WeaponProfile::Explicit||source==ordinary)return 0;
  // With no usable dedicated fast candidate, borrow the nonempty pool.
 }
}

struct ReloadPlannedCandidate {
 void* bundle;
 ReloadTiming::Plan timing;
 u32 soundIndex;
 float soundSource;
 WeaponProfile::ActionFades fades;
 bool retimed;
};
static u32 ReloadProfilePlans(void* context,bool empty,bool fast,u32 variant,u32 ticks,float nativeSeconds,u32 commit,ReloadPlannedCandidate (&plans)[2],u32& reused){
 ReloadProfileCandidate candidates[2]={};
 const u32 count=ReloadProfileCandidates(context,empty,fast,variant,candidates,reused);
 if(!count)return 0;
 const float fastSpeed=(float)(int)RuntimeConfig.fastReloadReusePercent/100.0f;
 u32 usable=0;
 // Each possible draw owns its own target clock. Only borrowing a nonempty
 // action for fast reload applies the global speed multiplier.
 for(u32 i=0;i<count;i++){
  const auto& candidate=candidates[i];
  auto& plan=plans[usable];
  if(!ReloadTiming::Build(candidate.sourceLength,reused!=0,
      fastSpeed,ticks,nativeSeconds,commit,plan.timing,candidate.requestedLength))continue;
  plan.bundle=candidate.bundle;
  plan.soundIndex=candidate.soundIndex;
  plan.fades=candidate.fades;
  plan.retimed=candidate.requestedLength>0;
  // An authored alternate sound follows its own clip. A shared branch sound
  // keeps candidate one's source interval, including when fast reuses it.
  plan.soundSource=plan.soundIndex>=ReloadSoundAlternateFirst&&plan.soundIndex<ReloadSoundNative
      ?candidate.sourceLength:candidates[0].sourceLength;
  ++usable;
 }
 if(WeaponVariantIndex(usable)){
  const auto first=plans[0];plans[0]=plans[1];plans[1]=first;
 }
 return usable;
}
static void McxReloadAccepted(){
 McxReloadReceipt& r=mcx_reload;if(!r.actor||r.accepted)return;if(r.earlyVisual){McxReloadDebug.reason=4;McxReloadCancel();return;}McxReloadDebug.reason=5;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(actor!=r.actor||weapon!=r.weapon||reload_ammo(weapon)!=r.ammo||!McxMechanicalOwnerBound(actor,weapon)||!ReloadReceiptGenerationLive()||field<u32>(r.ammo,0x3c)!=3){McxReloadCancel();return;}
 void* temp=field<void*>(r.ammo,0x4c);if(!temp||field<u32>(temp,0x3c)){McxReloadCancel();return;}
 u32 ticks=field<u32>(temp,0x10),commit=field<u32>(r.ammo,0x1c),end=field<u32>(r.ammo,0x20);float seconds=field<float>(temp,0xc);
 McxReloadDebug.reason=6;
 if(!ticks||ticks>100000||!ReloadTiming::Duration(seconds)||end-r.start!=ticks||commit==r.start||commit-r.start>ticks||field<u8>(r.ammo,0x40)){McxReloadCancel();return;}
 ReloadPlannedCandidate plans[2]={};u32 reused=0;
 const u32 count=ReloadProfilePlans(r.context,r.empty!=0,r.fast!=0,r.variant,ticks,seconds,commit-r.start,plans,reused);
 if(!count){McxReloadCancel();McxReloadDebug.reason=7;return;}
 // All three clocks share the same source-to-target transformation. Sound
 // fallback has its own ordinary source interval, not the fast clip length.
 ReloadProfileCandidate ordinary[2]={};u32 ordinaryReuse=0,ordinarySound=ReloadSoundNative;
 float ordinarySeconds=seconds;
 if(ReloadProfileCandidates(r.context,false,false,r.variant,ordinary,ordinaryReuse)){
  ordinarySeconds=ordinary[0].sourceLength;ordinarySound=ordinary[0].soundIndex;
 }
 u32 soundIndex=0;float soundRate=1;const ReloadPlannedCandidate* selected=0;
 const u32 soundSlot=ReloadProfileSlot(r.fast!=0);
 // Try the original draw once. If its cue cannot be prepared, only the next
 // complete pair in this same branch may use the existing reload request.
 for(u32 i=0;i<count;i++){
  const auto& candidate=plans[i];
  if(ReloadSoundPrepare(weapon,soundSlot,candidate.soundIndex,ordinarySound,candidate.timing.seconds,
       candidate.soundSource,ordinarySeconds,seconds,soundIndex,soundRate,r.audio)){
   selected=&candidate;break;
  }
 }
 // An unavailable cue must not turn a valid nonempty reload into the empty
 // animation. Keep the original draw and wait for the same verified Play.
 if(!selected){
  selected=&plans[0];soundIndex=ReloadSoundSilent;soundRate=1;
 }
 // A silent or native cue still owns an audio event for this component.
 if(!r.audio.component)r.audio.component=field<void*>(weapon,0x190);
 const auto& plan=selected->timing;
 r.originalCommit=commit;r.originalEnd=end;r.timingApplied=0;r.tempoPending=1;
 r.profileTicks=plan.ticks;r.profileCommit=plan.commit;r.soundIndex=soundIndex;
 r.sourceSeconds=plan.sourceSeconds;r.nativeSeconds=seconds;r.reusedFast=reused;r.soundRate=soundRate;
 r.fades=selected->fades;r.retimed=selected->retimed;
 r.bundle=selected->bundle;r.instance=r.trigger=0;r.commit=commit;r.end=end;r.seconds=plan.seconds;r.rate=plan.rate;r.accepted=1;
 ++McxReloadDebug.accepted;McxReloadDebug.reason=0;McxReloadDebug.empty=r.empty;McxReloadDebug.variant=r.variant;McxReloadDebug.start=r.start;McxReloadDebug.commit=commit;McxReloadDebug.end=end;McxReloadDebug.rateBits=*(u32*)&r.rate;McxReloadDebug.originalCommit=r.originalCommit;McxReloadDebug.originalEnd=r.originalEnd;McxReloadDebug.fast=r.fast;McxReloadDebug.profileTicks=r.profileTicks;
}
static void McxReloadTimingRead(void* weapon,void* ammo,u32 start,u32& ticks,u32& commit,u32& end,float& seconds){
 McxReloadReceipt& r=mcx_reload;
 if(McxTacticalTempoMode&&r.actor&&r.accepted&&r.timingApplied&&ReloadReceiptGenerationLive()&&weapon==r.weapon&&ammo==r.ammo&&start==r.start&&field<u32>(ammo,0x3c)==3&&field<u32>(ammo,0x1c)==r.commit&&field<u32>(ammo,0x20)==r.end){ticks=r.profileTicks;commit=r.commit;end=r.end;seconds=r.seconds;}
}
static void McxReloadFinalizeAdmission(){
 McxReloadReceipt& r=mcx_reload;
 // Root's early Play must succeed before native timing is changed. If that
 // route is unavailable, later native notifications retain original time/audio.
 if(r.actor&&r.tempoPending&&!r.timingApplied){McxReloadCancel();r.seconds=r.nativeSeconds;r.rate=r.sourceSeconds/r.nativeSeconds;McxReloadDebug.rateBits=*(u32*)&r.rate;McxReloadDebug.reason=13;}
}
static bool McxTacticalSoundTicket(void* component){
 McxReloadReceipt& r=mcx_reload;void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 return McxTacticalTempoMode&&r.audio.component==component&&r.actor==actor&&r.weapon==weapon&&r.accepted&&r.applied&&r.timingApplied&&ReloadReceiptGenerationLive()&&McxMechanicalOwnerBound(actor,weapon)&&reload_ammo(weapon)==r.ammo&&field<void*>(weapon,0x190)==component&&field<u32>(r.ammo,0x3c)==3&&field<u32>(r.ammo,0x20)==r.end;
}
// Root presentation asks for the exact mechanical identity BEFORE its one Play.
// It then tracks the actual selected bundle and trigger for contribution/exit.
static bool McxReloadSelection(void* context,void*& bundle,float& rate){
 McxReloadReceipt& r=mcx_reload;void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!McxOrdinaryReloadMode||!r.actor||!r.accepted||r.applied||context!=r.context)return false;
 if(actor!=r.actor||weapon!=r.weapon||reload_ammo(weapon)!=r.ammo||!McxMechanicalOwnerBound(actor,weapon)||!ReloadReceiptGenerationLive()||field<u32>(r.ammo,0x3c)!=3||field<u32>(r.ammo,0x1c)!=r.commit||field<u32>(r.ammo,0x20)!=r.end||((field<u32>(context,8)&16)&&!McxReloadContinuityMode)||(mcx_template(weapon)&&(mcx_m3.stage||mcx_variant(context)!=r.variant))){McxReloadCancel();McxReloadDebug.reason=9;return false;}
 bundle=r.bundle;rate=r.rate;return true;
}
static bool ReloadPlaybackResult(void* context,void* bundle,void* instance,void*& trigger){
 McxReloadReceipt& r=mcx_reload;
 const bool pending=r.actor&&r.accepted&&!r.applied&&r.context==context&&r.bundle==bundle;
 const bool ownerLive=pending&&McxMechanicalOwnerBound(r.actor,r.weapon)&&ReloadReceiptGenerationLive();
 // One proof for this Play return, after any binding checks. Its actual
 // trigger can differ from the requested trigger when native Play reuses it.
 const bool member=RootPlayedMember(context,bundle,instance,trigger);
 if(!pending)return member;
 if(!ownerLive||!member){McxReloadCancel();++McxReloadDebug.denied;McxReloadDebug.reason=8;return member;}
 if(reload_ammo(r.weapon)!=r.ammo||!r.tempoPending||field<u8>(r.ammo,0x40)||field<u32>(r.ammo,0x3c)!=3||field<u32>(r.ammo,0x1c)!=r.originalCommit||field<u32>(r.ammo,0x20)!=r.originalEnd){
  // Play may call native/reentrant code before returning. If it invalidated the
  // mechanical transaction, undo our still-owned instance rate and audio too.
  // Never write back old ammo clocks or overwrite a later animation-rate owner.
  float fallback=r.sourceSeconds/r.nativeSeconds;
  if(field<float>(instance,0x38)==r.rate)*(float*)((u8*)instance+0x38)=fallback;
  McxReloadCancel();r.seconds=r.nativeSeconds;r.rate=fallback;
  ++McxReloadDebug.denied;McxReloadDebug.rateBits=*(u32*)&r.rate;McxReloadDebug.reason=14;return true;
 }
 r.commit=r.start+r.profileCommit;r.end=r.start+r.profileTicks;*(u32*)((u8*)r.ammo+0x1c)=r.commit;*(u32*)((u8*)r.ammo+0x20)=r.end;r.timingApplied=1;r.tempoPending=0;++McxReloadDebug.tempoApplied;McxReloadDebug.commit=r.commit;McxReloadDebug.end=r.end;
 r.instance=instance;r.trigger=trigger;r.applied=1;++McxReloadDebug.plays;McxReloadDebug.instance=(u32)instance;
 WeaponActionSetFades(instance,bundle,trigger,r.fades,r.retimed);
 return true;
}
static bool McxReloadVisual(void* trigger,void* context){
 McxReloadReceipt& r=mcx_reload;
 if(!McxOrdinaryReloadMode||!r.actor||r.context!=context||!trigger||field<void*>(trigger,0)!=engine<void*>(0x941408)||field<u32>(trigger,0x30)!=2||(field<u32>(context,8)&2)==0)return false;
 if(!r.accepted){if(trigger==RootResolveReload(context))r.earlyVisual=1;return false;}
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(actor!=r.actor||weapon!=r.weapon||!McxMechanicalOwnerBound(actor,weapon)||!ReloadReceiptGenerationLive()||reload_ammo(weapon)!=r.ammo||!ac||field<void*>(ac,4)!=context||field<u32>(r.ammo,0x3c)!=3||field<u32>(r.ammo,0x1c)!=r.commit||field<u32>(r.ammo,0x20)!=r.end){McxReloadCancel();return false;}
 // Only the actual mounted native reload trigger can own this bundle.
 if(trigger!=RootResolveReload(context))return false;
 if(r.applied){++McxReloadDebug.duplicates;return true;}
 typedef u32 (__cdecl* Tick)();u32 now=engine<Tick>(0x4c4420)();
 if(now-r.start>8||now-r.start>=r.end-r.start){McxReloadCancel();return false;}
 if(((field<u32>(context,8)&16)&&!McxReloadContinuityMode)||(mcx_template(weapon)&&(mcx_m3.stage||mcx_variant(context)!=r.variant))){McxReloadCancel();return false;}
 typedef void* (__thiscall* Play)(void*,void*,void*,u32,float,float);
 void* instance=engine<Play>(0x7f7a20)(context,trigger,r.bundle,field<u32>(trigger,0x24),-1.0f,r.rate);
 void* actualTrigger=0;ReloadPlaybackResult(context,r.bundle,instance,actualTrigger);return instance!=0;
}

static bool McxDoubleReloadCapability(void* weapon,bool empty,ReloadPathNative& path){
 if(empty||!McxDoubleReloadMode||!weapon||WeaponProfileIndex(weapon)<0||!field<u8>(weapon,0x1cc))return false;
 void* actor=local_actor();void* comp=field<void*>(weapon,0x1a4);void* ctx=comp?field<void*>(comp,4):0;
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||inspect_weapon(actor)!=weapon||!ctx||
    ((field<u32>(ctx,8)&16)&&!McxReloadContinuityMode)||(mcx_template(weapon)&&mcx_m3.stage))return false;
 const u32 variant=mcx_template(weapon)?mcx_variant(ctx):0;
 ReloadProfileCandidate candidates[2]={};u32 reused=0;
 if(!ReloadProfileCandidates(ctx,false,true,variant,candidates,reused))return false;
 path.context=ctx;path.trigger=RootResolveReload(ctx);path.child=0;path.seconds=candidates[0].sourceLength;return path.trigger!=0;
}
// Single receipt seam for ammunition accounting. Fast is transaction intent,
// independent of whether the body is dedicated or reused at accelerated speed.
static bool ReloadAcceptedFast(void* actor,void* weapon,void* ammo,u32& start,u32& commit,u32& end){
 if(!actor||actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(actor)||!weapon||
    inspect_weapon(actor)!=weapon||!field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=ammo||!ammo||field<u32>(ammo,0x3c)!=3)return false;
 McxReloadReceipt& r=mcx_reload;void* actual=0;
 if(r.actor==actor&&r.weapon==weapon&&r.ammo==ammo){
  if(r.empty||!r.fast||!r.accepted||!r.applied||!r.timingApplied||r.profileIndex>=WeaponProfileCount||
     !McxMechanicalOwnerBound(actor,weapon)||WeaponProfileBinding(weapon,r.context)!=(int)r.profileIndex||
     WeaponProfiles[r.profileIndex].generation!=r.generation||field<u32>(ammo,0x1c)!=r.commit||field<u32>(ammo,0x20)!=r.end||
     !RootPlayedMember(r.context,r.bundle,r.instance,actual)||actual!=r.trigger)return false;
  start=r.start;commit=r.commit;end=r.end;return true;
 }
 // Preserve the existing optional native-trigger route for unregistered guns.
 ReloadTicketNative& t=ModernReloadState;void* component=field<void*>(weapon,0x1a4);
 u32 originalTicks=t.end-t.start;
 if(WeaponProfileIndex(weapon)>=0||t.actor!=actor||t.weapon!=weapon||t.ammo!=ammo||t.empty||!t.fast||!t.applied||
    !originalTicks||originalTicks>100000||!t.ticks||t.ticks>100000||t.commit-t.start>originalTicks||
    !ActionOwnerLive(modern_reload_owner,actor,weapon)||!component||field<void*>(component,4)!=t.context||
    !RootPlayedMember(t.context,t.body,t.instance,actual)||actual!=t.bodyTrigger)return false;
 // Bounded to [0,100000] above. Match ModernReload's signed conversion and
 // truncation exactly without introducing the MSVC x86 CRT __dtol3 helper.
 u32 expectedCommit=t.start+(u32)(int)((double)(t.commit-t.start)*t.ticks/originalTicks),expectedEnd=t.start+t.ticks;
 if(field<u32>(ammo,0x1c)!=expectedCommit||field<u32>(ammo,0x20)!=expectedEnd)return false;
 start=t.start;commit=expectedCommit;end=expectedEnd;return true;
}
