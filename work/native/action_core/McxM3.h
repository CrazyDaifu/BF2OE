#pragma once
// Owned MCX resource adapter. fullCapability is current contract admission,
// not a claim of game acceptance for this candidate.
struct McxM3State {
 void *weapon,*context,*bundle,*weaponProxy,*instance,*playTrigger;u32 stage,targetVariant,targetSide,composite;
 u32 weaponId,gestureDown,armed,longSent,began,variant,presentSide,seen,work,fault,cueSent,endedWork;
 float elapsed,playRate;u32 profileGeneration,hudSide,stageADS,keyDown,keyArmed,keyLong,keyBegan,replayValid,replaySerial,keyADS;
 bool negativeRate,retimed;
};
static McxM3State mcx_m3;
// Display receipt outlives logical completion only through this exact native
// flip instance's fade tail. It owns no engine object or extra weak reference.
struct McxOpticAnchors {void *source,*hip,*ads,*adsTarget;};
struct McxMirrorFlipReceipt {void *weapon,*context,*proxy,*instance,*bundle,*trigger;u32 work,targetVariant;McxOpticAnchors anchors;float rate;};
static McxMirrorFlipReceipt mcx_mirror_flip={0};
static bool McxFlipPlaybackRateMatches(const McxMirrorFlipReceipt& receipt,void* instance){
 const float rate=field<float>(instance,0x38);
 return rate>0.0f&&rate==receipt.rate;
}
static void* mcx_flip_sound;
static void McxMirrorFlipClear(){mcx_mirror_flip=McxMirrorFlipReceipt();StopLocalActionSound(mcx_flip_sound);}
static const u32 mcx_hold_ms=400;
static void McxM3Prepare(void* actor){
 if(mcx_m3.profileGeneration!=McxWeaponProfileGeneration||!actor||!LocalInfantryAccess::aliveAndControlled(actor)||
    (mcx_m3.weapon&&(inspect_weapon(actor)!=mcx_m3.weapon||field<u32>(mcx_m3.weapon,0x10)!=mcx_m3.weaponId||field<void*>(actor,0x1f0)!=aim_mode_memory.actorKit))||
    (mcx_m3.weaponProxy&&!aim_memory_live(mcx_m3.weaponProxy,mcx_m3.weapon))){
  McxMirrorFlipClear();aim_memory_release(mcx_m3.weaponProxy);mcx_m3.weapon=mcx_m3.context=mcx_m3.bundle=0;
  mcx_m3.stage=mcx_m3.armed=mcx_m3.gestureDown=mcx_m3.keyArmed=mcx_m3.replayValid=0;
 }
}
static void McxM3CancelGestures(bool meleeDown,bool currentDown){
 McxMirrorFlipClear();
 mcx_m3.armed=mcx_m3.keyArmed=mcx_m3.replayValid=0;mcx_m3.gestureDown=meleeDown?1:0;mcx_m3.keyDown=currentDown?1:0;
 if(mcx_m3.stage){mcx_m3.stage=0;mcx_m3.bundle=0;mcx_m3.fault=4;}
}
struct McxM3DebugState {u32 abi,size;volatile u32 sequence;u32 work,stage,variant,side,seen,fault,starts,completions,cues,maps,shorts,longs,fullCapability;float elapsed;u32 nativeShortCommits,currentLongs,currentDown,currentArmed,hipStarts;};
extern "C" McxM3DebugState McxM3Debug={2,sizeof(McxM3DebugState)};
typedef void* (__thiscall* McxPlay)(void*,void*,void*,u32,float,float);
static void* mcx_named(void* c,const char* name,bool trigger=false){
 void* owner=c?field<void*>(c,0x48):0;
 return owner?aim_mode_named_object(field<void*>(owner,trigger?4:8),name):0;
}
struct McxGateDebugData {volatile u32 checks,reason,factory,issued,verified;};
extern "C" McxGateDebugData McxGateDebug={0};
static bool mcx_template_name(void* w){return WeaponProfileIndex(w)==WeaponProfileIdMcx;}
#include "WeaponProfileRuntime.h"
#include "WeaponProfileDeploy.h"
static bool mcx_family_shape(void* w,void*& a,void*& c,void*& factory){
 if(!mcx_template_name(w))return false;
 a=local_actor();void* ac=field<void*>(w,0x1a4);c=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)?field<void*>(ac,4):0;
 factory=c?field<void*>(c,0x48):0;AimModeContract contract;McxGateDebug.factory=(u32)factory;McxGateDebug.reason=2;
 if(!a||inspect_weapon(a)!=w||!factory||!aim_mode_contract(w,contract)||contract.context!=c)return false;
 const char* required[]={"ac_variant_hip_base","ac_variant_hip_alt","ac_variant_ads_base","ac_variant_ads_alt",
  "ac_variant_hip_to_base","ac_variant_hip_to_alt","ac_normal_to_side_base","ac_normal_to_side_alt"};
 McxGateDebug.reason=3;for(const char* name:required)if(!mcx_named(c,name))return false;
 McxGateDebug.reason=6;return McxProfileValidateContext(w,c,factory);
}
static bool mcx_template(void* w){
 ++McxGateDebug.checks;McxGateDebug.issued=UnifiedMcxResourceIssued;McxGateDebug.reason=1;void *a=0,*c=0,*factory=0;
 if(!UnifiedMcxResourceIssued||McxProfileRejectedWeapon(w)){McxGateDebug.reason=5;McxGateDebug.verified=0;return false;}
 if(!mcx_family_shape(w,a,c,factory))return false;
 McxGateDebug.reason=0;McxGateDebug.verified=1;return true;
}
static bool mcx_live(void* c){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 void* ac=w?field<void*>(w,0x1a4):0;
 return (!mcx_m3.context||mcx_m3.profileGeneration==McxWeaponProfileGeneration)&&a&&LocalInfantryAccess::aliveAndControlled(a)&&w&&mcx_template(w)&&ActionOwnerLive(aim_switch_owner,a,w)&&field<u8>(w,0x1cc)&&
  ac&&field<void*>(ac,4)==c&&mcx_named(c,"ac_variant_hip_base")&&mcx_named(c,"ac_variant_ads_alt");
}
static u32 mcx_variant(void*);
#include "McxSideExit.h"
extern "C" void __cdecl McxM3Endpoint(void* inst,float dt){
 McxM3State& s=mcx_m3;
 if(s.stage&&s.bundle&&aim_memory_live(s.weaponProxy,s.weapon)&&mcx_live(s.context)&&
    inst==s.instance&&field<void*>(inst,8)==s.bundle&&field<void*>(inst,0xc)==s.playTrigger){
  float progress;
  if(McxModeProgress(s.bundle,field<float>(inst,0x10),field<float>(inst,0x38),s.negativeRate,
                     progress,s.retimed?s.playRate:0.0f,dt)&&
     McxModeEnded(s.bundle,progress,s.negativeRate,s.retimed)){s.seen=1;s.elapsed=progress;s.endedWork=s.work;}
 }
}
// Optical ownership follows the validated live binding, without a second
// animation-name lookup while render-side resources change.
static bool mcx_fov_scope(void* c){
 return mcx_live(c)&&mcx_m3.context==c&&mcx_m3.weapon==inspect_weapon(local_actor())&&aim_memory_live(mcx_m3.weaponProxy,mcx_m3.weapon);
}
static u32 mcx_variant(void* c){
 if(mcx_m3.context==c&&mcx_m3.weapon==inspect_weapon(local_actor())&&aim_memory_live(mcx_m3.weaponProxy,mcx_m3.weapon))return mcx_m3.stage==2&&mcx_m3.cueSent?mcx_m3.targetVariant:mcx_m3.variant;
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 AimModeMemorySlot* slot=w?aim_memory_find(w):0;return slot?slot->variant:0;
}
struct McxDeployDebugData {volatile u32 requests,hipClears,operationCancelled,maps,denied,lastVariant;};
#define McxCommonDeployMode 1
extern "C" McxDeployDebugData McxDeployDebug={0};
static bool mcx_is_deploy(void* c,void* b){
 const char* names[]={"deploy","ac_MCXSEOFF_deploy_base","ac_MCXSEOFF_deploy_alt","ac_MCXSEOFF_deploy_side_base","ac_MCXSEOFF_deploy_side_alt"};
 for(u32 i=0;i<5;i++){void* found=mcx_named(c,names[i]);if(found&&b==found)return true;}
 if(!b)return false;
 for(u32 variant=0;variant<2;variant++){
  const char* baseline=names[variant+1];
  void* primary=McxProfileBundle(c,WeaponProfile::Deploy,variant,baseline);
  if(b==primary||b==WeaponProfileDeployAlternate(c,variant,baseline,primary))return true;
 }
 return false;
}
static void* mcx_deploy_map(void* c,void* b,u32 variant,void* trigger,u32 priority,u32* soundChoice){
 ++McxDeployDebug.requests;McxDeployDebug.lastVariant=variant;
 void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;AimModeContract contract;
 if(!w||!aim_mode_contract(w,contract)||contract.context!=c){++McxDeployDebug.denied;return b;}
 const char* baseline=variant?"ac_MCXSEOFF_deploy_alt":"ac_MCXSEOFF_deploy_base";
 void* replacement=trigger?WeaponProfileChooseDeploy(c,trigger,priority,variant,baseline,soundChoice):McxProfileBundle(c,WeaponProfile::Deploy,variant,baseline);
 if(!replacement){++McxDeployDebug.denied;return b;}
 // Equipment takes out in HIP. Preserve attachment commit, retire old display intent.
 if(field<u32>(c,8)&16){typedef void (__thiscall* Mask)(void*,u32);method<Mask>(c,0x34)(c,16);++McxDeployDebug.hipClears;}
 *(void**)contract.rootBundleSlot=contract.enterNormal;
 AimModeMemorySlot* slot=aim_memory_find(w);if(slot){slot->side=0;slot->variant=variant;}
 if(mcx_m3.context==c&&mcx_m3.weapon==w){
  if(mcx_m3.stage)++McxDeployDebug.operationCancelled;
  McxMirrorFlipClear();mcx_m3.variant=variant;mcx_m3.stage=0;mcx_m3.bundle=0;mcx_m3.fault=0;
  mcx_m3.presentSide=mcx_m3.hudSide=0;mcx_m3.armed=mcx_m3.keyArmed=mcx_m3.replayValid=0;
 }
 ++McxDeployDebug.maps;return replacement;
}
// Internal body/attachment companions are retained only for a new profile's
// explicit, reversible ability. These are not independently exposed action
// slots and never discover/enable a capability from an old naming convention.
static bool McxProfileOperationReady(void*,u32,bool);
static bool McxProfileSideCompanionReady(void* c,u32 variant,u32 slot){
 if(!WeaponProfileAimEnabled(inspect_weapon(local_actor()),c)||!McxProfileOperationReady(c,1,false))return false;
 if(variant&&!McxProfileOperationReady(c,2,false))return false;
 if(slot==WeaponProfile::SlotCount)return true;
 const char* baseline=slot==WeaponProfile::MoveSide?(variant?"ac_MCXSE_zoom_run_side_alt":"ac_MCXSE_zoom_run_side_base"):(variant?"ac_MCXSE_zoom_stand_side_alt":"ac_MCXSE_zoom_stand_side_base");
 void* controlling=McxProfileBundle(c,slot,variant,baseline);
 return controlling!=0;
}
static void* mcx_map(void* c,void* b,void* trigger=0,u32 priority=0,u32* soundChoice=0,
                    WeaponProfile::ActionPlayback* playback=nullptr){
 if(!b||!mcx_live(c))return b;
 u32 v=mcx_variant(c);void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 void* zoom=weapon?field<void*>(weapon,0x18c):0;
 const bool side=(field<u32>(c,8)&16)&&zoom&&field<u32>(zoom,0xc)!=0;
 // Dedicated SIDE entry is selected by McxSideExitSelect. Missing/false
 // declarations retain the native entry and never probe a previous alias.
 if(b==mcx_named(c,"ac_aim_enter_side"))return b;
 // All reload body selection belongs to the accepted timing receipt.
 if(b==mcx_named(c,"reload"))return b;
 if(McxCommonDeployMode&&mcx_is_deploy(c,b))return mcx_deploy_map(c,b,v,trigger,priority,soundChoice);
 enum {MoveHip,Sprint,IdleHip,MoveAds,IdleAds};
 struct BundleMap {const char *source,*alt,*sideBase,*sideAlt,*nativeSide;};
 static const BundleMap bodies[]={
  {"run","ac_CQ300_run_alt","ac_CQ300_run_side_base","ac_CQ300_run_side_alt",0},
  {"sprint",0,"ac_CQ300_sprint_side_base","ac_CQ300_sprint_side_alt",0},
  {"still","ac_CQ300_stand_alt","ac_CQ300_stand_side_base","ac_CQ300_stand_side_alt",0},
  {"zoom_run","ac_MCXSE_zoom_run_alt","ac_MCXSE_zoom_run_side_base","ac_MCXSE_zoom_run_side_alt","ac_MCXSE_zoom_run_side"},
  {"zoom_still","ac_MCXSE_zoom_stand_alt","ac_MCXSE_zoom_stand_side_base","ac_MCXSE_zoom_stand_side_alt","ac_MCXSE_zoom_stand_side"},
  {"zoomTransition","ac_MCXSE_tozoom_alt","ac_MCXSE_tozoom_side_base","ac_MCXSE_tozoom_side_alt",0}
 };
 for(u32 i=0;i<sizeof(bodies)/sizeof(bodies[0]);i++){
  const BundleMap& body=bodies[i];
  bool ordinary=b==mcx_named(c,body.source);
  bool tactical=body.nativeSide&&b==mcx_named(c,body.nativeSide);
  if(!ordinary&&!tactical)continue;
  const bool sideBody=side||tactical;
  const char* name=sideBody?(v?body.sideAlt:body.sideBase):v?body.alt:0;
  u32 slot=WeaponProfile::SlotCount;
  if(i==MoveHip&&!sideBody)slot=WeaponProfile::MoveHip;
  if(i==IdleHip&&!sideBody)slot=WeaponProfile::IdleHip;
  if(i==MoveAds)slot=sideBody?WeaponProfile::MoveSide:WeaponProfile::MoveMain;
  if(i==IdleAds)slot=sideBody?WeaponProfile::IdleSide:WeaponProfile::IdleMain;
  void* replacement=slot<WeaponProfile::SlotCount?McxProfileBundle(c,slot,v,name?name:body.source):0;
  if(replacement){
   if(playback&&slot==WeaponProfile::IdleSide)*playback=WeaponProfilePlayback(c,slot);
   ++McxM3Debug.maps;return replacement;
  }
  // Unconfigured ordinary motions use their native bundle in both optics.
  // A SIDE companion still selects its side posture. Its body is common.
  if(slot==WeaponProfile::SlotCount&&sideBody&&body.sideBase){
   u32 required=i==MoveHip?WeaponProfile::MoveSide:i==IdleHip?WeaponProfile::IdleSide:WeaponProfile::SlotCount;
   if(McxProfileSideCompanionReady(c,v,required)){
    void* companion=mcx_named(c,body.sideBase);if(companion){++McxM3Debug.maps;return companion;}
   }
  }
  return b;
 }
 return b;
}
static bool McxM3PresentationSide(void* c,bool nativeSide){
 return mcx_m3.context==c&&mcx_live(c)&&mcx_m3.stage?mcx_m3.presentSide!=0:nativeSide;
}
static bool McxM3HudSide(void* c,bool nativeSide){
 return mcx_m3.context==c&&mcx_live(c)&&mcx_m3.stage?mcx_m3.hudSide!=0:nativeSide;
}
static void mcx_publish(){
 ++McxM3Debug.sequence;McxM3Debug.work=mcx_m3.work;McxM3Debug.stage=mcx_m3.stage;
 McxM3Debug.variant=mcx_m3.variant;McxM3Debug.side=mcx_m3.hudSide;McxM3Debug.seen=mcx_m3.seen;
 McxM3Debug.fault=mcx_m3.fault;McxM3Debug.elapsed=mcx_m3.elapsed;
 McxM3Debug.currentDown=mcx_m3.keyDown;McxM3Debug.currentArmed=mcx_m3.keyArmed;++McxM3Debug.sequence;
}
static bool McxTransitionBundleReady(void* bundle){
 return bundle&&!field<u8>(bundle,0x29)&&!field<u8>(bundle,0x2b)&&field<float>(bundle,0x1c)>0&&field<float>(bundle,0x1c)<2;
}
static bool McxFlipBodyReady(void* bundle){
 return McxTransitionBundleReady(bundle)&&!field<u8>(bundle,0x2c)&&!field<u32>(bundle,0x14)&&RootSingleAnimation(bundle);
}
static float McxFlipCue(bool targetAlt){return targetAlt?.40625f:.27083334f;}
static float McxFlipSettledAt(float length){return length*(19.0f/24.0f);}
static void* McxFlipBundle(void* context,bool toAlt,u32 variant){
 void* bundle=McxProfileFlip(context,toAlt,variant);
 if(!McxFlipBodyReady(bundle))return 0;
 // A flip needs to reach its optical handover before its native fade tail.
 float fade=field<float>(bundle,0x24),length=field<float>(bundle,0x1c);
 return fade>=0&&length-fade>McxFlipCue(toAlt)?bundle:0;
}
static bool McxIsFlipBundle(void* context,void* bundle){
 if(!bundle)return false;
 if(context==mcx_mirror_flip.context&&bundle==mcx_mirror_flip.bundle)return true;
 for(u32 variant=0;variant<2;variant++)
  if(bundle==McxProfileFlip(context,true,variant)||bundle==McxProfileFlip(context,false,variant))return true;
 return false;
}
static void* McxModeSource(void* context,u32 variant){
 return McxProfileBundle(context,WeaponProfile::MainToSide,variant,variant?"ac_normal_to_side_alt":"ac_normal_to_side_base");
}
// Both optic directions are required before starting a flip. SIDE uses one
// reversible source for each attachment state.
static bool McxProfileOperationReady(void* context,u32 stage,bool composite){
 for(u32 variant=0;variant<2;variant++){
  if((stage==1||composite)&&!McxModeForwardReady(McxModeSource(context,variant)))return false;
  if((stage==2||composite)&&(!McxFlipBundle(context,true,variant)||!McxFlipBundle(context,false,variant)))return false;
 }
 return true;
}
static bool McxOpticResolveAnchors(void* context,void* bundle,u32 variant,McxOpticAnchors& out){
 void* source=RootSingleAnimation(bundle);
 void* hip=RootSingleAnimation(mcx_named(context,variant?"ac_variant_hip_alt":"ac_variant_hip_base"));
 void* ads=RootSingleAnimation(mcx_named(context,variant?"ac_variant_ads_alt":"ac_variant_ads_base"));
 void* adsTarget=RootSingleAnimation(mcx_named(context,variant?"ac_variant_ads_base":"ac_variant_ads_alt"));
 if(!WeaponFireAsset(source)||!WeaponFireAsset(hip)||!WeaponFireAsset(ads)||!WeaponFireAsset(adsTarget))return false;
 const u32 count=field<u32>(source,0x28);
 const auto* ids=field<const unsigned short*>(source,0x2c);
 const auto* hipMap=field<const unsigned short*>(hip,0x30);
 const auto* adsMap=field<const unsigned short*>(ads,0x30);
 const u32 hipMax=field<u32>(hip,0x34),adsMax=field<u32>(ads,0x34);
 const u32 hipTracks=field<u32>(hip,0x28),adsTracks=field<u32>(ads,0x28);
 if(count!=hipTracks||count!=adsTracks)return false;
 for(u32 i=0;i<count;i++){
  u32 bone=ids[i];
  if(bone>hipMax||bone>adsMax||hipMap[bone]>=hipTracks||adsMap[bone]>=adsTracks)return false;
 }
 if(field<u32>(source,0x34)<57)return false;
 const auto* map=field<const unsigned short*>(source,0x30);
 if(map[0]>=count||map[1]>=count||map[54]>=count||map[57]>=count)return false;
 if(field<u32>(adsTarget,0x34)<57||field<const unsigned short*>(adsTarget,0x30)[57]>=field<u32>(adsTarget,0x28))return false;
 out={source,hip,ads,adsTarget};return true;
}
static bool mcx_start(u32 stage,u32 targetVariant,u32 targetSide,bool composite){
 McxM3State& s=mcx_m3;void* z=field<void*>(s.weapon,0x18c);bool ads=z&&field<u32>(z,0xc)!=0;
 if((stage==1||ads)&&aim_mode_entry_barrier()!=0)return false;
 if(!McxProfileOperationReady(s.context,stage,composite))return false;
 if(s.work==0xffffffffu)return false;
 McxModePlay selection={};McxOpticAnchors anchors={};
 if(stage==1){
  void* forward=McxModeSource(s.context,s.variant);
  void* reverse=targetSide?0:mcx_named(s.context,s.variant?"ac_side_to_normal_alt":"ac_side_to_normal_base");
  selection=McxModeSelectPlay(forward,reverse,targetSide!=0);
 }else{
  selection={McxFlipBundle(s.context,targetVariant!=0,s.variant),-1.0f,1.0f};
  if(ads&&!McxOpticResolveAnchors(s.context,selection.bundle,s.variant,anchors))return false;
 }
 void* b=selection.bundle;if(!b)return false;
 const u32 slot=stage==1?WeaponProfile::MainToSide:
                targetVariant?WeaponProfile::OpticHipAlt:WeaponProfile::OpticHipBase;
 const auto playback=WeaponProfilePlayback(s.context,slot);
 const bool requested=WeaponActionSetRateForLength(b,playback.seconds,selection.rate);
 void* instance=engine<McxPlay>(0x7f7a20)(s.context,aim_mode_switch_state.root,b,8000,selection.start,selection.rate);void* actual=0;
 if(!RootPlayedMember(s.context,b,instance,actual))return false;
 const float actualRate=field<float>(instance,0x38);
 const bool retimed=requested&&actualRate==selection.rate;
 WeaponActionSetFades(instance,b,actual,playback.fades,retimed);
 SlideSideObserveAction(s.context);
 s.instance=instance;s.playTrigger=actual;
 s.bundle=b;s.stage=stage;s.targetVariant=targetVariant;s.targetSide=targetSide;s.composite=composite;
 s.seen=1;s.elapsed=0;s.cueSent=0;s.endedWork=0;s.stageADS=ads?1:0;
 s.negativeRate=actualRate<0;s.playRate=actualRate;s.retimed=retimed;++s.work;++McxM3Debug.starts;
 if(stage==2){
  mcx_mirror_flip={s.weapon,s.context,s.weaponProxy,instance,b,actual,s.work,targetVariant,anchors,actualRate};
  if(WeaponProfileBinding(s.weapon,s.context)==WeaponProfileIdMcx)
   StartLocalActionSound(WeaponProfiles[WeaponProfileIdMcx].profile.opticSounds[targetVariant?0:1],mcx_flip_sound);
 }
 if(!ads)++McxM3Debug.hipStarts;
 if(stage==1){typedef void (__thiscall* Mask)(void*,u32);method<Mask>(s.context,targetSide?0x2c:0x34)(s.context,16);aim_mode_sync_entry();s.hudSide=targetSide;AimModeNotifyGuiIndex();}
 return true;
}
// -1 inconsistent/lost; 0 pending; 1 actual endpoint observed.
static void mcx_cue(float t){
 McxM3State& s=mcx_m3;
 if(s.stage==2&&t>=McxFlipCue(s.targetVariant!=0)&&!s.cueSent){
  s.cueSent=1;++McxM3Debug.cues;
  // Optical cue is the commit boundary, not the later visual endpoint.
  s.variant=s.targetVariant;AimModeMemorySlot* slot=aim_memory_find(s.weapon);if(slot)slot->variant=s.variant;
  if(s.presentSide&&s.stageADS){s.presentSide=0;AimModeFovHandover();AimModeNotifyGuiIndex();}
 }
}
static int mcx_receipt(){
 McxM3State& s=mcx_m3;if(s.endedWork==s.work&&s.seen){mcx_cue(s.elapsed);return 1;}
 void* head=field<void*>(s.context,0x60);u32 count=field<u32>(s.context,0x64);
 if(!head||count>256)return -1;void* node=field<void*>(head,0);
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return -1;void* inst=field<void*>(node,8);node=field<void*>(node,0);
  if(!inst)return -1;
  if(inst!=s.instance||field<void*>(inst,8)!=s.bundle||field<void*>(inst,0xc)!=s.playTrigger)continue;
  float progress;
  if(!McxModeProgress(s.bundle,field<float>(inst,0x10),field<float>(inst,0x38),s.negativeRate,
                      progress,s.retimed?s.playRate:0.0f)||progress+.05f<s.elapsed)return -1;
  s.seen=1;s.elapsed=progress;
  mcx_cue(progress);
  return McxModeEnded(s.bundle,progress,s.negativeRate,s.retimed)?1:0;
 }
 return s.seen?-1:0;
}
// After input has consumed completion, release the display-only receipt once
// its exact native member is gone. Never retain a stale operation receipt.
static void McxMirrorFlipRetire(){
 const McxMirrorFlipReceipt& r=mcx_mirror_flip;if(!r.work||mcx_m3.stage==2)return;
 if(r.weapon!=mcx_m3.weapon||r.context!=mcx_m3.context||r.proxy!=mcx_m3.weaponProxy||!aim_memory_live(r.proxy,r.weapon)){McxMirrorFlipClear();return;}
 void* head=field<void*>(r.context,0x60);u32 count=field<u32>(r.context,0x64);if(!head||count>256)return;
 void* node=field<void*>(head,0);
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return;void* inst=field<void*>(node,8);node=field<void*>(node,0);if(!inst)return;
  if(inst==r.instance&&field<void*>(inst,8)==r.bundle&&field<void*>(inst,0xc)==r.trigger)return;
 }
 if(node==head)McxMirrorFlipClear();
}
static bool McxM3CurrentKeyHudOwned(void* packet){
 if(mcx_m3.fault)return false;
 return shortcut_down(&weapon_mode_source)||(mcx_m3.replayValid&&packet==processed_packet&&mcx_m3.replaySerial==processed_serial);
}
static bool mcx_deploy_pending(void* c){
 void* head=field<void*>(c,0x60);u32 count=field<u32>(c,0x64);
 if(!head||count>256)return true;void* node=field<void*>(head,0);
 
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return true;void* inst=field<void*>(node,8);node=field<void*>(node,0);if(!inst)return true;
  void* b=field<void*>(inst,8);if(!mcx_is_deploy(c,b)&&!WeaponProfileLifecycleInstance(c,inst))continue;
  float t=field<float>(inst,0x10),len=field<float>(b,0x1c);
  if(t>=0&&t<len)return true;
 }
 return node!=head;
}
static void mcx_current_key(void* packet,bool ads){
 McxM3State& s=mcx_m3;s.replayValid=0;bool down=shortcut_down(&weapon_mode_source);bool edge=down&&!s.keyDown;s.keyDown=down;
 bool valid=mcx_weapon_key_allowed(local_actor(),s.weapon,packet);
 if(mcx_deploy_pending(s.context)){s.keyArmed=0;return;}
 bool conflict=field<float>(packet,8*4)>.5f||field<float>(packet,12*4)>.5f||other_selection(packet,16)||playing_reload(s.context);
 bool ready=valid&&!conflict&&!s.stage&&!s.fault&&(!ads||aim_mode_entry_barrier()==0);
 if(!valid){s.keyArmed=0;return;}
 if(s.keyArmed&&ads!=(s.keyADS!=0))s.keyArmed=0;
 if(edge&&ready){s.keyArmed=1;s.keyLong=0;s.keyBegan=clock_ms();s.keyADS=ads?1:0;}
 if(!ready){s.keyArmed=0;}
 // Preserve the same source action, never introduce Fire or select another slot.
 if(down&&!s.fault)*((float*)packet+16)=0.0f;
 if(s.keyArmed&&down&&!s.keyLong&&clock_ms()-s.keyBegan>=mcx_hold_ms){
  s.keyLong=1;++McxM3Debug.currentLongs;s.armed=0;
  bool side=ads&&(field<u32>(s.context,8)&16)!=0;
  if(!mcx_start(side?1:2,s.variant^1,0,side))s.fault=3;
 }
 if(s.keyArmed&&!down){
  s.keyArmed=0;
  if(!s.keyLong&&ready){
   typedef void (__thiscall* Set)(void*,u32,u32);engine<Set>(0x4fd880)(packet,16,1);
   s.replayValid=1;s.replaySerial=processed_serial;++McxM3Debug.nativeShortCommits;
  }
 }
}
static bool McxM3Input(void* packet,void* actor,void* weapon,void* c,bool down){
 bool admitted=mcx_live(c)&&WeaponProfileAimEnabled(weapon,c);McxM3Debug.fullCapability=admitted?1:0;if(!admitted)return false;McxM3State& s=mcx_m3;
 if(EquipmentReloadBlockedFor(actor,weapon)){McxM3CancelGestures(down,shortcut_down(&weapon_mode_source));return true;}
 if(s.profileGeneration!=McxWeaponProfileGeneration||s.context!=c||s.weapon!=weapon||!aim_memory_live(s.weaponProxy,weapon)){
  McxMirrorFlipClear();aim_memory_release(s.weaponProxy);s.weaponProxy=aim_memory_acquire_existing(weapon);
  if(!s.weaponProxy)return false;
  s.profileGeneration=McxWeaponProfileGeneration;s.context=c;s.weapon=weapon;s.weaponId=field<u32>(weapon,0x10);s.stage=0;s.fault=0;s.gestureDown=down;s.armed=s.longSent=0;
  s.keyDown=shortcut_down(&weapon_mode_source)?1:0;s.keyArmed=s.keyLong=s.replayValid=0;
  AimModeMemoryRestore(weapon,c);AimModeMemorySlot* slot=aim_memory_find(weapon);s.variant=slot?slot->variant:0;
  s.presentSide=s.hudSide=(field<u32>(c,8)&16)?1:0;
 }
 McxMirrorFlipRetire();
 if(aim_mode_switch_state.transitionArmed)aim_mode_disable_transition();
 void* z=field<void*>(weapon,0x18c);bool ads=z&&field<u32>(z,0xc)!=0;
 if(s.fault&&!s.stage&&!down&&!shortcut_down(&weapon_mode_source))s.fault=0;
 void* reloadAmmo=field<void*>(weapon,0x194);u32 reloadState=reloadAmmo?field<u32>(reloadAmmo,0x3c):0;
 if((reloadState>=2&&reloadState<=3)||playing_reload(c)){
  McxMirrorFlipClear();
  if(s.stage){s.stage=0;s.bundle=0;s.fault=1;}
  s.armed=s.keyArmed=s.replayValid=0;s.gestureDown=down;s.keyDown=shortcut_down(&weapon_mode_source)?1:0;
  if(ads&&down)*((float*)packet+14)=0.0f;
  mcx_publish();return true; // no deferred flip/SIDE request after reload.
 }
 mcx_current_key(packet,ads);
 bool conflict=field<float>(packet,8*4)>.5f||field<float>(packet,12*4)>.5f||other_selection(packet,14)||playing_reload(c);
 if(s.stage){
  if(ads!=(s.stageADS!=0)||conflict){McxMirrorFlipClear();s.stage=0;s.bundle=0;s.fault=1;s.armed=s.keyArmed=0;s.gestureDown=down;mcx_publish();return true;}
  int receipt=mcx_receipt();
  if(receipt<0){McxMirrorFlipClear();s.stage=0;s.bundle=0;s.fault=2;s.presentSide=s.hudSide=(field<u32>(c,8)&16)?1:0;AimModeFovHandover();AimModeNotifyGuiIndex();}
  else if(receipt==1){
   u32 was=s.stage;s.stage=0;s.bundle=0;++McxM3Debug.completions;
   if(was==2){
    if(!ads&&(field<u32>(c,8)&16)){typedef void (__thiscall* Mask)(void*,u32);method<Mask>(c,0x34)(c,16);aim_mode_sync_entry();}
    s.variant=s.targetVariant;
   }
   if(was==1&&s.composite){if(!mcx_start(2,s.targetVariant,0,false))s.fault=3;}
   else{
    s.presentSide=s.hudSide=(field<u32>(c,8)&16)?1:0;
    AimModeMemoryRemember(weapon,c);
    if(was==2){AimModeMemorySlot* slot=aim_memory_find(weapon);if(slot)slot->variant=s.variant;}
    if(ads){AimModeFovHandover();AimModeNotifyGuiIndex();}
   }
  } // Pending instance advances natively; repeated Play can reactivate its fade tail.
 }
 bool edge=down&&!s.gestureDown;s.gestureDown=down;
 if(!ads){s.armed=0;mcx_publish();return true;} // HIP melee stays native.
 if(mcx_deploy_pending(c)){s.armed=0;mcx_publish();return true;}
 if(down)*((float*)packet+14)=0.0f;
 if(conflict||s.stage||s.fault||aim_mode_entry_barrier()!=0){s.armed=0;mcx_publish();return true;}
 if(edge){s.armed=1;s.longSent=0;s.began=clock_ms();}
 if(s.armed&&down&&!s.longSent&&clock_ms()-s.began>=mcx_hold_ms){
  s.longSent=1;++McxM3Debug.longs;bool side=(field<u32>(c,8)&16)!=0;
  if(!mcx_start(side?1:2,s.variant^1,0,side))s.fault=3;
 }
 if(s.armed&&!down){s.armed=0;if(!s.longSent){++McxM3Debug.shorts;bool side=(field<u32>(c,8)&16)!=0;if(!mcx_start(1,s.variant,side?0:1,false))s.fault=3;}}
 mcx_publish();return true;
}

static bool McxEntryBundle(void* c,void* b){
 if(!mcx_live(c)||!b)return false;
 const char* names[]={"ac_aim_enter_normal","ac_enter_side_base","ac_enter_side_alt","ac_MCXSE_tozoom_alt","ac_MCXSE_tozoom_side_base","ac_MCXSE_tozoom_side_alt","ac_MCX_balanced_enter_side_base","ac_MCX_balanced_enter_side_alt"};
 for(u32 i=0;i<sizeof(names)/sizeof(names[0]);i++)if(b==mcx_named(c,names[i]))return true;
 for(u32 v=0;v<2;v++)if(b==McxProfileBundle(c,WeaponProfile::SideIn,v,v?"ac_MCX_balanced_enter_side_alt":"ac_MCX_balanced_enter_side_base"))return true;
 return false;
}

// Read-only lens-selection query, not FOV intent or animation control.
// 0 unknown; 1 open BASE; 2 combined ALT; 3 authored mirror still moving.
static u32 McxLensOpticSelection(u32 player,u32 actor,u32 weapon){
 void* a=(void*)actor;void* w=(void*)weapon;
 if(!player||(void*)player!=LocalInfantryAccess::currentLocalPlayer()||!a||a!=LensLocalActor()||!w||inspect_weapon(a)!=w)return 0;
 void* ac=field<void*>(w,0x1a4);void* c=ac?field<void*>(ac,4):0;
 if(!c||!mcx_live(c)||!aim_memory_live(field<void*>(w,0x7c),w))return 0;
 if(mcx_m3.weapon==w&&mcx_m3.context==c&&(!aim_memory_live(mcx_m3.weaponProxy,w)||field<u32>(w,0x10)!=mcx_m3.weaponId))return 0;
 const McxMirrorFlipReceipt& r=mcx_mirror_flip;
 bool receipt=r.work&&r.weapon==w&&r.context==c&&r.proxy==mcx_m3.weaponProxy&&aim_memory_live(r.proxy,w);
 void* head=field<void*>(c,0x60);u32 count=field<u32>(c,0x64);if(!head||count>256)return 0;
 void* node=field<void*>(head,0);u32 selected=mcx_variant(c)?2u:1u,matches=0;bool lifecycle=false,uncertain=false;
 if(receipt&&mcx_m3.seen&&mcx_m3.endedWork==r.work)selected=r.targetVariant?2u:1u;
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return 0;void* inst=field<void*>(node,8);node=field<void*>(node,0);if(!inst)return 0;
  void* b=field<void*>(inst,8);float weight=field<float>(inst,0x28),scale=field<float>(inst,0x24),factor=field<float>(inst,0x20);
  if(!(weight>=0&&weight<=1.01f&&scale>=0&&scale<=1.01f&&factor>=0&&factor<=1.01f))return 0;
  bool contributes=weight*scale*factor>.00001f;
  if(b&&(mcx_is_deploy(c,b)||WeaponProfileLifecycleInstance(c,inst))&&contributes)lifecycle=true;
  if(!contributes||!McxIsFlipBundle(c,b))continue;
  if(++matches!=1)uncertain=true;
  // Cancellation drops ownership, not necessarily the contributing native
  // member. The display yields that member; do not claim a stable lens.
  if(!receipt||inst!=r.instance||b!=r.bundle||field<void*>(inst,0xc)!=r.trigger){uncertain=true;continue;}
  const float t=field<float>(inst,0x10),length=field<float>(b,0x1c);
  if(!(t>=0&&t<=length+2&&length>0)||!McxFlipPlaybackRateMatches(r,inst)||
     field<u8>(b,0x29)||field<u8>(b,0x2b))return 0;
  // The verified 25-frame clips reach their stable endpoint at frame19.
  // This is later than the optical cue, not a second input/commit boundary.
  selected=t<McxFlipSettledAt(length)?3u:(r.targetVariant?2u:1u);
 }
 if(node!=head)return 0;return lifecycle?(mcx_variant(c)?2u:1u):(uncertain?3u:selected);
}
