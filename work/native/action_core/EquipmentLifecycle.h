#pragma once
// Authored first deployment and one universal display-only holster.
// Per-weapon profiles never select, disable or replace the holster route.
// No template, ammo, capacity, shared animation or synthetic selection writes.

typedef void* (__thiscall* EquipmentPlayFn)(void*,void*,void*,u32,float,float);
#ifndef BF2OE_EQUIPMENT_STARTUP_PATH_FIXTURE
extern "C" __declspec(naked) void* EquipmentOriginalPlay(){
 __asm { push ebp
  mov ebp,esp
  push ecx
  cmp dword ptr [ebp+10h],2328h
  push eax
  mov eax,fs:[30h]
  mov eax,[eax+8]
  lea eax,[eax+3f7a2bh]
  xchg eax,[esp]
  ret
 }
}
#else
extern "C" void* __cdecl EquipmentOriginalPlay(void*,void*,void*,u32,float,float);
#endif
static void* EquipmentNamedBundle(void* context,const char* name){
 void* trigger=RootNamedTrigger(context,name);if(!trigger)return 0;
 u32 b=field<u32>(trigger,8),e=field<u32>(trigger,12);return b&&e-b==4?*(void**)b:0;
}
struct EquipmentLifecycleDebugData {u32 epochs,firstStarts,firstDone,holsterStarts,holsterDone,commits,canceled,fallback,actor,weapon,target,phase,epoch;};
extern "C" EquipmentLifecycleDebugData EquipmentLifecycleDebug={0};
struct EquipmentFirstTrace {u32 sameActivation,otherStartup,finishedOffSelected,inactiveResets;};
extern "C" EquipmentFirstTrace EquipmentFirstDebug={0};
struct EquipmentFirstAdmissionTrace {u32 calls,noContract,started,reason,actor,weapon,context,trackedWeapon,trackedContext,currentContext,trigger,bundle;};
extern "C" EquipmentFirstAdmissionTrace EquipmentFirstAdmissionDebug={0};
struct EquipmentDrawRecord {NativeIdentityCell owner;u32 spent,replacing;void* firstContext;};
struct EquipmentPhase {NativeIdentityCell owner;void *weapon,*context,*trigger,*bundle,*instance;u32 began,done,deadline,oldDeadline,generic,firstTimeoutMs;
 u32 adsExit,adsHeld,adsHolster,adsProgressKind,adsSide;void *adsZoom,*adsPlayer,*adsView;float adsHip,adsFromFov,adsStartPhase;};
struct EquipmentLifecycleState {NativeIdentityCell actorOwner,targetOwner,kitOwner;void *actor,*kit;u32 epoch,replaying,holsterRejected,kitSeen,receivePending,firstAllowed;EquipmentDrawRecord records[64];EquipmentPhase first,holster;void *target;u32 slot;};
static EquipmentLifecycleState equipment_lifecycle;
// Inventory transactions must finish native selection synchronously. Bind this
// exception to a retained actor identity and lexical scope, not to replaying:
// lifecycle resets and reentrant input maintenance must not leak or erase it.
struct EquipmentSynchronousSelection;
static EquipmentSynchronousSelection* equipment_synchronous_selection=0;
struct EquipmentSynchronousSelection {
 NativeIdentityCell owner;EquipmentSynchronousSelection* previous;
 EquipmentSynchronousSelection(void* actor){
  owner=NativeIdentityCell();NativeIdentityCapture(owner,actor);
  previous=equipment_synchronous_selection;equipment_synchronous_selection=this;
 }
 bool live(void* actor)const{return NativeIdentityLive(owner,actor);}
 ~EquipmentSynchronousSelection(){equipment_synchronous_selection=previous;NativeIdentityClear(owner);}
};
static bool EquipmentSelectingSynchronously(void* actor){
 for(EquipmentSynchronousSelection* p=equipment_synchronous_selection;p;p=p->previous)
  if(NativeIdentityLive(p->owner,actor))return true;
 return false;
}
// One synchronous native receive transaction. Ownership is moved, not copied:
// the previous state remains recoverable until the native accepted receipt.
struct EquipmentReceiveState {NativeIdentityCell kitOwner;void *actor,*kit;u32 token,applied,accepted,allowed;EquipmentLifecycleState previous;GenericHolsterState previousGeneric;};
static EquipmentReceiveState equipment_receive;
static u32 equipment_receive_serial;
static void EquipmentReleaseSnapshot(EquipmentLifecycleState& s){
 NativeIdentityClear(s.actorOwner);NativeIdentityClear(s.kitOwner);NativeIdentityClear(s.targetOwner);NativeIdentityClear(s.first.owner);NativeIdentityClear(s.holster.owner);
 for(u32 i=0;i<64;i++)NativeIdentityClear(s.records[i].owner);s=EquipmentLifecycleState();
}
static void EquipmentDiscardReceipt(){
 EquipmentReleaseSnapshot(equipment_receive.previous);ActionBareClear(equipment_receive.previousGeneric.owner);equipment_receive.previousGeneric=GenericHolsterState();
 NativeIdentityClear(equipment_receive.kitOwner);equipment_receive.actor=equipment_receive.kit=0;equipment_receive.token=equipment_receive.applied=equipment_receive.accepted=0;
}
static void EquipmentReleasePhase(EquipmentPhase& p){if(p.generic)GenericHolsterCancel();p.generic=0;NativeIdentityClear(p.owner);p.weapon=p.context=p.trigger=p.bundle=p.instance=0;p.done=p.adsExit=p.adsHeld=p.adsHolster=p.adsProgressKind=p.adsSide=0;p.adsZoom=p.adsPlayer=p.adsView=0;p.adsHip=p.adsFromFov=p.adsStartPhase=0;}
static void EquipmentCancelOwned(EquipmentPhase& p);
static void EquipmentClearPending(){EquipmentCancelOwned(equipment_lifecycle.holster);EquipmentReleasePhase(equipment_lifecycle.holster);NativeIdentityClear(equipment_lifecycle.targetOwner);equipment_lifecycle.target=0;EquipmentLifecycleDebug.phase=0;}
// First draw is scoped to an observed actor/Kit acquisition, never a template
// name or a newly selected weapon. A disabled epoch is not re-armed by toggles.
static void EquipmentClearEpoch(){
 EquipmentClearPending();GenericHolsterClear();EquipmentReleasePhase(equipment_lifecycle.first);
 for(u32 i=0;i<64;i++){NativeIdentityClear(equipment_lifecycle.records[i].owner);equipment_lifecycle.records[i].spent=equipment_lifecycle.records[i].replacing=0;equipment_lifecycle.records[i].firstContext=0;}
 NativeIdentityClear(equipment_lifecycle.kitOwner);equipment_lifecycle.kit=0;
 equipment_lifecycle.holsterRejected=equipment_lifecycle.kitSeen=equipment_lifecycle.receivePending=equipment_lifecycle.firstAllowed=0;
}
static void EquipmentClear(){EquipmentDiscardReceipt();EquipmentClearEpoch();NativeIdentityClear(equipment_lifecycle.actorOwner);equipment_lifecycle.actor=0;}
static bool EquipmentBindKit(void* kit){
 NativeIdentityClear(equipment_lifecycle.kitOwner);equipment_lifecycle.kit=kit;
 equipment_lifecycle.kitSeen=kit?1u:0u;
 return !kit||NativeIdentityCapture(equipment_lifecycle.kitOwner,kit);
}
static void EquipmentBeginEpoch(void* kit,bool pickup){
 EquipmentClearEpoch();bool identity=EquipmentBindKit(kit);
 equipment_lifecycle.firstAllowed=identity&&RuntimeConfig.equipmentLifecycle&&(!pickup||RuntimeConfig.firstDeployTriggerMode==1);
 ++equipment_lifecycle.epoch;++EquipmentLifecycleDebug.epochs;EquipmentLifecycleDebug.epoch=equipment_lifecycle.epoch;
}
static bool EquipmentPrepare(void* actor){
 if(!actor||actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(actor)){EquipmentClear();return false;}
 if(!NativeIdentityLive(equipment_lifecycle.actorOwner,actor)){
  EquipmentClear();if(!NativeIdentityCapture(equipment_lifecycle.actorOwner,actor))return false;equipment_lifecycle.actor=actor;
  EquipmentBeginEpoch(field<void*>(actor,0x1f0),false);
 }
 EquipmentLifecycleDebug.actor=(u32)actor;EquipmentLifecycleDebug.epoch=equipment_lifecycle.epoch;
 if(!RuntimeConfig.equipmentLifecycle){
  // Keep actor/Kit identity and spent receipts while the feature is disabled.
  // Re-enabling is not another spawn or Kit acquisition.
  EquipmentClearPending();GenericHolsterClear();EquipmentReleasePhase(equipment_lifecycle.first);equipment_lifecycle.firstAllowed=0;
  for(u32 i=0;i<64;i++)equipment_lifecycle.records[i].replacing=0;
  return false;
 }
 return NativeIdentityLive(equipment_lifecycle.actorOwner,actor);
}
// Existing resident 5A9A40 receive wrapper calls this BEFORE native drop/carry
// and its initial weapon selection. Native 5A9A46 drops actor+1F0; 5A9A6A
// stages incoming Kit at +1F4; selection precedes the accepted +1F0 write at
// 5A9B77. Merely entering the wrapper is not successful acquisition.
#ifndef BF2OE_EQUIPMENT_STARTUP_PATH_FIXTURE
static u32 EquipmentKitReceiveBegin(void* actor,void* kit){
 if(!actor||actor!=local_actor()||!kit||field<void*>(kit,0)!=engine<void*>(0x8e5fb0)||!LocalInfantryAccess::aliveAndControlled(actor))return 0;
 bool sameActor=NativeIdentityLive(equipment_lifecycle.actorOwner,actor);void* outgoing=field<void*>(actor,0x1f0);
 EquipmentPrepare(actor);if(!NativeIdentityLive(equipment_lifecycle.actorOwner,actor)||equipment_receive.token)return 0;
 if(outgoing==kit&&NativeIdentityLive(equipment_lifecycle.kitOwner,kit))return 0;
 if(!NativeIdentityCapture(equipment_receive.kitOwner,kit))return 0;
 equipment_receive.actor=actor;equipment_receive.kit=kit;
 bool pickup=outgoing!=0||(sameActor&&equipment_lifecycle.kitSeen);
 equipment_receive.allowed=RuntimeConfig.equipmentLifecycle&&(!pickup||RuntimeConfig.firstDeployTriggerMode==1);
 if(!++equipment_receive_serial)++equipment_receive_serial;equipment_receive.token=equipment_receive_serial;return equipment_receive.token;
}
static bool EquipmentApplyReceipt(){
 EquipmentReceiveState& r=equipment_receive;
 if(!r.token)return false;if(r.applied)return true;
 if(!NativeIdentityLive(equipment_lifecycle.actorOwner,r.actor)||!NativeIdentityLive(r.kitOwner,r.kit)||
  (field<void*>(r.actor,0x1f4)!=r.kit&&field<void*>(r.actor,0x1f0)!=r.kit))return false;
 // Retain old spent/phase receipts until receive returns. Failed or abandoned
 // receives can restore them; neither a duplicate callback nor a tick resets them.
 r.previous=equipment_lifecycle;r.previousGeneric=generic_holster;
 equipment_lifecycle=EquipmentLifecycleState();generic_holster=GenericHolsterState();
 equipment_lifecycle.epoch=r.previous.epoch;equipment_lifecycle.actor=r.actor;
 if(!NativeIdentityCapture(equipment_lifecycle.actorOwner,r.actor)){
  equipment_lifecycle=r.previous;r.previous=EquipmentLifecycleState();generic_holster=r.previousGeneric;r.previousGeneric=GenericHolsterState();return false;
 }
 EquipmentBeginEpoch(r.kit,true);equipment_lifecycle.firstAllowed=equipment_lifecycle.kitOwner.proxy&&r.allowed&&RuntimeConfig.equipmentLifecycle;
 equipment_lifecycle.receivePending=1;r.applied=1;return true;
}
static void EquipmentKitReceiveEnd(void* actor,void* kit,u32 token,u32 result){
 EquipmentReceiveState& r=equipment_receive;if(!token||r.token!=token||r.actor!=actor||r.kit!=kit)return;
 bool committed=result&&r.accepted&&r.applied&&NativeIdentityLive(r.kitOwner,kit)&&field<void*>(actor,0x1f0)==kit;
 if(!committed&&r.applied){
  EquipmentCancelOwned(equipment_lifecycle.first);EquipmentClearEpoch();NativeIdentityClear(equipment_lifecycle.actorOwner);
  equipment_lifecycle=r.previous;r.previous=EquipmentLifecycleState();generic_holster=r.previousGeneric;r.previousGeneric=GenericHolsterState();
  // Keep previous spent receipts, but never reinterpret an unconfirmed kit
  // change as another birth or play its first draw through the old epoch.
  if(field<void*>(actor,0x1f0)!=equipment_lifecycle.kit)equipment_lifecycle.firstAllowed=0;
  EquipmentLifecycleDebug.epoch=equipment_lifecycle.epoch;GenericHolsterDebug.stage=generic_holster.stage;
 }
 EquipmentDiscardReceipt();
 if(!RuntimeConfig.equipmentLifecycle)EquipmentPrepare(actor);
}
extern "C" void __cdecl EquipmentKitAccepted(void* actor,void* kit){
 if(actor!=local_actor())return;
 AimModeMemoryClear();McxM3Prepare(0);
 if(!actor||!kit||field<void*>(actor,0x1f0)!=kit||field<void*>(kit,0)!=engine<void*>(0x8e5fb0))return;
 EquipmentPrepare(actor);if(!NativeIdentityLive(equipment_lifecycle.actorOwner,actor))return;
 if(equipment_receive.token&&equipment_receive.actor==actor&&equipment_receive.kit==kit){
  if(EquipmentApplyReceipt()){equipment_receive.accepted=1;equipment_lifecycle.receivePending=0;}return;
 }
 if(NativeIdentityLive(equipment_lifecycle.kitOwner,kit)){equipment_lifecycle.receivePending=0;return;}
 // Initial birth startup can precede local-player binding at the entry hook.
 // Adopt its first accepted Kit without erasing a draw that already started.
 if(!equipment_lifecycle.kitSeen){EquipmentClearPending();GenericHolsterClear();if(!EquipmentBindKit(kit))equipment_lifecycle.firstAllowed=0;return;}
 // An observed accepted replacement is a pickup epoch, never a new birth.
 EquipmentBeginEpoch(kit,true);
}
#else
static bool EquipmentApplyReceipt(){return false;}
#endif
static EquipmentDrawRecord* EquipmentRecord(void* weapon){
 u32 empty=64;
 for(u32 i=0;i<64;i++){
  EquipmentDrawRecord& r=equipment_lifecycle.records[i];
  if(r.owner.proxy&&!NativeIdentityLive(r.owner,r.owner.object)){NativeIdentityClear(r.owner);r.spent=r.replacing=0;r.firstContext=0;}
  if(NativeIdentityLive(r.owner,weapon))return &r;
  if(!r.owner.proxy&&empty==64)empty=i;
 }
 if(empty==64)return 0;EquipmentDrawRecord& r=equipment_lifecycle.records[empty];if(!NativeIdentityCapture(r.owner,weapon))return 0;r.spent=r.replacing=0;r.firstContext=0;return &r;
}
static void* EquipmentContext(void* weapon){
 if(!weapon||!field<u8>(weapon,0x1cc))return 0;void* comp=field<void*>(weapon,0x1a4);
 return comp&&field<void*>(comp,0)==engine<void*>(0x8f6ca0)?field<void*>(comp,4):0;
}
struct EquipmentOptionalTrace {u32 calls,reason,context,trigger,vtable,bundle;};
extern "C" EquipmentOptionalTrace EquipmentOptionalDebug={0};
static void* EquipmentOptional(void* context,const char* name,void*& bundle){
 ++EquipmentOptionalDebug.calls;EquipmentOptionalDebug.context=(u32)context;
 if(!name)return 0;
 void* trigger=RootNamedTrigger(context,name);bundle=0;
 EquipmentOptionalDebug.trigger=(u32)trigger;EquipmentOptionalDebug.bundle=0;EquipmentOptionalDebug.vtable=trigger?(u32)field<void*>(trigger,0):0;EquipmentOptionalDebug.reason=1;
 if(!trigger)return 0;
 // B420 base Trigger constructor 7FFA00 writes 941C60. RandomTrigger
 // constructor 7FB9D0 replaces it with 9415C0; optional actions are plain Trigger.
 EquipmentOptionalDebug.reason=2;if(field<void*>(trigger,0)!=engine<void*>(0x941c60))return 0;
 EquipmentOptionalDebug.reason=3;if(field<u32>(trigger,0x18)!=field<u32>(trigger,0x1c))return 0;
 u32 b=field<u32>(trigger,8),e=field<u32>(trigger,12);EquipmentOptionalDebug.reason=4;if(!b||e-b!=4)return 0;bundle=*(void**)b;EquipmentOptionalDebug.bundle=(u32)bundle;
 EquipmentOptionalDebug.reason=5;if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||!RootSingleAnimation(bundle))return 0;
 float length=field<float>(bundle,0x1c),fade=field<float>(bundle,0x24);
 EquipmentOptionalDebug.reason=6;if(!(length>=.1f&&length<=5&&fade>=0&&fade<length))return 0;
 EquipmentOptionalDebug.reason=0;return trigger;
}
static bool EquipmentPhaseLive(EquipmentPhase& p){
 return NativeIdentityLive(equipment_lifecycle.actorOwner,equipment_lifecycle.actor)&&p.weapon&&NativeIdentityLive(p.owner,p.weapon)&&
  inspect_weapon(equipment_lifecycle.actor)==p.weapon&&(p.generic?GenericHolsterEquipmentContext(p.weapon):EquipmentContext(p.weapon))==p.context;
}
// Birth initialization may temporarily report another selected inventory item.
// First draw ownership follows the active native weapon/context and proxy cells,
// not the transient selector. Holster ownership keeps the stricter selector test.
// Preserve the accepted U19 birth-context handover; actor and weapon identity
// are independently retained, including object ID, before using the old list.
static bool EquipmentFirstOwned(EquipmentPhase& p){
 return NativeIdentityLive(equipment_lifecycle.actorOwner,equipment_lifecycle.actor)&&p.weapon&&NativeIdentityLive(p.owner,p.weapon)&&field<u8>(p.weapon,0x1cc)&&p.context&&EquipmentContext(p.weapon);
}
static bool EquipmentAcceptedFirstInstance(void* context,void* instance){
 EquipmentPhase& first=equipment_lifecycle.first;
 return instance&&first.context==context&&first.instance==instance&&EquipmentFirstOwned(first)&&
  field<void*>(instance,8)==first.bundle&&field<void*>(instance,0xc)==first.trigger;
}
static void* EquipmentFindInstance(EquipmentPhase& p){
 if(p.generic)return 0;
 void* head=field<void*>(p.context,0x60);u32 count=field<u32>(p.context,0x64);if(!head||count>256)return 0;
 void* node=field<void*>(head,0);
 for(u32 i=0;i<count;i++){if(!node||node==head)return 0;void* inst=field<void*>(node,8);node=field<void*>(node,0);
  if(inst==p.instance&&field<void*>(inst,8)==p.bundle&&field<void*>(inst,0xc)==p.trigger)return inst;
 }return 0;
}
static void EquipmentCancelOwned(EquipmentPhase& p){
 if(p.generic){GenericHolsterCancel();return;}
 if(!p.weapon||!EquipmentPhaseLive(p))return;void* inst=EquipmentFindInstance(p);
 if(inst){*((u8*)inst+0x34)=0;*((float*)((u8*)inst+0x28))=0;}
}
static bool EquipmentPlay(EquipmentPhase& p,void* weapon,void* context,void* trigger,void* bundle,float rate,bool retimed){
 NativeIdentityCell owner={0};if(!NativeIdentityCapture(owner,weapon))return false;
 // Native central Play creates the actual instance and schedules its own fade.
 void* inst=((EquipmentPlayFn)EquipmentOriginalPlay)(context,trigger,bundle,10000,-1.0f,rate);
 if(!inst||field<void*>(inst,8)!=bundle||field<void*>(inst,0xc)!=trigger){NativeIdentityClear(owner);return false;}
 if(retimed&&field<float>(inst,0x38)!=rate)*(float*)((u8*)inst+0x38)=rate;
 EquipmentReleasePhase(p);p.weapon=weapon;p.owner=owner;p.context=context;p.trigger=trigger;p.bundle=bundle;p.instance=inst;p.began=clock_ms();p.done=0;
 return true;
}
#ifndef BF2OE_EQUIPMENT_STARTUP_PATH_FIXTURE
static bool EquipmentClaimNativeFirstDraw(void* actor,void* weapon){
 if(!equipment_lifecycle.firstAllowed||equipment_lifecycle.actor!=actor||
    !NativeIdentityLive(equipment_lifecycle.actorOwner,actor))return false;
 auto* record=EquipmentRecord(weapon);
 if(!record||record->spent)return false;
 // A normal native Play already started. Record its first cue without
 // setting replacing, changing animation priority or writing a deadline.
 record->spent=1;
 return true;
}
#include "EquipmentDeploySound.h"
#endif
static bool EquipmentStartup(void* context){
 if(!RuntimeConfig.equipmentLifecycle)return false;
 void* actor=local_actor();if(!actor)return false;void* weapon=inspect_weapon(actor);
 if(EquipmentContext(weapon)!=context)return false;
 if(!EquipmentPrepare(actor))return false;EquipmentApplyReceipt();
 if(equipment_lifecycle.holster.weapon)return false;
 ++EquipmentFirstAdmissionDebug.calls;EquipmentFirstAdmissionDebug.actor=(u32)actor;EquipmentFirstAdmissionDebug.weapon=(u32)weapon;EquipmentFirstAdmissionDebug.context=(u32)context;
 EquipmentFirstAdmissionDebug.trackedWeapon=(u32)equipment_lifecycle.first.weapon;EquipmentFirstAdmissionDebug.trackedContext=(u32)equipment_lifecycle.first.context;EquipmentFirstAdmissionDebug.currentContext=(u32)EquipmentContext(weapon);
 // A non-opted-in context must never retire an existing first-person phase.
 void* bundle=0;const char* triggerName=McxProfileTriggerName(context,WeaponProfile::FirstDeploy,"startup");
 auto playback=WeaponProfilePlayback(context,WeaponProfile::FirstDeploy);
 if(WeaponProfileIndex(weapon)<0){
  u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);
  triggerName=name?AmmoProfile::LookupAuthoredFirstDeploy(name,length,&playback):0;
 }
 void* trigger=EquipmentOptional(context,triggerName,bundle);
 const int index=WeaponProfileContextIndex(context);
 const auto* profile=index<0?0:&WeaponProfiles[index].profile;
 const bool implicitFirst=profile&&profile->actions[WeaponProfile::FirstDeploy].mode==WeaponProfile::Base;
 void* alternateBundle=0;void* alternate=0;
 if(profile&&profile->actions[WeaponProfile::FirstDeploy].mode!=WeaponProfile::Off){
  const char* name=WeaponProfile::SelectAlternate(*profile,WeaponProfile::FirstDeploy,0);
  if(name)alternate=EquipmentOptional(context,name,alternateBundle);
 }
 EquipmentFirstAdmissionDebug.trigger=(u32)trigger;EquipmentFirstAdmissionDebug.bundle=(u32)bundle;
 if(!trigger&&!alternate){++EquipmentFirstAdmissionDebug.noContract;EquipmentFirstAdmissionDebug.reason=1;return false;}
 if(!EquipmentPrepare(actor))return false;
 if(!equipment_lifecycle.firstAllowed){EquipmentFirstAdmissionDebug.reason=6;return false;}
 EquipmentDrawRecord* record=EquipmentRecord(weapon);if(!record)return false;
 if(equipment_lifecycle.first.weapon){if(EquipmentFirstOwned(equipment_lifecycle.first)){if(equipment_lifecycle.first.context==context){++EquipmentFirstDebug.sameActivation;EquipmentFirstAdmissionDebug.reason=2;return true;}++EquipmentFirstDebug.otherStartup;return false;}EquipmentReleasePhase(equipment_lifecycle.first);}
 if(record->spent){EquipmentFirstAdmissionDebug.reason=3;if(record->replacing)++EquipmentFirstDebug.sameActivation;return record->replacing&&record->firstContext==context;}
 // Draw once for the accepted first-draw episode, after the spent and
 // ownership checks. An omitted first-draw action keeps startup's Bundle.
 if(alternate&&(!trigger||implicitFirst||WeaponProfileChooseAction(trigger,alternate)==alternate)){trigger=alternate;bundle=alternateBundle;}
 EquipmentFirstAdmissionDebug.trigger=(u32)trigger;EquipmentFirstAdmissionDebug.bundle=(u32)bundle;
 float rate=1.0f;
 const bool retimed=WeaponActionSetRateForLength(bundle,playback.seconds,rate);
 if(!EquipmentPlay(equipment_lifecycle.first,weapon,context,trigger,bundle,rate,retimed)){++EquipmentLifecycleDebug.fallback;EquipmentFirstAdmissionDebug.reason=4;return false;}
 // Once a real first instance is created, this weapon/kit epoch has used its
 // first draw, including an interrupted draw. Failed allocation remains retryable.
 record->spent=1;record->firstContext=context;++EquipmentFirstAdmissionDebug.started;EquipmentFirstAdmissionDebug.reason=5;
 record->replacing=1;EquipmentPhase& p=equipment_lifecycle.first;p.oldDeadline=field<u32>(weapon,0x1d0);
 const float seconds=retimed?playback.seconds:field<float>(bundle,0x1c);
 p.firstTimeoutMs=seconds>5.0f?(u32)(int)(seconds*1000.0f+.999f)+1000:6000;
 typedef u32 (__cdecl* Tick)();u32 now=engine<Tick>(0x4c4420)();u32 duration=(u32)(int)(seconds*30.0f+.999f);
 p.deadline=now+duration;if((int)(p.oldDeadline-p.deadline)>0)p.deadline=p.oldDeadline;
 *(u32*)((u8*)weapon+0x1d0)=p.deadline;++EquipmentLifecycleDebug.firstStarts;EquipmentLifecycleDebug.phase=1;EquipmentLifecycleDebug.weapon=(u32)weapon;
 WeaponActionSetFades(p.instance,bundle,trigger,playback.fades,retimed);
#ifndef BF2OE_EQUIPMENT_STARTUP_PATH_FIXTURE
 EquipmentDeploySoundAccepted(context,trigger,bundle,p.instance,2);
#endif
 return true;
}
#ifndef BF2OE_EQUIPMENT_STARTUP_PATH_FIXTURE
static bool EquipmentTargetMember(void* iface,void* target,u32 slot){
 // Structural membership only. Native can-use is called exactly once by the
 // original switch routine, never speculatively before presentation playback.
 if(slot==0||slot>=128)return false;
 u32 begin=field<u32>(iface,0xa0),end=field<u32>(iface,0xa4);
 return begin&&end>=begin&&end-begin<=1024&&slot<(end-begin)/4&&((void**)begin)[slot]==target;
}
// B420 registers HudItemSelect+0x0C directly as ItemSelectActive. The
// selector method also refreshes preview timers and row alpha, which this
// display-only correction does not own.
static void EquipmentRefreshStaleSelector(void* actor,void* target,const NativeIdentityCell& owner,u32 previousSlot,u32 slot){
 if(!actor||!target||!previousSlot||previousSlot>=128||previousSlot==slot||actor!=local_actor()||
    !LocalInfantryAccess::aliveAndControlled(actor)||!NativeIdentityLive(equipment_lifecycle.actorOwner,actor)||
    !NativeIdentityLive(owner,target)||field<void*>(actor,0x28)||field<void*>(actor,0x1f4)||
    field<u32>(actor,0x1e0)!=slot||!field<u8>(target,0x1cc)||
    !EquipmentTargetMember((u8*)actor+0x15c,target,slot))return;
 void* hud=*engine<void**>(0xa10890);
 if(!hud||field<void*>(hud,0)!=engine<void*>(0x926130))return;
 void* selector=field<void*>(hud,0x148);
 if(!selector||field<void*>(selector,0)!=engine<void*>(0x933748))return;
 const u32 count=field<u32>(selector,0x14),selected=field<u32>(selector,0xc);
 if(!count||count>10||selected>=count||
    field<u32>(selector,0x34+selected*0x14)!=previousSlot||
    !field<u8>(selector,0x38+selected*0x14))return;
 u32 row=count;
 for(u32 i=0;i<count;++i){
  const u32 item=field<u32>(selector,0x34+i*0x14);
  if(item==previousSlot&&i!=selected)return;
  if(item!=slot)continue;
  if(row!=count||!field<u8>(selector,0x38+i*0x14))return;
  row=i;
 }
 if(row!=count)*(u32*)((u8*)selector+0xc)=row;
}
#include "EquipmentAdsExit.h"
// The hook decides only whether it owns a deferred holster. Native switching
// stays at the original call boundary, with its original register/stack inputs.
struct EquipmentSwitchTrace {volatile u32 calls,deferred,passthrough,reason,iface,target,slot,selector;};
extern "C" EquipmentSwitchTrace EquipmentSwitchDebug={0};
static bool EquipmentSwitchDefer(void* iface,void* target,u32 slot,u32 selector){
 ++EquipmentSwitchDebug.calls;EquipmentSwitchDebug.iface=(u32)iface;EquipmentSwitchDebug.target=(u32)target;EquipmentSwitchDebug.slot=slot;EquipmentSwitchDebug.selector=selector;EquipmentSwitchDebug.reason=1;
 void* actor=(u8*)iface-0x15c;
 if(!GenericHolsterEnabled()||selector!=0||equipment_lifecycle.replaying||EquipmentSelectingSynchronously(actor)||actor!=local_actor()||field<void*>(iface,0)!=engine<void*>(0x8e7ea0)||field<void*>(actor,0x1f4))return false;
 void* current=inspect_weapon(actor);EquipmentSwitchDebug.reason=2;
 if(!current||!target)return false;
 if(current==target){if(equipment_lifecycle.holster.weapon){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;}return false;}
 bool quick=quick_equip_valid()&&!quick_equip.animationUsed;
 bool arrival=quick&&quick_equip.actor==actor&&quick_equip.weapon==target&&current!=target&&!quick_equip.delayUsed;
 if(quick&&!arrival)return false;
 // Quick entry/return is already classified and waits for native selection ack.
 // An active strike/throw still owns its mechanical operation.
 if(quick_attack_valid()&&!(arrival&&quick_equip.returning&&quick_attack.launched&&field<u32>(quick_attack.fire,0x120)==0&&!engine<BusyMethod>(0x5e0510)(current,quick_attack.fire,false)))return false;
 void* context=GenericHolsterEquipmentContext(current);if(!context)return false;
 const int adsNeed=EquipmentAdsNeedsExit(actor,current,context);
 if(adsNeed<0){if(equipment_lifecycle.holster.weapon)EquipmentClearPending();return false;}
 // Delay only a verified local display. Missing admission stays native; an
 // old authored trigger or profile slot cannot bypass these safety checks.
 if(!equipment_lifecycle.holster.weapon){
  if(equipment_lifecycle.holsterRejected){EquipmentSwitchDebug.reason=8;return false;}
  EquipmentSwitchDebug.reason=3;
  // The verified hand-equipment layout may have no fire component (tools).
  // Real fire/strike/throw remains native. Deploy/reload keep their existing
  // instances and timing underneath the current-pose display-only motion.
  if(!GenericHolsterFireIdle(current))return false;
  if(!adsNeed&&!GenericHolsterAdmit(actor,current,context))return false;
 }
 EquipmentSwitchDebug.reason=4;if(!EquipmentPrepare(actor))return false;
 if(equipment_lifecycle.holster.weapon){
  if(!EquipmentPhaseLive(equipment_lifecycle.holster)){EquipmentClearPending();return false;}
  if(equipment_lifecycle.holster.adsExit&&!GenericHolsterFireIdle(current)){EquipmentClearPending();return false;}
  if(!EquipmentTargetMember(iface,target,slot)){EquipmentClearPending();return false;}
  if(target!=equipment_lifecycle.target){NativeIdentityCell owner={0};if(!NativeIdentityCapture(owner,target)){EquipmentClearPending();++EquipmentLifecycleDebug.fallback;return false;}NativeIdentityClear(equipment_lifecycle.targetOwner);equipment_lifecycle.targetOwner=owner;equipment_lifecycle.target=target;equipment_lifecycle.slot=slot;EquipmentLifecycleDebug.target=(u32)target;}
  EquipmentSwitchDebug.reason=0;++EquipmentSwitchDebug.deferred;return true;
 }
 EquipmentSwitchDebug.reason=6;if(!EquipmentTargetMember(iface,target,slot))return false;
 NativeIdentityCell owner={0};
 if(!NativeIdentityCapture(owner,target)){++EquipmentLifecycleDebug.fallback;return false;}
 const bool ads=adsNeed!=0;
 NativeIdentityCell source={0};if(!NativeIdentityCapture(source,current)||(!ads&&!GenericHolsterBegin(actor,current,context))){NativeIdentityClear(source);NativeIdentityClear(owner);++EquipmentLifecycleDebug.fallback;return false;}
 EquipmentPhase& phase=equipment_lifecycle.holster;EquipmentReleasePhase(phase);phase.owner=source;phase.weapon=current;phase.context=context;phase.trigger=phase.bundle=phase.instance=0;phase.generic=1;phase.began=clock_ms();phase.done=0;
 equipment_lifecycle.target=target;equipment_lifecycle.targetOwner=owner;equipment_lifecycle.slot=slot;
 if(ads&&!EquipmentAdsBegin(phase)){EquipmentClearPending();++EquipmentLifecycleDebug.fallback;return false;}
 ++EquipmentLifecycleDebug.holsterStarts;EquipmentLifecycleDebug.phase=2;EquipmentLifecycleDebug.target=(u32)target;EquipmentSwitchDebug.reason=0;++EquipmentSwitchDebug.deferred;return true;
}
// Compatibility test entry. The real hook below does not call native from C++.
extern "C" bool __cdecl EquipmentSwitchGate(void* iface,void* target,u32 slot,u32 selector){
 if(EquipmentSwitchDefer(iface,target,slot,selector))return false;
 typedef bool (__thiscall* Switch)(void*,u32);return method<Switch>(iface,0x48)(iface,slot);
}
extern "C" bool __fastcall EquipmentFinished(void* inst,void*){
 typedef bool (__thiscall* Finished)(void*);bool done=engine<Finished>(0x7fdff0)(inst);
 if(!RuntimeConfig.equipmentLifecycle||!done)return done;
 EquipmentPhase& p=equipment_lifecycle.first;
 if(p.instance!=inst||!p.weapon||field<void*>(inst,8)!=p.bundle||field<void*>(inst,0xc)!=p.trigger||!EquipmentFirstOwned(p))return done;
 float t=field<float>(inst,0x10),length=field<float>(p.bundle,0x1c),fade=field<float>(p.bundle,0x24);
 // Inactive/canceled instances also return Finished; they do not consume draw.
 if(field<u8>(inst,0x34)&&t>=0&&t<=length+1&&t>length-fade&&!p.done){p.done=1;if(inspect_weapon(equipment_lifecycle.actor)!=p.weapon)++EquipmentFirstDebug.finishedOffSelected;EquipmentDrawRecord* r=EquipmentRecord(p.weapon);if(r)r->spent=1;++EquipmentLifecycleDebug.firstDone;}
 return done;
}
struct EquipmentCommitTrace {u32 attempts,rejected,actor,target,slot,busyBefore,slotBefore,busyAfter,slotAfter,currentAfter,lost,timeout;};
extern "C" EquipmentCommitTrace EquipmentCommitDebug={0};
extern "C" void __cdecl EquipmentMaintain(void* packet){
 EquipmentDeploySoundTick();
 if(EquipmentSelectingSynchronously(local_actor()))return;
 if(!EquipmentPrepare(local_actor()))return;
 if(generic_holster.stage&&!GenericHolsterLive())GenericHolsterClear();
 // Only actual deactivation releases the initial activation's replacement guard.
 for(u32 i=0;i<64;i++){EquipmentDrawRecord& r=equipment_lifecycle.records[i];if(!r.replacing||!r.owner.proxy)continue;void* w=r.owner.object;if(w&&NativeIdentityLive(r.owner,w)&&!field<u8>(w,0x1cc)){r.replacing=0;++EquipmentFirstDebug.inactiveResets;}}
 EquipmentPhase& f=equipment_lifecycle.first;
 if(f.weapon){
  if(!EquipmentFirstOwned(f)){EquipmentReleasePhase(f);++EquipmentLifecycleDebug.canceled;}
  else if((EquipmentFindInstance(f)&&EquipmentFinished(f.instance,0),f.done)){EquipmentReleasePhase(f);EquipmentLifecycleDebug.phase=0;}
  else if(!EquipmentFindInstance(f)||clock_ms()-f.began>f.firstTimeoutMs){EquipmentReleasePhase(f);++EquipmentLifecycleDebug.canceled;}
 }
 EquipmentPhase& h=equipment_lifecycle.holster;if(!h.weapon)return;
 if(!EquipmentPhaseLive(h)||!NativeIdentityLive(equipment_lifecycle.targetOwner,equipment_lifecycle.target)){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
 if(!EquipmentTargetMember((u8*)equipment_lifecycle.actor+0x15c,equipment_lifecycle.target,equipment_lifecycle.slot)){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
 if(h.adsExit){
  if(!GenericHolsterFireIdle(h.weapon)){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
  if(!EquipmentAdsInput(h,packet)){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
  if(h.adsExit==1){
   // Reuse the existing phase watchdog only to CANCEL an abandoned/stalled
   // exit. Elapsed wall time never grants completion or commits a selection.
   if(clock_ms()-h.began>6000){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
   const int ready=EquipmentAdsPoll(h);if(ready<0){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
   // Begin the same current-pose display holster halfway through the accepted
   // exit. Its own presentation clock is unchanged and is never restarted by
   // later slot requests. Completion cannot bypass the original ADS safe gate.
   if(!h.adsHolster&&(ready||EquipmentAdsHalfReady(h)))h.adsHolster=GenericHolsterBegin(equipment_lifecycle.actor,h.weapon,h.context,h.adsSide!=0)?1u:2u;
   if(!ready)return;
   h.adsExit=2;h.began=clock_ms();
    if(h.adsHolster==2)h.done=1; // Presentation admission failed after the ADS exit started.
  }else{
   const int ready=EquipmentAdsPoll(h);
   // An accepted reverse clip can appear after the first HIP observation.
   // Keep the same holster and deadline until that clip reaches its endpoint.
   if(ready<0||(!ready&&clock_ms()-h.began>6000)){EquipmentClearPending();++EquipmentLifecycleDebug.canceled;return;}
   if(!ready)return;
  }
 }
 bool lost=GenericHolsterLost(),timeout=clock_ms()-h.began>6000;
 if(GenericHolsterReady())h.done=1;
 if(h.done&&packet&&other_selection(packet,equipment_lifecycle.slot+13))return;
 if(h.done||lost||timeout){
  void* actor=equipment_lifecycle.actor;void* target=equipment_lifecycle.target;
  const bool refreshSelector=h.done&&!lost&&!timeout&&
   (quick_equip.actor!=actor||quick_equip.weapon!=target);
  if(h.done)++EquipmentLifecycleDebug.holsterDone;else ++EquipmentLifecycleDebug.fallback;
  // Release presentation ownership before native re-entry; retain target
  // until return. A rejected asynchronous commit disables this epoch's delay.
  NativeIdentityCell retained=equipment_lifecycle.targetOwner;equipment_lifecycle.targetOwner.object=equipment_lifecycle.targetOwner.proxy=0;equipment_lifecycle.targetOwner.id=0;
  u32 slot=equipment_lifecycle.slot;EquipmentClearPending();
  ++EquipmentCommitDebug.attempts;EquipmentCommitDebug.actor=(u32)actor;EquipmentCommitDebug.target=(u32)target;EquipmentCommitDebug.slot=slot;
  const u32 previousSlot=field<u32>(actor,0x1e0);
  EquipmentCommitDebug.busyBefore=field<u32>(actor,0x254);EquipmentCommitDebug.slotBefore=previousSlot;EquipmentCommitDebug.lost=lost;EquipmentCommitDebug.timeout=timeout;
  equipment_lifecycle.replaying=1;typedef void (__thiscall* Select)(void*,void*,u32);
  engine<Select>(0x5a9280)((u8*)actor+0x154,target,0);equipment_lifecycle.replaying=0;
  void* current=inspect_weapon(actor);
  EquipmentCommitDebug.busyAfter=field<u32>(actor,0x254);EquipmentCommitDebug.slotAfter=field<u32>(actor,0x1e0);EquipmentCommitDebug.currentAfter=(u32)current;
  if(current==target){
   ++EquipmentLifecycleDebug.commits;
   if(refreshSelector)EquipmentRefreshStaleSelector(actor,target,retained,previousSlot,slot);
  }
  else {++EquipmentCommitDebug.rejected;equipment_lifecycle.holsterRejected=1;}
  NativeIdentityClear(retained);return;
 }
 if(packet){*(float*)((u8*)packet+8*4)=0;*(float*)((u8*)packet+32*4)=0;*(float*)((u8*)packet+31*4)=0;}
}
extern "C" __declspec(naked) void EquipmentSwitchGateHook(){
 __asm {
  pushfd
  pushad
  push dword ptr [ebp+0ch]
  push dword ptr [esp+44]
  push ebx
  push ecx
  call EquipmentSwitchDefer
  add esp,16
  test al,al
  jnz owned
  popad
  popfd
  // Copy the native slot argument; original call consumes only this copy.
  push dword ptr [esp+4]
  call dword ptr [edx+48h]
  test al,al
  ret 4
 owned:
  popad
  popfd
  xor eax,eax
  test al,al
  ret 4
 }
}

// Keep the diagnostic layout stable; terminalHolds is reserved and stays zero.
struct EquipmentPresentationTrace {u32 suppressedStartup,terminalHolds;};
extern "C" EquipmentPresentationTrace EquipmentPresentationDebug={0};
// Called at the original animation list updater boundary. The caller has not
// yet unlinked/freed this instance. Observe the real native result and elapsed
// time, never infer completion from wall time or a later missing pointer.
extern "C" bool __fastcall EquipmentInstanceUpdate(void* inst,void*,void* object,float dt){
 u32 wasActive=field<u8>(inst,0x34);
 typedef bool (__thiscall* Update)(void*,void*,float);
 bool alive=engine<Update>(0x7fe3c0)(inst,object,dt);
 if(wasActive&&!alive&&dt>0&&dt<=1)McxM3Endpoint(inst,dt);
 if(!RuntimeConfig.equipmentLifecycle||!wasActive||dt<=0||dt>1)return alive;
 EquipmentPhase& p=equipment_lifecycle.first;
 if(p.instance!=inst||!p.weapon||p.done||!EquipmentFirstOwned(p)||field<void*>(inst,8)!=p.bundle||field<void*>(inst,0xc)!=p.trigger)return alive;
 float t=field<float>(inst,0x10),length=field<float>(p.bundle,0x1c);
 if(!alive&&!field<u8>(p.bundle,0x29)&&!field<u8>(p.bundle,0x2b)&&!field<u8>(p.bundle,0x2d)&&t>length&&t<=length+16){
  p.done=1;if(inspect_weapon(equipment_lifecycle.actor)!=p.weapon)++EquipmentFirstDebug.finishedOffSelected;EquipmentDrawRecord* r=EquipmentRecord(p.weapon);if(r)r->spent=1;++EquipmentLifecycleDebug.firstDone;
 }
 return alive;
}

static bool EquipmentSuppressDeploy(void* context,void* trigger,void* bundle){
 if(!RuntimeConfig.equipmentLifecycle||equipment_lifecycle.actor!=local_actor()||!NativeIdentityLive(equipment_lifecycle.actorOwner,equipment_lifecycle.actor))return false;
 for(u32 i=0;i<64;i++){
  EquipmentDrawRecord& r=equipment_lifecycle.records[i];if(!r.replacing||!r.owner.proxy)continue;
  void* w=r.owner.object;
  if(!w||!NativeIdentityLive(r.owner,w)||!field<u8>(w,0x1cc)||r.firstContext!=context)continue;
  if(trigger!=RootNamedTrigger(context,"startup")&&bundle!=EquipmentNamedBundle(context,"deploy"))return false;
  ++EquipmentPresentationDebug.suppressedStartup;return true;
 }
 return false;
}

#include "WeaponProfileMk47.h"
// One central Play owner: lifecycle suppressor, scoped resource adapter, diagnostics.
extern "C" void* __fastcall EquipmentPlayDispatch(void* context,void*,void* trigger,void* bundle,u32 priority,float start,float speed){
 if(EquipmentSuppressDeploy(context,trigger,bundle))return 0;
 u32 soundChoice=3;
 WeaponProfile::ActionPlayback playback={};
 // A frozen mechanical selection is already canonical; presentation must not remap it.
 if(!(mcx_reload.actor&&mcx_reload.accepted&&mcx_reload.context==context&&mcx_reload.bundle==bundle&&McxMechanicalOwnerBound(mcx_reload.actor,mcx_reload.weapon))){
  if(!McxSideExitSelect(context,trigger,bundle,priority,start,speed,playback))
   bundle=mcx_map(context,bundle,trigger,priority,&soundChoice,&playback);
 }
 bundle=WeaponProfileMk47Map(context,bundle,speed,trigger,priority,&soundChoice,&playback);
 if(soundChoice<=1)playback=WeaponProfilePlayback(context,WeaponProfile::Deploy,soundChoice==1);
 const auto& aim=aim_mode_switch_state;
 if(context==aim.authored.context&&AuthoredAimCurrent(aim.weapon,context))
  bundle=AuthoredAimPlay(aim.authored,trigger,bundle,field<u32>(context,8),field<u32>(context,0xc),priority,start,speed,&playback);
 const bool retimed=WeaponActionSetRateForLength(bundle,playback.seconds,speed);
 const bool boltSwitch=BoltAimBeforePlay(context,trigger,priority);
 u32 diagnosticToken=MotionPlayBefore(context,trigger,bundle);
 void* result=((EquipmentPlayFn)EquipmentOriginalPlay)(context,trigger,bundle,priority,start,speed);
 if(MotionDiagnostic::scheduleActive&&diagnosticToken)
  MotionDiagnostic::SchedulePlay(context,diagnosticToken,trigger,bundle,priority,start,speed,result);
 void* actualTrigger=0;
 if((retimed||playback.fades.mask)&&RootPlayedMember(context,bundle,result,actualTrigger)){
  if(retimed&&field<float>(result,0x38)!=speed)*(float*)((u8*)result+0x38)=speed;
  WeaponActionSetFades(result,bundle,actualTrigger,playback.fades,retimed);
 }
 BoltAimAfterPlay(context,trigger,bundle,result,boltSwitch);
 MotionPlayAfter(context,result,diagnosticToken);
 EquipmentDeploySoundAccepted(context,trigger,bundle,result,soundChoice);return result;
}
#endif
