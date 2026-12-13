#pragma once
#include "BoltShiftGraph.h"
static bool BoltFallbackKeepZoom(void*);
// Consumes only the engine's one-shot post-fire zoom-out event. Native
// DefaultAnimationComp still owns message32, shiftDelay and the busy flag.
// No pending-fire clock, ammunition, animation time, or message is written.
static bool BoltKeepAutoZoom(void* zoom){
 if(!RuntimeConfig.adsReloadEnabled||RuntimeConfig.aimMode>2||!have_input||!zoom||
    (RuntimeConfig.aimMode&&!aim_held)||field<void*>(zoom,0)!=engine<void*>(0x8f58f8)||
    !field<u32>(zoom,0xc)||!bolt_template(zoom))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||!AdsReloadEnabledFor(weapon)||
    field<void*>(zoom,-4)!=weapon||field<void*>(weapon,0x18c)!=zoom||!field<u8>(weapon,0x1cc)||
    field<void*>(actor,0x1f4)||field<u32>(actor,0x2b8)||EquipmentReloadBlockedFor(actor,weapon))return false;
 void* control=(u8*)actor+0x154;void* cv=field<void*>(control,0);
 if(!cv||!field<void*>(cv,0xf8)||method<BoolMethod>(control,0xf8)(control))return false;
 void* ammo=reload_ammo(weapon);void* animation=field<void*>(weapon,0x1a4);
 if(!ammo||field<u32>(ammo,0x3c)>=2||!animation||field<void*>(animation,0)!=engine<void*>(0x8f6ca0))return false;
 void* temp=field<void*>(animation,0x10);void* context=field<void*>(animation,4);
 // 60C290 marks pending +14 from useShiftAnimation at template+10;
 // 60C5A0 starts the real shift and sets +18 to its native tick.
 if(!temp||!field<u8>(temp,0x10)||!field<u32>(temp,0x18)||
    !context)return false;
 void* owner=field<void*>(context,0x48);void* table=owner?field<void*>(owner,4):0;
 void* root=aim_mode_named_object(table,"root");
 if(!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4)return false;
 u32 b=field<u32>(root,0x18),e=field<u32>(root,0x1c);if(!b||e<b||((b|e)&3)||e-b!=8)return false;
 void* trigger=0;void* bundle=0;if(!BoltShiftBranch(*(void**)b,trigger,bundle))return BoltFallbackKeepZoom(weapon);
 if(!field<u8>(animation,0x14)&&!field<u32>(animation,0x18))return false;
 // SIDE needs its independent HIP sample pair. A missing counterpart does
 // not reject ordinary SIDE admission, but may not opt into retained cycling.
 if(DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&default_side.owns&&default_side.weapon==weapon){
  const DefaultSidePair* pair=DefaultSidePairFor(default_side.contract,bundle);
  if(!pair||pair->role!=SideShift)return false;
 }
 return true;
}
