#pragma once
#include "PlaybackInstanceList.h"
static void* RootSingleAnimation(void* bundle);
static void* WeaponProfileChooseAction(void* primary,void* alternate){
 if(!primary)return alternate;
 return alternate&&alternate!=primary&&WeaponVariantIndex(2)==1?alternate:primary;
}
static void* WeaponProfileDeployAlternate(void* context,u32 variant,const char* baseline,void* primary){
 void* bundle=WeaponProfileAlternateBundle(context,WeaponProfile::Deploy,variant,baseline);
 if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||!RootSingleAnimation(bundle))return 0;
 // Ordinary draw inherits the weapon's input-ready deadline. Alternate art
 // needs to fit that same window; first draw tracks its own accepted clip.
 void* clock=primary?primary:mcx_named(context,baseline);
 return clock&&field<float>(bundle,0x1c)==field<float>(clock,0x1c)&&field<u8>(bundle,0x2c)==field<u8>(clock,0x2c)?bundle:0;
}
static void* WeaponProfileChooseDeploy(void* context,void* trigger,u32 priority,u32 variant,const char* baseline,u32* soundChoice=0){
 void* primary=WeaponProfileBundle(context,WeaponProfile::Deploy,variant,baseline);
 void* alternate=WeaponProfileDeployAlternate(context,variant,baseline,primary);
 if(soundChoice){
  int index=primary?-1:WeaponProfileContextIndex(context);
  const bool nativeDefault=index>=0&&WeaponProfiles[index].profile.actions[WeaponProfile::Deploy].mode==WeaponProfile::Base;
  *soundChoice=primary||nativeDefault?0u:3u;
 }
 if(!alternate)return primary;
 if(!primary||primary==alternate||priority>9000){
  void* selected=WeaponProfileChooseAction(primary,alternate);
  if(soundChoice&&selected==alternate&&selected!=primary)*soundChoice=1;
  return selected;
 }
 // Preserve the selected variant when the same native trigger dispatches
 // again before its Bundle retires. High-priority Play clears the old list.
 const auto list=PlaybackInstanceList::Read(context);
 if(!list.head||list.count>256)return primary;
 void* node=field<void*>(list.head,0);void* active=0;
 for(u32 i=0;i<list.count;i++){
  if(!node||node==list.head)return primary;
  void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(!instance)return primary;
  void* bundle=field<void*>(instance,8);
  if((bundle==primary||bundle==alternate)&&field<void*>(instance,0xc)==trigger&&field<u32>(instance,0x3c)==priority&&!active)active=bundle;
 }
 if(node!=list.head)return primary;
 void* selected=active?active:WeaponProfileChooseAction(primary,alternate);
 if(soundChoice&&selected==alternate)*soundChoice=1;
 return selected;
}
