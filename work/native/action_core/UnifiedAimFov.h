#pragma once
// The existing Player setter remains the only final FOV dispatcher. This
// resource adapter maps its target before the accepted Slide/otherwise Dive
// precedence, AdsFovTiming capture and lens observation. No camera writer.
static bool mcx_live(void*);
static bool mcx_fov_scope(void*);
static u32 mcx_variant(void*);
static u32 WeaponProfileSideZoomFovMilli(void*);
struct UnifiedZoomRequest {void* complete;u32 level;};
static const UnifiedZoomRequest* unified_zoom_request;
static bool AimFovBinding(void*& p,void*& a,void*& w,void*& c,void*& z){
 p=LocalInfantryAccess::currentLocalPlayer();a=local_actor();w=a?inspect_weapon(a):0;
 void* ac=w?field<void*>(w,0x1a4):0;c=ac?field<void*>(ac,4):0;z=w?field<void*>(w,0x18c):0;
 return p&&PlayerFovAccess::validPlayerFovPath(p)&&a&&
  LocalInfantryAccess::aliveAndControlled(a)&&w&&field<u8>(w,0x1cc)&&ac&&
  field<void*>(ac,0)==engine<void*>(0x8f6ca0)&&z&&field<void*>(z,0)==engine<void*>(0x8f58f8)&&
  aim_mode_switch_state.actor==a&&aim_mode_switch_state.weapon==w&&aim_mode_switch_state.context==c&&
  aim_mode_switch_state.checked&&aim_mode_switch_state.root&&ActionOwnerLive(aim_switch_owner,a,w)&&
  (!aim_mode_switch_state.authored.context||AuthoredAimCurrent(w,c));
}
static bool AimFovFactor(void* z,u32 level,float& factor){
 if(!level){factor=0;return true;}u32 count=zoom_level_count(z);if(level>=count)return false;
 void* t=field<void*>(z,0x20);u32 b=t?field<u32>(t,0x18):0;if(!b)return false;
 factor=field<float>((void*)b,level*4);return factor==factor&&factor>0&&factor<16;
}
static float UnifiedMagnifiedFov(float base,float magnification){
 if(!(base>.05f&&base<3&&magnification>0))return 0;
 float half=base*.5f,result;
 __asm {fld half
  fptan
  fstp st(0)
  fdiv magnification
  fld1
  fpatan
  fadd st(0),st(0)
  fstp result
 }
 return result;
}
static bool AimProfileSideFov(void* weapon,float main,float& target){
 u32 configured=WeaponProfileSideZoomFovMilli(weapon);
 if(configured==WeaponProfile::SideZoomFovInherit){target=main;return true;}
 if(configured>3000)return false;
 // The native setter interprets zero as the current hip FOV.
 target=(float)configured/1000.0f;
 return true;
}
#include "Mk47AimFov.h"
static void UnifiedAimMapFov(void* player,float& target,float& duration,const void* caller=nullptr){
 // This B420 forced exit sends the native hip target before storing level zero.
 // The still-aimed component must not reinterpret it as an ADS target.
 if(caller==engine<void*>(0x606e63))return;
 if(!(target==target)||target<0||target>=16||!(duration>=0&&duration<=30))return;
 if(SlideP1::state.mode==SlideP1::Active||DiveP0::state.active)return;
 if(DefaultSideMapFov(player,target,duration))return;
 void *p,*a,*w,*c,*z;if(!AimFovBinding(p,a,w,c,z)||player!=p)return;
 u32 level=field<u32>(z,0xc);
 if(unified_zoom_request&&unified_zoom_request->complete==(u8*)z-0x10)level=unified_zoom_request->level;
 if(!level)return;
 if(AuthoredAimCurrent(w,c)){
  if(target!=0&&(field<u32>(c,8)&16)&&WeaponProfileSideZoomFovMilli(w)<=3000)
   AimProfileSideFov(w,target,target);
  return;
 }
 if(Mk47AimFovScope(w,c)){Mk47AimMapFov(p,w,c,z,level,target);return;}
 if(!mcx_fov_scope(c))return;
 bool side=McxM3PresentationSide(c,(field<u32>(c,8)&16)!=0);
 bool alt=mcx_variant(c)!=0;
 if(!side&&!alt)return;
 float base=PlayerFovAccess::resolveNativeFov(p,0);
 float main=alt?UnifiedMagnifiedFov(base,3.0f):target;
 if(!side){if(main>0)target=main;return;}
 float mapped;
 if(AimProfileSideFov(w,main>0?main:target,mapped)){
  if(!target)return; // Preserve a native hip-target write during handover.
 }else if(!((mapped=UnifiedMagnifiedFov(base,1.3f))>0))return;
 target=mapped;duration=.30f;
}
extern "C" void __cdecl AimModeFovHandover(){
 if(DefaultSideFovHandover())return;
 void *p,*a,*w,*c,*z;if(!AimFovBinding(p,a,w,c,z)||!field<u32>(z,0xc))return;
 if(AuthoredAimCurrent(w,c)){
  if(WeaponProfileSideZoomFovMilli(w)>3000)return;
 }else if(!Mk47AimFovScope(w,c)&&!mcx_fov_scope(c))return;
 float native;if(!AimFovFactor(z,field<u32>(z,0xc),native))return;
 SlideP1PlayerFov(p,0,native,.30f);
}
