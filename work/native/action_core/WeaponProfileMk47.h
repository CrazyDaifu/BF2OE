#pragma once
#include "WeaponProfileDeploy.h"
// MK47 keeps its native state graph, 30 Hz event clocks, reload mechanism and
// transition direction. Only the selected Play resource can be overridden.
static bool WeaponProfileMk47NativeReverse(void* context,void* trigger,const char* name,u32 mask,u32 priority,float speed){
 return speed==-1.0f&&priority==10000&&trigger&&trigger==mcx_named(context,name,true)&&
     !(field<u32>(context,8)&mask)&&(field<u32>(context,0xc)&mask);
}
static bool WeaponProfileMk47Reversible(void* bundle){
 return !field<u8>(bundle,0x2c)&&!field<u8>(bundle,0x2d)&&RootSingleAnimation(bundle);
}
static void* WeaponProfileMk47Map(void* context,void* bundle,float speed,void* trigger=0,u32 priority=0,
                                 u32* soundChoice=0,WeaponProfile::ActionPlayback* playback=nullptr){
 if(!bundle||WeaponProfileContextIndex(context)!=WeaponProfileIdMk47)return bundle;
 static const char* const nativeNames[]={"deploy","still","run",
  "zoom_normal_still","zoom_normal_run","zoom_still","zoom_run",
  "ac_aim_enter_normal","ac_aim_enter_side"};
 static const u32 slots[]={WeaponProfile::Deploy,WeaponProfile::IdleHip,WeaponProfile::MoveHip,
  WeaponProfile::IdleMain,WeaponProfile::MoveMain,WeaponProfile::IdleSide,WeaponProfile::MoveSide,
  WeaponProfile::MainIn,WeaponProfile::SideIn};
 for(u32 i=0;i<sizeof(slots)/sizeof(slots[0]);i++)if(bundle==mcx_named(context,nativeNames[i])){
  bool reversing=(slots[i]==WeaponProfile::MainIn||slots[i]==WeaponProfile::SideIn)&&speed<0;
  if(reversing&&!WeaponProfileMk47NativeReverse(context,trigger,"root",4,priority,speed))return bundle;
  void* selected=i==0&&trigger?WeaponProfileChooseDeploy(context,trigger,priority,0,nativeNames[0],soundChoice):WeaponProfileBundle(context,slots[i],0,nativeNames[i]);
   if(reversing&&selected&&!WeaponProfileMk47Reversible(selected))selected=nullptr;
   if(playback&&selected&&(slots[i]==WeaponProfile::IdleSide||slots[i]==WeaponProfile::SideIn))
    *playback=WeaponProfilePlayback(context,slots[i]);
   if(playback&&slots[i]==WeaponProfile::SideIn&&priority==10000&&trigger&&trigger==mcx_named(context,"root",true)){
    void* main=WeaponProfileBundle(context,WeaponProfile::MainIn,0,"ac_aim_enter_normal");
    if(!main)main=mcx_named(context,"ac_aim_enter_normal");
    if(main)playback->seconds=field<float>(main,0x1c);
   }
   return selected?selected:bundle;
 }
 if(bundle==mcx_named(context,"ac_aim_transition")){
  // The native SwitchMessageTrigger determines direction for the shared clip.
  bool reversing=speed<0;
  if(reversing&&!WeaponProfileMk47NativeReverse(context,trigger,"ac_aim_mode",16,priority,speed))return bundle;
  if(!reversing&&!(field<u32>(context,8)&16))return bundle;
  void* selected=WeaponProfileBundle(context,WeaponProfile::MainToSide,0,"ac_aim_transition");
   if(!selected||(reversing&&!WeaponProfileMk47Reversible(selected)))return bundle;
   if(playback)*playback=WeaponProfilePlayback(context,WeaponProfile::MainToSide);
   return selected;
 }
 // Reload is selected by the accepted per-transaction timing owner.
 // Do not remap its already selected body on the Play path.

 return bundle;
}
