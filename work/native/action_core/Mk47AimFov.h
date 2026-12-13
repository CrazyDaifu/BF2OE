#pragma once
#include "DefaultSidePolicy.h"
// Reuse the ordinary SIDE projection math, not a second native zoom factor.
static float DefaultSideRatio(float,float);
static bool Mk47AimFovScope(void* weapon,void* context){
 return WeaponProfileContextIndex(context)==WeaponProfileIdMk47&&WeaponProfileAimEnabled(weapon,context);
}
static void Mk47AimMapFov(void* player,void* weapon,void* context,void* zoom,u32 level,float& target){
 // The authored bit 16 means SIDE. MAIN and zero/hip setter inputs remain
 // native, including an exit setter before its zoom level is committed.
 if(!level||target==0||!(field<u32>(context,8)&16))return;
 float native;if(!AimFovFactor(zoom,level,native))return;
 if(AimProfileSideFov(weapon,native,target))return;
 float hip=PlayerFovAccess::resolveNativeFov(player,0),main=PlayerFovAccess::resolveNativeFov(player,native);
 float magnification=DefaultSideRatio(hip,main);if(!(magnification>0&&magnification<=1000))return;
 // Fixed dedicated MK47 policy; do not change the generic SIDE setting/ABI.
 float mapped=UnifiedMagnifiedFov(hip,DefaultSidePolicy::Magnification(magnification,1500));
 if(mapped>0)target=mapped;
}
