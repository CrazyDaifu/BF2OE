#pragma once
// Each group shares one track asset. Only the named enhanced bundles get a
// different clock. The original bundles and the shared asset stay untouched.
static const struct McxSharedClipSpec {
 const char* baseline[3];
 const char* retimed[2];
 float sourceLength,length;
} mcx_shared_clip_specs[]={
 {{"ac_CQ300_reload_fast_base","ac_CQ300_reload_fast_alt",0},
  {"ac_MCX_reload_tactical_double_base","ac_MCX_reload_tactical_double_alt"},
  1.2f,.90f},
 {{"ac_aim_enter_side","ac_enter_side_base","ac_enter_side_alt"},
  {"ac_MCX_balanced_enter_side_base","ac_MCX_balanced_enter_side_alt"},
  .15f,.30f}
};
struct McxSharedClip {
 void* source;
 void* retimed[2];
 float sourceLength,length;
};
static struct McxSharedClipTiming {
 void* factory;
 u32 generation;
 McxSharedClip clips[sizeof(mcx_shared_clip_specs)/sizeof(mcx_shared_clip_specs[0])];
} mcx_shared_clip_timing={0};
static bool WeaponFireAsset(void*);

static void* McxSharedClipRecord(void* bundle){
 if(!bundle||field<u32>(bundle,8)!=1)return 0;
 void* head=field<void*>(bundle,4);void* record=head?field<void*>(head,0):0;
 return record&&record!=head&&field<void*>(record,0)==head&&field<void*>(head,4)==record&&field<float>(record,8)==0?record:0;
}

static void* WeaponFireDirectBundle(void* triggers,void* bundles,const char* triggerName,const char* bundleName){
 void* trigger=aim_mode_named_object(triggers,triggerName);
 void* bundle=aim_mode_named_object(bundles,bundleName);
 if(!trigger||!bundle||field<void*>(trigger,0)!=engine<void*>(0x941408)||field<u32>(trigger,0x30)!=1||
    field<u32>(trigger,0x18)!=field<u32>(trigger,0x1c))return 0;
 u32 first=field<u32>(trigger,8);
 if(!first||field<u32>(trigger,0xc)-first!=4||*(void**)first!=bundle)return 0;
 // Limit inheritance to the ordinary, forward one-shot carriers.
 return !field<u8>(bundle,0x28)&&!field<u8>(bundle,0x29)&&!field<u8>(bundle,0x2b)&&
        !field<u8>(bundle,0x2c)&&!field<u8>(bundle,0x2d)&&!field<u8>(bundle,0x2e)?bundle:0;
}

static void WeaponFireInheritRestart(void* factory,bool mcx){
 void* triggers=field<void*>(factory,4);void* bundles=field<void*>(factory,8);
 if(!triggers||!bundles)return;
 void* hip=WeaponFireDirectBundle(triggers,bundles,"fire","fire");
 void* side=WeaponFireDirectBundle(triggers,bundles,mcx?"zoom_side_fire":"zoom_fire",
                                  mcx?"ac_MCXSE_zoom_fire_side":"zoom_fire");
 if(!hip||!side||hip==side||field<void*>(hip,0)!=field<void*>(side,0))return;
 void* hipClip=McxSharedClipRecord(hip);void* sideClip=McxSharedClipRecord(side);
 if(!hipClip||!sideClip)return;
 void* asset=field<void*>(hipClip,0xc);
 if(asset!=field<void*>(sideClip,0xc)||!WeaponFireAsset(asset)||field<u8>(asset,1))return;
 // Same clip and two direct native fire triggers. Carry the HIP replay
 // policy into SIDE before the first Play, including a deliberate OFF.
 *((u8*)side+0x2a)=field<u8>(hip,0x2a);
}

static void* McxReadSharedClipBundle(void* table,void* bundleType,const char* name,
 float length,float sourceLength,void*& source){
 void* bundle=aim_mode_named_object(table,name);
 if(!bundle||field<void*>(bundle,0)!=bundleType||field<u8>(bundle,0x28)||field<u8>(bundle,0x29)||field<u8>(bundle,0x2a)||
    field<u8>(bundle,0x2b)||field<u8>(bundle,0x2c)||field<u8>(bundle,0x2d)||field<u8>(bundle,0x2e))return 0;
 float fadeIn=field<float>(bundle,0x20),fadeOut=field<float>(bundle,0x24);
 if(!(fadeIn>=0&&fadeIn<=length&&fadeOut>=0&&fadeOut<length))return 0;
 void* record=McxSharedClipRecord(bundle);void* asset=record?field<void*>(record,0xc):0;
 if(!WeaponFireAsset(asset)||(source&&asset!=source)||field<u8>(asset,1)||field<float>(asset,8)!=sourceLength)return 0;
 float currentLength=field<float>(bundle,0x1c);
 if(currentLength!=sourceLength&&currentLength!=length)return 0;
 source=asset;
 return bundle;
}

static bool McxReadSharedClip(void* table,const McxSharedClipSpec& spec,McxSharedClip& clip){
 void* first=aim_mode_named_object(table,spec.baseline[0]);
 void* bundleType=first?field<void*>(first,0):0;if(!bundleType)return false;
 void* baseline[3]={0};
 for(u32 i=0;i<3;i++)if(spec.baseline[i]){
  baseline[i]=McxReadSharedClipBundle(table,bundleType,spec.baseline[i],spec.sourceLength,spec.sourceLength,clip.source);
  if(!baseline[i])return false;
 }
 for(u32 i=0;i<2;i++){
  void* bundle=McxReadSharedClipBundle(table,bundleType,spec.retimed[i],spec.length,spec.sourceLength,clip.source);
  if(!bundle||bundle==clip.retimed[0])return false;
  for(void* original:baseline)if(bundle==original)return false;
  clip.retimed[i]=bundle;
 }
 clip.sourceLength=spec.sourceLength;
 clip.length=spec.length;
 return true;
}

// Sharing HIP's BAF would otherwise make
// native load-finalize 7FA070 recompute these three .208333s carriers as .375s.
// Console animationBundle.length is too early (7F70A6 overwrites it). Restore
// the audited carrier clocks once, AFTER load and BEFORE the first native Play.
// This is not a new author slot or a global change to bundle duration rules.
static void McxRestoreFireTiming(void* table){
 void* hip=aim_mode_named_object(table,"fire");
 void* hipRecord=McxSharedClipRecord(hip);void* source=hipRecord?field<void*>(hipRecord,0xc):0;
 if(!WeaponFireAsset(source)||field<float>(source,8)!=.375f||field<float>(hip,0x1c)!=.375f)return;
 const char* names[3]={"ac_MCXSE_zoom_fire_side","ac_MCXSE_zoom_fire_side_base","ac_MCXSE_zoom_fire_side_alt"};void* carriers[3];
 for(unsigned int i=0;i<3;i++){
  void* b=aim_mode_named_object(table,names[i]);
  if(!b||b==hip||field<void*>(b,0)!=field<void*>(hip,0)||field<u8>(b,0x29)||field<u8>(b,0x2b))return;
  void* record=McxSharedClipRecord(b);
  if(!record||field<void*>(record,0xc)!=source)return;
  float length=field<float>(b,0x1c),fade=field<float>(b,0x24);
  if((length!=.375f&&length!=.208333f)||!(fade>=0&&fade<.208333f))return;
  for(u32 n=0;n<i;n++)if(carriers[n]==b)return;
  carriers[i]=b;
 }
 for(void* carrier:carriers)*(float*)((u8*)carrier+0x1c)=.208333f;
}

static void McxPrepareActionTiming(void* factory,u32 generation){
 McxSharedClipTiming shared={};
 shared.factory=factory;
 shared.generation=generation;
 void* table=field<void*>(factory,8);
 if(table){
  McxRestoreFireTiming(table);
  // Each group publishes only after validating both enhanced bundles.
  for(u32 i=0;i<sizeof(mcx_shared_clip_specs)/sizeof(mcx_shared_clip_specs[0]);i++){
   McxSharedClip clip={};
   if(!McxReadSharedClip(table,mcx_shared_clip_specs[i],clip))continue;
   for(void* bundle:clip.retimed)*(float*)((u8*)bundle+0x1c)=clip.length;
   shared.clips[i]=clip;
  }
 }
 mcx_shared_clip_timing=shared;
}
