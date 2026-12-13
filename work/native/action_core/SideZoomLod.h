#pragma once
#include "DefaultSidePolicy.h"
// B420 DefaultZoomComp complete-object vtable+44 is 606980, ret4.
// Manual SIDE borrows the full 1P model only with its own displayed posture.
struct SideLodData {volatile u32 sequence;u32 requests,mapped,requested,chosen,actor,weapon,component,renderer,current,geometry,count;};
extern "C" SideLodData SideLodDebug={0};
enum SideLodMode {SideLodNative,SideLodManual,SideLodHolster,SideLodMechanical};
struct SideLodLease {ActionBareOwner owner;void *actor,*weapon,*component,*renderer;u32 generation,fullLod;SideLodMode mode;bool fromHip;};
static SideLodLease side_lod={};
struct SideLodEmptyReadback {ActionBareOwner owner;void *component,*renderer;u32 scopedLod;};
static SideLodEmptyReadback side_lod_empty={};
static void SideZoomLodForgetEmpty(){
 ActionBareClear(side_lod_empty.owner);side_lod_empty.component=0;
}
static void SideZoomLodRelease(){
 ActionBareClear(side_lod.owner);side_lod.mode=SideLodNative;side_lod.fromHip=false;
}
static bool SideLodOwner(void* complete,void*& a,void*& w,void*& renderer){
 a=local_actor();w=a?inspect_weapon(a):0;void* z=w?field<void*>(w,0x18c):0;renderer=w?field<void*>(w,0x38):0;
 return a&&w&&LocalInfantryAccess::aliveAndControlled(a)&&field<u8>(w,0x1cc)&&z&&complete==(u8*)z-0x10&&
  field<void*>(complete,0)==engine<void*>(0x8f59b8)&&field<void*>(complete,0xc)==w&&field<void*>(z,0)==engine<void*>(0x8f58f8)&&renderer;
}
static u32 SideZoomNativeLod(void* z){void* tpl=field<void*>(z,0x20);return tpl?field<u32>(tpl,0x2c):0;}
static bool SideZoomLodFirstPerson(){
 void* player=LocalInfantryAccess::currentLocalPlayer();
 return PlayerFovAccess::validPlayerFovPath(player)&&method<BoolMethod>(player,0x184)(player);
}
static bool SideZoomDistinctLod(void* z,void* renderer){
 u32 scoped=SideZoomNativeLod(z);
 return scoped&&method<u32 (__thiscall*)(void*)>(renderer,0x70)(renderer)==0&&
        scoped<method<u32 (__thiscall*)(void*)>(renderer,0x80)(renderer);
}
static bool SideZoomLodHasSeparateScope(){
 if(default_side.presentationOnly||!DefaultSideGraphCurrent())return false;
 void* z=DefaultSideZoomComponent(default_side.weapon);
 if(!z||DefaultSideConsumerZoom(z)!=1)return false;
 void* renderer=field<void*>(default_side.weapon,0x38);
 return renderer&&SideZoomDistinctLod(z,renderer)&&SideZoomLodFirstPerson();
}
static bool SideZoomLodSame(void* a,void* w,void* complete,void* renderer){
 return side_lod.mode!=SideLodNative&&side_lod.actor==a&&side_lod.weapon==w&&side_lod.component==complete&&
        side_lod.renderer==renderer&&ActionBareLive(side_lod.owner,a,w);
}
static bool SideZoomLodManualLive(void* z){
 return (side_lod.mode==SideLodMechanical||(side_lod.mode==SideLodManual&&default_side.owns))&&
        side_lod.generation==default_side.generation&&!default_side.presentationOnly&&DefaultSideConsumerZoom(z)==1&&DefaultSideGraphCurrent()&&
        SideZoomLodFirstPerson()&&!SlideSideDefaultOwns();
}
static bool SideZoomLodEmptyShape(u32 scoped,u32 count){return scoped!=2&&count>2;}
static bool SideZoomLodEmptyOwner(void* complete,void* a,void* w,void* renderer,u32 scoped){
 return side_lod_empty.component==complete&&side_lod_empty.renderer==renderer&&
        side_lod_empty.scopedLod==scoped&&ActionBareLive(side_lod_empty.owner,a,w);
}
static bool SideZoomLodReadbackIsFull(void* complete,void* a,void* w,void* renderer,u32 lod){
 if(method<u32 (__thiscall*)(void*)>(renderer,0x70)(renderer)!=0)return false;
 if(!lod)return true;
 if(lod!=2)return false;
 const u32 scoped=SideZoomNativeLod((u8*)complete+0x10);
 return SideZoomLodEmptyOwner(complete,a,w,renderer,scoped)&&
        SideZoomLodEmptyShape(scoped,method<u32 (__thiscall*)(void*)>(renderer,0x80)(renderer));
}
static bool SideZoomLodDisplayedOwner(void* actor,void*& z,void*& w,void*& renderer){
 if(!actor||actor!=local_actor()||!SideZoomLodFirstPerson())return false;
 z=DefaultSideZoomComponent(inspect_weapon(actor));
 void* a=0;
 return z&&SideLodOwner((u8*)z-0x10,a,w,renderer)&&a==actor;
}
static bool SideZoomLodHasDisplayedFullModel(void* actor){
 void *z=0,*w=0,*renderer=0;
 return SideZoomLodDisplayedOwner(actor,z,w,renderer)&&SideZoomLodReadbackIsFull((u8*)z-0x10,actor,w,renderer,
        method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer));
}
static bool SideZoomLodHasDisplayedScopeModel(void* actor){
 void *z=0,*w=0,*renderer=0;
 return SideZoomLodDisplayedOwner(actor,z,w,renderer)&&SideZoomDistinctLod(z,renderer)&&
        method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer)==SideZoomNativeLod(z);
}
static bool SideZoomLodNativeMainPoseCompatible(void* actor){
 void *z=0,*w=0,*renderer=0;
 if(!SideZoomLodDisplayedOwner(actor,z,w,renderer)||!SideZoomDistinctLod(z,renderer))return true;
 return method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer)==SideZoomNativeLod(z);
}
static bool SideZoomLodFullModelSelected(void* renderer){
 const u32 lod=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 return lod==side_lod.fullLod&&SideZoomLodReadbackIsFull(side_lod.component,side_lod.actor,side_lod.weapon,renderer,lod);
}
static bool SideZoomLodHasFullModelPair(void* actor){
 if((side_lod.mode!=SideLodManual&&side_lod.mode!=SideLodMechanical)||side_lod.actor!=actor)return false;
 void *a=0,*w=0,*renderer=0;void* complete=side_lod.component;
 return SideLodOwner(complete,a,w,renderer)&&a==actor&&SideZoomLodSame(a,w,complete,renderer)&&
        SideZoomLodManualLive((u8*)complete+0x10)&&SideZoomLodFullModelSelected(renderer);
}
static bool SideZoomLodMechanicalHud(void* actor){return side_lod.mode==SideLodMechanical&&SideZoomLodHasFullModelPair(actor);}
static bool SideZoomLodUsesHipSource(){
 return side_lod.fromHip&&SideZoomLodHasFullModelPair(default_side.actor);
}
static bool SideZoomLodUsesNativeMain(float phase){
 return phase==1&&SideZoomLodHasSeparateScope();
}
static u32 SideZoomLodWrite(void* complete,void* a,void* w,void* renderer,u32 requested,u32 chosen){
 typedef void (__thiscall* SetLod)(void*,u32);engine<SetLod>(0x606980)(complete,chosen);
 if(!a)return 0xffffffffu;
 ++SideLodDebug.sequence;++SideLodDebug.requests;if(chosen!=requested)++SideLodDebug.mapped;
 SideLodDebug.requested=requested;SideLodDebug.chosen=chosen;SideLodDebug.actor=(u32)a;SideLodDebug.weapon=(u32)w;SideLodDebug.component=(u32)complete;SideLodDebug.renderer=(u32)renderer;
 const u32 geometry=method<u32 (__thiscall*)(void*)>(renderer,0x70)(renderer);
 const u32 count=method<u32 (__thiscall*)(void*)>(renderer,0x80)(renderer);
 const u32 current=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 SideLodDebug.geometry=geometry;SideLodDebug.count=count;SideLodDebug.current=current;++SideLodDebug.sequence;
 // A request for model 0 can resolve to the empty-magazine model. A
 // rejected scope request may also leave an already proven empty model in place.
 const u32 scoped=current==2?SideZoomNativeLod((u8*)complete+0x10):0;
 const bool empty=current==2&&!geometry&&SideZoomLodEmptyShape(scoped,count);
 if(!empty||!SideZoomLodFirstPerson())SideZoomLodForgetEmpty();
 else if(!SideZoomLodEmptyOwner(complete,a,w,renderer,scoped)){
  if(chosen||!ActionBareCapture(side_lod_empty.owner,a,w))SideZoomLodForgetEmpty();
  else {
   side_lod_empty.component=complete;side_lod_empty.renderer=renderer;side_lod_empty.scopedLod=scoped;
  }
 }
 return current;
}
static void SideZoomLodRecordFull(void* renderer,u32 current){
 if(SideZoomLodReadbackIsFull(side_lod.component,side_lod.actor,side_lod.weapon,renderer,current))
  side_lod.fullLod=current;
 else SideZoomLodRelease();
}
// Commit only with the live pair that the hierarchy is about to replace.
static bool SideZoomLodCommitNativeMain(void* actor){
 if(!actor||(side_lod.mode!=SideLodManual&&side_lod.mode!=SideLodMechanical)||side_lod.actor!=actor)return false;
 void *a=0,*w=0,*renderer=0;void* complete=side_lod.component;
 if(!SideLodOwner(complete,a,w,renderer)||a!=actor||!SideZoomLodSame(a,w,complete,renderer))return false;
 void* z=(u8*)complete+0x10;
 if(field<u32>(z,0xc)!=1||!SideZoomLodManualLive(z)||!SideZoomDistinctLod(z,renderer)||
    GenericHolsterDisplayOwns(a,w))return false;
 const u32 scope=SideZoomNativeLod(z);
 const u32 current=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 if(current!=scope){
  if(current!=side_lod.fullLod||!SideZoomLodReadbackIsFull(complete,a,w,renderer,current))return false;
  const u32 actual=SideZoomLodWrite(complete,a,w,renderer,scope,scope);
  if(actual!=scope||!SideZoomDistinctLod(z,renderer)){
   if(SideZoomLodReadbackIsFull(complete,a,w,renderer,actual))side_lod.fullLod=actual;
   return false;
  }
 }
 SideZoomLodRelease();
 return true;
}
static void SideZoomLodDispatch(void* complete,u32 requested,void* caller){
 void *a=0,*w=0,*renderer=0;u32 chosen=requested;
 if(!SideLodOwner(complete,a,w,renderer)){SideZoomLodWrite(complete,0,0,0,requested,requested);return;}
 void* z=(u8*)complete+0x10;
 if((side_lod.mode==SideLodManual||side_lod.mode==SideLodMechanical)&&DefaultSideConsumerZoom(z)!=1&&SideZoomLodSame(a,w,complete,renderer))
  SideZoomLodRelease();
 // B420's delayed zoom LOD call can outlive the zoom it was queued for.
 // Keep its native completion and use the ordinary HIP model selection.
 const bool delayedScopeAfterExit=requested&&caller==engine<void*>(0x606b0a)&&
   !field<u32>(z,0xc)&&!DefaultSideConsumerZoom(z)&&requested==SideZoomNativeLod(z)&&
   SideZoomDistinctLod(z,renderer)&&SideZoomLodFirstPerson();
 const bool manual=SideZoomLodSame(a,w,complete,renderer)&&SideZoomLodManualLive(z);
 const bool held=manual&&SideZoomLodFullModelSelected(renderer);
 if(manual&&!held)SideZoomLodRelease();
 if(GenericHolsterDisplayOwns(a,w)||delayedScopeAfterExit||held)chosen=0;
 const u32 current=SideZoomLodWrite(complete,a,w,renderer,requested,chosen);
 if(held)SideZoomLodRecordFull(renderer,current);
}
extern "C" void* _ReturnAddress(void);
#ifdef _MSC_VER
#pragma intrinsic(_ReturnAddress)
#endif
extern "C" void __fastcall SideZoomLod(void* complete,void*,u32 requested){
 SideZoomLodDispatch(complete,requested,_ReturnAddress());
}
static void SideZoomLodSetMode(void* z,void* a,void* w,void* renderer,SideLodMode mode,bool adoptHip=false){
 void* complete=(u8*)z-0x10;
 bool same=SideZoomLodSame(a,w,complete,renderer);SideLodMode previous=side_lod.mode;
 if(!same||mode==SideLodNative){
  SideZoomLodRelease();
  if(mode==SideLodNative){
   if(same){
    bool aimed=field<u32>(z,0xc)!=0;
    if(!aimed||field<void*>(z,0x20)){u32 lod=aimed?SideZoomNativeLod(z):0;SideZoomLodWrite(complete,a,w,renderer,lod,lod);}
   }
   return;
  }
  if(!ActionBareCapture(side_lod.owner,a,w))return;
  side_lod.actor=a;side_lod.weapon=w;side_lod.component=complete;side_lod.renderer=renderer;
 }
 side_lod.mode=mode;side_lod.generation=default_side.generation;
 if(adoptHip){
  side_lod.fromHip=true;
  SideZoomLodRecordFull(renderer,method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer));
  return;
 }
 if(previous!=SideLodManual||mode!=SideLodManual)side_lod.fromHip=false;
 // With extra LODs the native setter may change its selection based on ammo.
 if(!same||previous!=mode||method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer)!=0||
    method<u32 (__thiscall*)(void*)>(renderer,0x80)(renderer)>2){
  const u32 current=SideZoomLodWrite(complete,a,w,renderer,0,0);
  if(mode==SideLodManual||mode==SideLodMechanical)SideZoomLodRecordFull(renderer,current);
 }
}
// Only a sight transition may borrow the complete model. Main ADS reload
// stays on its authored scoped model, whose optical geometry can be unique.
static bool SideZoomLodShowMechanicalModel(void* actor){
 void *z=0,*w=0,*renderer=0;
 if(actor!=default_side.actor||!SideZoomLodHasSeparateScope()||!SideZoomLodDisplayedOwner(actor,z,w,renderer)||w!=default_side.weapon)return false;
 if(SideZoomLodMechanicalHud(actor))return true;
 SideZoomLodSetMode(z,actor,w,renderer,SideLodMechanical);
 return SideZoomLodHasFullModelPair(actor);
}
static bool SideZoomLodAdoptFullAtLevel(void* z,u32 currentLevel){
 if(!z||default_side.presentationOnly||!default_side.motion.side)return false;
 void *a=0,*w=0,*renderer=0;void* complete=(u8*)z-0x10;
 if(!SideLodOwner(complete,a,w,renderer)||a!=default_side.actor||w!=default_side.weapon)return false;
 if(field<u32>(z,0xc)!=currentLevel||!DefaultSideGraphCurrent()||!SideZoomDistinctLod(z,renderer)||
    !SideZoomLodFirstPerson()||SlideSideDefaultOwns()||GenericHolsterDisplayOwns(a,w))return false;
 const u32 lod=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 if(!SideZoomLodReadbackIsFull(complete,a,w,renderer,lod))return false;
 SideZoomLodSetMode(z,a,w,renderer,SideLodManual,true);
 return side_lod.fromHip;
}
static void SideZoomLodAdoptDisplayedFull(void* z){SideZoomLodAdoptFullAtLevel(z,1);}
// Stock SetZoom may write the scoped model before it returns when the
// template's duration rounds to zero ticks. Capture the full model first.
static bool SideZoomLodObserveZoomRequest(void* complete,u32 level){
 return complete&&level==1&&default_side.owns&&SideZoomLodAdoptFullAtLevel((u8*)complete+0x10,0);
}
static void SideZoomLodFinishZoomRequest(void* complete,bool provisional){
 if(!provisional||side_lod.component!=complete||side_lod.mode!=SideLodManual||!side_lod.fromHip)return;
 void *a=0,*w=0,*renderer=0;
 if(!SideLodOwner(complete,a,w,renderer)||!SideZoomLodSame(a,w,complete,renderer)||
    side_lod.generation!=default_side.generation||field<u32>((u8*)complete+0x10,0xc)!=1||
    !SideZoomLodFullModelSelected(renderer)){
  // Drop only our private lease. The ordinary sync would otherwise issue
  // an extra model write for a request that did not establish this pair.
  SideZoomLodRelease();
 }
}
static void SideZoomLodSync(void* z){
 void *a=0,*w=0,*renderer=0;void* complete=z?(u8*)z-0x10:0;
 if(!complete)return;
 if(!SideLodOwner(complete,a,w,renderer)){
  if(side_lod_empty.component==complete)SideZoomLodForgetEmpty();
  if(side_lod.mode!=SideLodNative&&(side_lod.actor!=a||side_lod.weapon!=w))SideZoomLodRelease();
  return;
 }
 if(side_lod_empty.component&&(side_lod_empty.component!=complete||!SideZoomLodFirstPerson()||
    method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer)!=2||
    !SideZoomLodReadbackIsFull(complete,a,w,renderer,2)))SideZoomLodForgetEmpty();
 if(GenericHolsterDisplayOwns(a,w))SideZoomLodSetMode(z,a,w,renderer,SideLodHolster);
 else if(side_lod.mode!=SideLodNative&&(!SideZoomLodSame(a,w,complete,renderer)||!SideZoomLodManualLive(z)))
  SideZoomLodSetMode(z,a,w,renderer,SideLodNative);
}
// Called after the local hierarchy prepares the pose and before BF2 reads
// the selected 1P model. Only accept the complete model on a proved pose.
// An established pair covers the whole motion until the native MAIN endpoint.
static void SideZoomLodPresent(void* actor,float phase,bool sidePoseReady){
 if(!actor||(side_lod.mode==SideLodNative&&!default_side.owns))return;
 void* weapon=inspect_weapon(actor);void* z=DefaultSideZoomComponent(weapon);
 if(!z)return;
 void *a=0,*w=0,*renderer=0;void* complete=(u8*)z-0x10;
 if(!SideLodOwner(complete,a,w,renderer)||a!=actor)return;
 if(GenericHolsterDisplayOwns(a,w))return;
 const bool current=phase>=0&&phase<=1&&default_side.weapon==w&&default_side.actor==a&&default_side.owns&&
  !SlideSideDefaultOwns()&&SideZoomLodHasSeparateScope();
 const bool verified=current&&(side_lod.mode==SideLodManual||side_lod.mode==SideLodMechanical)&&side_lod.generation==default_side.generation&&
  SideZoomLodSame(a,w,complete,renderer)&&SideZoomLodFullModelSelected(renderer);
 const bool side=(current&&DefaultSidePolicy::FullModelTransitionPhase(phase)&&sidePoseReady)||
  (verified&&phase<1);
 if(side||side_lod.mode!=SideLodNative)SideZoomLodSetMode(z,a,w,renderer,side?SideLodManual:SideLodNative);
}
