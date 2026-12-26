#pragma once
// Same transaction/view lifetime as fire: native Play, events, clocks and queue
// weights stay intact. Side aim samples native main-aim motion on its own basis.
struct WeaponSteadyDebugData {u32 sampled,shared,rejected,lastSlot,lastVariant,lastReason;};
extern "C" WeaponSteadyDebugData WeaponSteadyDebug={0};
static u32 WeaponSteadySideSlot(void* context,void* bundle,bool mcx){
 if(!bundle)return WeaponProfile::SlotCount;
 static const char* const mk47[]={"zoom_still","zoom_run"};
 static const char* const mcxNames[]={"ac_MCXSE_zoom_stand_side","ac_MCXSE_zoom_run_side",
  "ac_MCXSE_zoom_stand_side_base","ac_MCXSE_zoom_run_side_base", "ac_MCXSE_zoom_stand_side_alt","ac_MCXSE_zoom_run_side_alt"};
 for(u32 i=0;i<(mcx?6u:2u);i++)if(bundle==mcx_named(context,mcx?mcxNames[i]:mk47[i]))
  return i%2?WeaponProfile::MoveSide:WeaponProfile::IdleSide;
 return WeaponProfile::SlotCount;
}
static bool WeaponSteadyTime(float time,float duration,float sourceDuration,float& out){
 if(!(time>=0&&time<=3600&&duration>.001f&&duration<=60&&sourceDuration>.001f&&sourceDuration<=60))return false;
 float phase=time/duration;phase-=(int)phase;out=phase*sourceDuration;return true;
}
static void* WeaponSteadyNativeLoop(void* bundle){
 // Only a single ordinary looping sample with a zero-time record is proven.
 // Directional/multi-record movement and nonloops stay native.
 void* asset=DefaultSideNativeAnimation(bundle);
 if(!asset||field<u8>(bundle,0x29)||!field<u8>(bundle,0x2b)||field<u8>(bundle,0x2c)||field<u8>(bundle,0x2d))return 0;
 void* head=field<void*>(bundle,4);void* record=head?field<void*>(head,0):0;
 return record&&field<float>(record,8)==0?asset:0;
}
// The MAIN loop supplies motion but cannot silently drop an original
// SIDE channel or take ownership of one previously supplied by another layer.
// Different BAF track order is harmless. Fire samples its own original clip
// and deliberately does not require the idle reference to cover every leaf.
static bool WeaponSteadyCoverage(const WeaponFirePose::View& view,void* nativeAsset){
 if(!WeaponFireAsset(nativeAsset))return false;
 const u32 count=field<u32>(nativeAsset,0x28);
 if(count!=view.asset[0x28/4])return false;
 const auto* ids=field<unsigned short*>(nativeAsset,0x2c);
 for(u32 i=0;i<count;i++){
  const u32 bone=ids[i];
  if(!WeaponFireTrackMatches(nativeAsset,bone,i)||view.map[bone]==65535)return false;
 }
 return true;
}
static bool WeaponSteadyApplyOwned(void* instance,void* skeleton){
 if(display_scope.locked||GestureOwnsPresentation()||DefaultSidePoseActive()||!instance||!RootSkeletonProfile(skeleton))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!actor||!weapon||!LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||!field<u8>(weapon,0x1cc)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* context=field<void*>(ac,4);int index=WeaponProfileBinding(weapon,context);
 if(index!=WeaponProfileIdMcx&&index!=WeaponProfileIdMk47)return false;
 const WeaponProfile::Profile& p=WeaponProfiles[index].profile;
 const u32 state=field<u32>(context,8);
 if(!(state&16))return false;
 if(!DefaultSideMember(context,instance))return false;bool mcx=index==WeaponProfileIdMcx;
 // Do not invent BASE when the private attachment owner cannot prove it.
 if(mcx&&!mcx_live(context))return false;
 void* bundle=field<void*>(instance,8);u32 slot=WeaponSteadySideSlot(context,bundle,mcx);
 if(slot==WeaponProfile::SlotCount)return false;
 // Outgoing MAIN items can still contribute when the SIDE bit changes. Only
 // the actual SIDE movement/idle items are eligible for the side basis.
 const bool moving=slot==WeaponProfile::MoveSide;
 const bool defaultIdle=slot==WeaponProfile::IdleSide&&p.actions[WeaponProfile::IdleSide].mode==WeaponProfile::Base;
 if(!moving&&!defaultIdle)return false;
 ++WeaponSteadyDebug.sampled;WeaponSteadyDebug.lastSlot=slot;WeaponSteadyDebug.lastReason=1;
 void* nativeAsset=WeaponSteadyNativeLoop(bundle);if(!nativeAsset)return false;
 u32 variant=mcx?mcx_variant(context):0;WeaponSteadyDebug.lastVariant=variant;
 const char* mainIdle=mcx?(variant?"ac_MCXSE_zoom_stand_alt":"zoom_still"):"zoom_normal_still";
 const char* mainRun=mcx?(variant?"ac_MCXSE_zoom_run_alt":"zoom_run"):"zoom_normal_run";
 const char* sideIdle=mcx?(variant?"ac_MCXSE_zoom_stand_side_alt":"ac_MCXSE_zoom_stand_side_base"):"zoom_still";
 void* sourceBundle=mcx_named(context,moving?mainRun:mainIdle);
 void* source=WeaponSteadyNativeLoop(sourceBundle);
 void* from=moving?DefaultSideAnimation(mcx_named(context,mainIdle)):source;
 void* to=DefaultSideAnimation(WeaponFireIdle(context,WeaponProfile::IdleSide,variant,sideIdle));
 if(!source||!from||!to||(!moving&&field<u32>(source,0x28)!=field<u32>(to,0x28))){
  ++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=2;return false;
 }
 u32 generation=WeaponProfiles[index].generation,before=0;
 if(!DefaultSideQueueCount(skeleton,before))return false;
 typedef void (__thiscall* Sample)(void*,void*);engine<Sample>(0x7fe200)(instance,skeleton);
 u32 after=0;if(!DefaultSideQueueCount(skeleton,after)||after!=before+1){++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=3;return true;}
 u8* queue=field<u8*>(skeleton,0x3c)+before*28;const float nativeTime=field<float>(queue,8);float sampleTime=0;
 if(field<void*>(queue,4)!=nativeAsset||field<void*>(queue,0x14)||
    !WeaponSteadyTime(nativeTime,field<float>(bundle,0x1c),field<float>(sourceBundle,0x1c),sampleTime)||
    display_scope.locked||local_actor()!=actor||inspect_weapon(actor)!=weapon||WeaponProfiles[index].generation!=generation||
    WeaponProfileBinding(weapon,context)!=index||field<u32>(context,8)!=state||(mcx&&(!mcx_live(context)||mcx_variant(context)!=variant))){++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=4;return true;}
 WeaponFirePose::View* view=WeaponFirePose::Acquire(skeleton);if(!view){++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=5;return true;}
 if(!WeaponFireBuildView(*view,source,from,to,sampleTime,true,0,weapon)){WeaponFirePose::Cancel(view);++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=6;return true;}
 if(display_scope.locked||local_actor()!=actor||inspect_weapon(actor)!=weapon||WeaponProfiles[index].generation!=generation||
    WeaponProfileBinding(weapon,context)!=index||field<u32>(context,8)!=state||(mcx&&(!mcx_live(context)||mcx_variant(context)!=variant))||
    !WeaponFireQueueCurrent(skeleton,before,queue,nativeAsset,nativeTime)){WeaponFirePose::Cancel(view);++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=7;return true;}
 if(!WeaponSteadyCoverage(*view,nativeAsset)){
  WeaponFirePose::Cancel(view);++WeaponSteadyDebug.rejected;WeaponSteadyDebug.lastReason=6;return true;
 }
 *(void**)(queue+4)=view->asset;*(float*)(queue+8)=0;
 ++WeaponSteadyDebug.shared;WeaponSteadyDebug.lastReason=0;return true;
}
