#pragma once
#include "AdsFovCurve.h"
namespace AdsFovTiming {
struct State {
 ActionOwnerSession owner;void *player,*view,*zoom,*templ,*kit;
 float phase,delay,hip,ads,duration,target,output;u32 owned,aiming;
};
static State state={0};
struct Request {
 ActionOwnerSession owner;void *player,*view,*zoom,*templ,*kit;
 u32 previous,requested,local,eligible,captured;
 float hip,current,oldTarget,target,duration;
};
static Request* request;
struct Debug {
 u32 abi,size;volatile u32 revision;u32 requests,accepted,started,reversed,applied,completed,canceled,repeated;
 u32 reason,player,actor,weapon,zoom,view,owned,aiming;
 float phase,delay,hip,ads,target,current,duration,dt;
};
}
extern "C" AdsFovTiming::Debug AdsFovTimingDebug={1,sizeof(AdsFovTiming::Debug)};
namespace AdsFovTiming {
enum Reason {None=0,Disabled=1,OwnerChanged=2,OtherTarget=3,Movement=4,Instant=5,InvalidValue=6,Unsupported=7,InputBlocked=8};
static bool movement(){return SlideP1::state.mode==SlideP1::Active||DiveP0::state.active;}
static void clear(u32 reason){
 if(state.owned)++AdsFovTimingDebug.canceled;
 ActionOwnerClear(state.owner);state.player=state.view=state.zoom=state.templ=state.kit=0;
 state.owned=state.aiming=0;AdsFovTimingDebug.owned=0;AdsFovTimingDebug.reason=reason;
}
static void* viewOf(void* player){return method<PtrMethod>(player,0x17c)(player);}
static bool ownerLive(const ActionOwnerSession& owner,void* player,void* view,void* zoom,void* templ,void* kit){
 // Check retained proxies before touching the retained actor/weapon objects.
 if(!NativeIdentityLive(owner.actor,owner.actor.object)||!NativeIdentityLive(owner.weapon,owner.weapon.object))return false;
 void* actor=local_actor();if(actor!=owner.actor.object||!LocalInfantryAccess::aliveAndControlled(actor))return false;
 void* weapon=inspect_weapon(actor);
 if(weapon!=owner.weapon.object||!ActionOwnerLive(owner,actor,weapon)||!field<u8>(weapon,0x1cc))return false;
 return player==LocalInfantryAccess::currentLocalPlayer()&&PlayerFovAccess::validPlayerFovPath(player)&&
  method<PtrMethod>(player,0x44)(player)==actor&&viewOf(player)==view&&view&&
  field<void*>(weapon,0x18c)==zoom&&field<void*>(zoom,0)==engine<void*>(0x8f58f8)&&
  field<void*>(zoom,0x20)==templ&&field<void*>(actor,0x1f0)==kit&&
  engine<BoolMethod>(0x606830)((u8*)zoom-0x10);
}
static bool live(){return state.owned&&ownerLive(state.owner,state.player,state.view,state.zoom,state.templ,state.kit);}
static bool angle(float v){return AdsFovCurve::finite(v)&&v>0&&v<3.2f;}
static bool near(float a,float b){float d=a-b;return d>=-.00002f&&d<=.00002f;}
// Read-only accepted exit phase. Callers must not infer this from the displayed
// angle: the configured delay curve can reach HIP before phase reaches zero.
static bool exitPhase(void* actor,void* weapon,void* player,void* view,void* zoom,float& phase){
 if(!RuntimeConfig.adsFovTimingEnabled||!state.owned||state.aiming||state.owner.actor.object!=actor||
    state.owner.weapon.object!=weapon||state.player!=player||state.view!=view||state.zoom!=zoom||!live()||
    field<u32>(zoom,0xc)!=0||!near(state.target,state.hip)||!near(field<float>(player,0xc0),state.target)||
    !near(field<float>(player,0xc4),state.output)||!(state.phase>=0&&state.phase<=1))return false;
 phase=state.phase;return true;
}
static void begin(Request& r,void* complete,u32 level,bool immediate){
 if(!RuntimeConfig.adsFovTimingEnabled){if(state.owned)clear(Disabled);return;}
 if(ActionCoreFrame.captures&&ActionCoreFrame.facts.inputBlocked){if(state.owned)clear(InputBlocked);return;}
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 void* zoom=(u8*)complete+0x10;
 if(!weapon||field<void*>(weapon,0x18c)!=zoom||field<void*>(complete,0xc)!=weapon||
    field<void*>(zoom,0)!=engine<void*>(0x8f58f8))return;
 r.local=1;r.previous=field<u32>(zoom,0xc);r.requested=level;r.zoom=zoom;
 if(r.previous==level){++AdsFovTimingDebug.repeated;return;}
 ++AdsFovTimingDebug.requests;
 r.player=LocalInfantryAccess::currentLocalPlayer();
 if(!PlayerFovAccess::validPlayerFovPath(r.player)||!LocalInfantryAccess::aliveAndControlled(actor))return;
 r.view=viewOf(r.player);r.templ=field<void*>(zoom,0x20);r.kit=field<void*>(actor,0x1f0);
 r.hip=PlayerFovAccess::resolveNativeFov(r.player,0);r.current=field<float>(r.player,0xc4);r.oldTarget=field<float>(r.player,0xc0);
 if(!angle(r.hip)||!angle(r.current)||!r.templ||!ActionOwnerCapture(r.owner,actor,weapon))return;
 if(!ownerLive(r.owner,r.player,r.view,zoom,r.templ,r.kit)){ActionOwnerClear(r.owner);return;}
 if(!((r.previous==0)!=(level==0))||immediate||movement())return;
 r.eligible=1;
}
// The shared setter still dispatches movement and native exactly once. Capture
// the native resolved target, never an invented zoom target or a render-only FOV.
static void captureFov(void* player,float,float duration){
 Request* r=request;
 if(r&&r->eligible&&r->player==player){r->captured=1;r->target=field<float>(player,0xc0);r->duration=duration;return;}
 if(state.owned&&state.player==player&&(!near(field<float>(player,0xc0),state.target)||!near(field<float>(player,0xc4),state.output)))clear(OtherTarget);
}
static void finish(Request& r){
 if(!r.local||r.previous==r.requested)return;
 // Native notifications can invalidate the weapon during the call. Validate
 // our retained cells before reading the post-call Zoom component.
 if(!ownerLive(r.owner,r.player,r.view,r.zoom,r.templ,r.kit)){clear(OwnerChanged);return;}
 if(field<u32>(r.zoom,0xc)!=r.requested)return; // rejected request cannot start/reverse
 ++AdsFovTimingDebug.accepted;
 if(!r.eligible||!r.captured){clear(Unsupported);return;}
 if(!(AdsFovCurve::finite(r.duration)&&r.duration>0&&r.duration<=30)&&r.duration!=0){clear(InvalidValue);return;}
 if(r.duration==0){clear(Instant);return;}
 if(!angle(r.target)||!near(field<float>(r.player,0xc0),r.target)){clear(OtherTarget);return;}
 bool aiming=r.requested!=0;
 float ads=aiming?r.target:(live()?state.ads:r.current);
 if(!(ads>0&&ads<r.hip)||(!aiming&&!near(r.target,r.hip))){clear(Unsupported);return;}
 float delay=(float)(RuntimeConfig.adsFovDelayPercent<=75?RuntimeConfig.adsFovDelayPercent:40)/100.0f;
 bool reuse=live()&&state.player==r.player&&state.zoom==r.zoom&&near(state.hip,r.hip)&&near(state.ads,ads)&&near(state.delay,delay)&&near(state.output,r.current);
 float phase=reuse?state.phase:AdsFovCurve::inverse(r.current,delay,r.hip,ads);
 bool reversed=reuse&&state.aiming!=(u32)aiming;
 ActionOwnerClear(state.owner);state.owner=r.owner;ActionOwnerSession empty={0};r.owner=empty;
 state.player=r.player;state.view=r.view;state.zoom=r.zoom;state.templ=r.templ;state.kit=r.kit;
 state.phase=phase;state.delay=delay;state.hip=r.hip;state.ads=ads;state.duration=r.duration;state.target=r.target;
 state.output=r.current;state.owned=1;state.aiming=aiming;
 ++AdsFovTimingDebug.started;if(reversed)++AdsFovTimingDebug.reversed;
}
static bool tick(void* player,float dt){
 if(state.owned&&state.player!=LocalInfantryAccess::currentLocalPlayer())clear(OwnerChanged);
 if(!state.owned||player!=state.player)return false;
 AdsFovTiming::Debug& d=AdsFovTimingDebug;++d.revision;
 bool ok=true;
 if(!RuntimeConfig.adsFovTimingEnabled){clear(Disabled);ok=false;}
 else if(ActionCoreFrame.captures&&ActionCoreFrame.facts.inputBlocked){clear(InputBlocked);ok=false;}
 else if(!live()||((field<u32>(state.zoom,0xc)!=0)!=(state.aiming!=0))){clear(OwnerChanged);ok=false;}
 else if(movement()){clear(Movement);ok=false;}
 else if(!near(field<float>(player,0xc0),state.target)||!near(field<float>(player,0xc4),state.output)){clear(OtherTarget);ok=false;}
 else if(!(AdsFovCurve::finite(dt)&&dt>=0&&dt<=30)){clear(InvalidValue);ok=false;}
 if(ok){
  float old=state.phase;state.phase=AdsFovCurve::advance(old,state.aiming!=0,dt,state.duration);
  state.output=AdsFovCurve::sample(state.phase,state.delay,state.hip,state.ads);
  *(float*)((u8*)player+0xc4)=state.output;++d.applied;
  if(old!=state.phase&&(state.phase==0||state.phase==1))++d.completed;
  d.reason=None;d.player=(u32)player;d.actor=(u32)state.owner.actor.object;d.weapon=(u32)state.owner.weapon.object;
  d.zoom=(u32)state.zoom;d.view=(u32)state.view;d.owned=1;d.aiming=state.aiming;
  d.phase=state.phase;d.delay=state.delay;d.hip=state.hip;d.ads=state.ads;
  d.target=state.target;d.current=state.output;d.duration=state.duration;d.dt=dt;
 }
 ++d.revision;return ok;
}
}
extern "C" bool __cdecl AdsFovTimingTick(void* player,float dt){return AdsFovTiming::tick(player,dt);}
#ifndef ADS_FOV_TIMING_FIXTURE
// 005025A1: ESI=Player, dt=[EBP+8], x87 stack empty. Preserve flags/GPRs;
// native fallback replays the displaced FLD and continues at 005025A7.
extern "C" __declspec(naked) void AdsFovUpdateHook(){
 __asm {
  pushfd
  pushad
  push dword ptr [ebp+8]
  push esi
  call AdsFovTimingTick
  add esp,8
  test al,al
  jz native_fov
  popad
  popfd
  push eax
  mov eax,fs:[30h]
  mov eax,[eax+8]
  add eax,0102625h
  xchg eax,[esp]
  ret
 native_fov:
  popad
  popfd
  fld dword ptr [esi+0c4h]
  push eax
  mov eax,fs:[30h]
  mov eax,[eax+8]
  add eax,01025a7h
  xchg eax,[esp]
  ret
 }
}
#endif
