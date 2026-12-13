#pragma once
// Resolve action names in the current weapon's bound native factory.
static bool McxProfileScope(void* context){return WeaponProfileContextIndex(context)==WeaponProfileIdMcx;}
static bool McxProfileRejectedWeapon(void* weapon){int index=WeaponProfileIndex(weapon);return index>=0&&WeaponProfiles[index].status==2;}
static bool McxProfileValidateContext(void* weapon,void* context,void* factory){return WeaponProfileBinding(weapon,context)==WeaponProfileIdMcx&&WeaponProfiles[WeaponProfileIdMcx].factory==factory;}
static WeaponProfile::ActionPlayback WeaponProfilePlayback(void* context,u32 slot,bool alternate=false){
 int index=WeaponProfileContextIndex(context);
 if(index<0)return {};
 const auto& profile=WeaponProfiles[index].profile;
 return alternate?WeaponProfile::ActionPlayback{WeaponProfile::AlternateActionFades(profile,slot),WeaponProfile::AlternateActionLength(profile,slot)}:
                  WeaponProfile::PlaybackSettings(profile,slot);
}
static bool McxProfileCompatible(void* selected,void* original,u32 slot){
 if(!selected||!original)return false;if(selected==original)return true;
 // Correct bundle kind and play flags are semantic requirements. Most native
 // playback consumes the selected clip's own duration/fades, so they need not
 // equal a baseline just because this migration used that baseline originally.
 if(field<void*>(selected,0)!=field<void*>(original,0)||field<u32>(selected,8)!=1||field<u32>(original,8)!=1)return false;
 float length=field<float>(selected,0x1c),fade=field<float>(selected,0x24),fadeIn=field<float>(selected,0x20);
 if(!(length>0&&length<=60&&fade>=0&&fade<=length&&fadeIn>=0&&fadeIn<=60))return false;
 // Balanced ADS entry/exit use fixed clip
 // lengths. Optics additionally retain the verified fade endpoint around their
 // fixed .40625/.270833 cue. No caller rewrites these bundle properties.
 bool optic=slot>=WeaponProfile::OpticHipAlt;
 bool fixed=optic||(slot>=WeaponProfile::MainIn&&slot<=WeaponProfile::SideOut);
 if(fixed&&length!=field<float>(original,0x1c))return false;
 if(optic&&fade!=field<float>(original,0x24))return false;
 for(u32 n=0x28;n<=0x2b;n++)if(field<u8>(selected,n)!=field<u8>(original,n))return false;
 return true;
}
// One resource validator; callers explicitly distinguish a sampled pose source
// from a Play override. Shared poses never replace native graph instances.
static void* WeaponProfilePoseSource(void* context,u32 slot,u32 variant,const char* baseline){
 if(slot==WeaponProfile::Holster||slot==WeaponProfile::FireSide)return 0;
 int index=WeaponProfileContextIndex(context);if(index<0)return 0;
 WeaponProfileDebug.lastSlot=slot;const WeaponProfile::Profile& profile=WeaponProfiles[index].profile;
 const WeaponProfile::Reference& ref=WeaponProfile::ActionSource(profile,slot);
 const bool aimSlot=slot>=WeaponProfile::MainIn&&slot<=WeaponProfile::SideToMain;
 if(ref.mode==WeaponProfile::Off||(aimSlot&&profile.dedicatedAim==WeaponProfile::ToggleOff)){++WeaponProfileDebug.off;return 0;}
 const char* name=0;
 if(ref.mode==WeaponProfile::Explicit){
  name=WeaponProfile::Select(profile,slot,variant);
 }else{
  if(profile.dedicatedAim==WeaponProfile::ToggleOff||!WeaponProfileNativeAimSource(index,slot))return 0;
 }
 void* original=baseline?mcx_named(context,baseline):0;
 void* selected=name?mcx_named(context,name):original;
 if(!McxProfileCompatible(selected,original,slot)){WeaponProfileDebug.reason=31;++WeaponProfileDebug.rejected;return 0;}
 ++WeaponProfileDebug.resolved;return selected;
}
static void* WeaponProfileBundle(void* context,u32 slot,u32 variant,const char* baseline){
 int index=WeaponProfileContextIndex(context);if(index<0||WeaponProfile::SharedPose(WeaponProfiles[index].profile,slot))return 0;
 return WeaponProfilePoseSource(context,slot,variant,baseline);
}
static void* McxProfileBundle(void* context,u32 slot,u32 variant,const char* baseline){return McxProfileScope(context)?WeaponProfileBundle(context,slot,variant,baseline):0;}
static u32 WeaponVariantIndex(u32 count){
 if(count<2)return 0;
 typedef int (__cdecl* Rand)();
 return (u32)(*engine<Rand*>(0x87f5d8))()%count;
}
static void* WeaponProfileAlternateBundle(void* context,u32 slot,u32 variant,const char* baseline){
 int index=WeaponProfileContextIndex(context);if(index<0||slot>=WeaponProfile::SlotCount||!baseline)return 0;
 const WeaponProfile::Profile& profile=WeaponProfiles[index].profile;
 if(profile.actions[slot].mode==WeaponProfile::Off)return 0;
 const char* name=WeaponProfile::SelectAlternate(profile,slot,variant);if(!name)return 0;
 void* selected=mcx_named(context,name);void* original=mcx_named(context,baseline);
 return McxProfileCompatible(selected,original,slot)?selected:0;
}
static const char* McxProfileTriggerName(void* context,u32 slot,const char* fallback){
 if(slot==WeaponProfile::Holster||slot==WeaponProfile::FireSide)return 0;
 int index=WeaponProfileContextIndex(context);if(index<0)return 0;
 WeaponProfileDebug.lastSlot=slot;const WeaponProfile::Reference& ref=WeaponProfiles[index].profile.actions[slot];
 if(ref.mode==WeaponProfile::Off){++WeaponProfileDebug.off;return 0;}
 if(ref.mode==WeaponProfile::Base||!ref.base[0])return slot==WeaponProfile::FirstDeploy?fallback:0;
 if(!mcx_named(context,ref.base,true)){WeaponProfileDebug.reason=30;++WeaponProfileDebug.rejected;return 0;}
 ++WeaponProfileDebug.resolved;return ref.base;
}
static void* McxProfileFlip(void* context,bool toAlt,u32 variant){
 return McxProfileBundle(context,toAlt?WeaponProfile::OpticHipAlt:WeaponProfile::OpticHipBase,variant,
                         toAlt?"ac_variant_hip_to_alt":"ac_variant_hip_to_base");
}

// Only first deployment has an authored lifecycle trigger. Holster is a
// profile-independent display motion, not an animation-list instance.
static bool EquipmentAcceptedFirstInstance(void* context,void* instance);
static bool WeaponProfileLifecycleInstance(void* context,void* instance){
 if(!instance)return false;void* trigger=field<void*>(instance,0xc);if(!trigger)return false;
 const char* name=McxProfileTriggerName(context,WeaponProfile::FirstDeploy,"startup");
 return (name&&trigger==mcx_named(context,name,true))||EquipmentAcceptedFirstInstance(context,instance);
}
