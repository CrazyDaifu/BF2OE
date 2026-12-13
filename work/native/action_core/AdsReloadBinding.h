#pragma once
#include "ActionOwnerSession.h"
static ActionOwnerSession pose_owner={0};
struct AdsReloadBinding {u32 sequence,kind,clock,actor,weapon,context;};
static AdsReloadBinding pose_binding={0};
static bool WeaponProfileAdsReloadAllowed(void* weapon);
static bool AdsReloadEnabledFor(void* weapon){
 return RuntimeConfig.adsReloadEnabled&&weapon&&WeaponProfileAdsReloadAllowed(weapon);
}
static void AdsReloadBindInput(void* ring,void* packet,void* actor){
 pose_binding.actor=pose_binding.weapon=pose_binding.context=0;
 ActionOwnerClear(pose_owner);
 if(!RuntimeConfig.adsReloadEnabled||!ring||!packet||!actor||field<u32>(ring,0x38))return;
 void* w=inspect_weapon(actor);if(!AdsReloadEnabledFor(w))return;
 void* a=reload_ammo(w);void* ac=field<void*>(w,0x1a4);
 if(!a||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||!field<void*>(ac,4))return;
 if(!ActionOwnerCapture(pose_owner,actor,w))return;
 pose_binding.actor=(u32)actor;pose_binding.weapon=(u32)w;pose_binding.context=field<u32>(ac,4);
}
static bool RootOwnerBound(void* actor,void* weapon){return (u32)actor==pose_binding.actor&&(!weapon||(u32)weapon==pose_binding.weapon)&&ActionOwnerLive(pose_owner,actor,weapon?weapon:pose_owner.weapon.object);}
