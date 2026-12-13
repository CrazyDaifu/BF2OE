#pragma once
#include "NativeIdentityCell.h"
// CaptureActionCore runs before AimModeMemory; retain cells independently.
typedef NativeIdentityCell ActionFrameCell;
static void ActionFrameCellClear(ActionFrameCell& s){NativeIdentityClear(s);}
static bool ActionFrameCellRefresh(ActionFrameCell& s,void* object){
 void* canonical=object?field<void*>(object,0x7c):0;u32 id=object?field<u32>(object,0x10):0;
 if(s.object==object&&s.proxy==canonical&&s.id==id&&(!object||(s.proxy&&field<void*>(s.proxy,4)==object)))return false;
 bool changed=s.object||object;ActionFrameCellClear(s);
 if(object)NativeIdentityCapture(s,object);return changed;
}
static ActionFrameCell action_frame_actor={0},action_frame_weapon={0};
static bool ActionFrameIdentityScan(void* ring,void* packet,bool& actorChange,bool& weaponChange){
 void* actor=ring&&packet&&!field<u32>(ring,0x38)?local_actor():0;void* weapon=0;
 if(actor){void* control=(u8*)actor+0x154;void* vt=field<void*>(control,0);if(vt&&field<void*>(vt,0x74)){typedef void* (__thiscall* Current)(void*,u32);weapon=method<Current>(control,0x74)(control,0);}}
 actorChange=ActionFrameCellRefresh(action_frame_actor,actor);weaponChange=ActionFrameCellRefresh(action_frame_weapon,weapon);return actorChange||weaponChange;
}
