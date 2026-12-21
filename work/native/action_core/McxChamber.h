#pragma once
#include "AmmoProfilePolicy.h"
#include "WeaponTemplateName.h"
// Local finite-magazine chamber retention, independent of weapon/action names.
// Legacy MCX symbols/config key are retained for patch and settings compatibility.
static bool RoundAmmoTryCanReload(void* complete,bool& allowed);
#define McxChamberMode (RuntimeConfig.mcxChamberEnabled)
struct McxChamberReceipt {void *actor,*weapon,*ammo,*temp;u32 cap,initial,start,commit,end,reserve,accepted,applied,begin,count;};
static McxChamberReceipt mcx_chamber={0};
static ActionOwnerSession mcx_chamber_owner={0};
struct McxChamberDebugData {volatile u32 captures,accepted,filled,denied,capacity,initial,result,ammo,commit,end,fullDenied,topupAllowed;};
extern "C" McxChamberDebugData McxChamberDebug={0};
extern "C" u32 __cdecl WeaponProfileCrawlMode(void* weapon){
 if(!AmmoProfile::crawlOverrides)return WeaponProfile::CrawlInherit;
 u32 n=0;const char* name=WeaponProfileTemplateName(weapon,n);
 return name?AmmoProfile::LookupCrawl(name,n):WeaponProfile::CrawlInherit;
}
static bool WeaponProfileAdsReloadAllowed(void* weapon){
 if(!AmmoProfile::adsReloadDisabled)return true;
 u32 n=0;const char* name=WeaponProfileTemplateName(weapon,n);
 return !name||AmmoProfile::AdsReloadAllowed(name,n);
}
static u32 WeaponProfileSideZoomFovMilli(void* weapon){
 if(!AmmoProfile::count)return WeaponProfile::SideZoomFovUnconfigured;
 u32 n=0;const char* name=WeaponProfileTemplateName(weapon,n);
 return name?AmmoProfile::LookupSideZoomFovMilli(name,n):WeaponProfile::SideZoomFovUnconfigured;
}
static unsigned AmmoProfileWeaponMode(void* weapon){
 u32 n=0;const char* p=WeaponProfileTemplateName(weapon,n);
 return p?AmmoProfile::Lookup(p,n):WeaponProfile::ChamberDefault;
}
static bool McxChamberScope(void* a,void*& actor,void*& w,void*& temp,u32& cap,u32& begin,u32& count){
 actor=local_actor();w=actor?inspect_weapon(actor):0;
 if(!McxChamberMode||!actor||!LocalInfantryAccess::aliveAndControlled(actor)||!w||
    field<void*>(actor,0x1f4)||field<u32>(actor,0x2b8)||!field<u8>(w,0x1cc)||reload_ammo(w)!=a||melee_for(actor)==w)return false;
 // Native GenericFireArm interface and known projectile fire components only.
 // SingleFireComp also serves knives: finite magazine checks below are mandatory.
 void* vt=field<void*>(w,0);if(!vt||!field<void*>(vt,0xc))return false;
 typedef void* (__thiscall* Query)(void*,u32);
 if(method<Query>(w,0xc)(w,*engine<u32*>(0x91c3dc))!=(u8*)w+0x170)return false;
 void* fire=field<void*>(w,0x184);
 if(!fire||field<void*>(fire,-4)!=w||
    (field<void*>(fire,0)!=engine<void*>(0x8f4fb0)&&field<void*>(fire,0)!=engine<void*>(0x8f52a0)))return false;
 temp=field<void*>(a,0x4c);
 // B420 622080/622FD7: type zero replaces a magazine; other types add one round.
 // Infinite-magazine and non-magazine components remain completely native.
 if(!temp||field<u32>(temp,0x3c)||field<int>(temp,0x34)<1)return false;
 cap=field<u32>(temp,0x38);begin=field<u32>(a,8);u32 end=field<u32>(a,12);
 bool eligible=AmmoProfile::Eligible(McxChamberMode,AmmoProfileWeaponMode(w),cap,
    RuntimeConfig.chamberCapacityThreshold,RuntimeConfig.chamberCapacityMaximum);
 if(!eligible||!begin||(begin&3)||end<=begin||end-begin>1024||((end-begin)&3))return false;
 count=(end-begin)/4;return true;
}
static void McxChamberCapture(void* actor,void* w,void* a,u32 start){
 if(!actor||actor!=local_actor()||!w||inspect_weapon(actor)!=w||reload_ammo(w)!=a)return;
 mcx_chamber.actor=0;ActionOwnerClear(mcx_chamber_owner);
 if(!McxChamberMode||!ActionOwnerCapture(mcx_chamber_owner,actor,w))return;
 void *local,*weapon,*temp;u32 cap,begin,count;if(!McxChamberScope(a,local,weapon,temp,cap,begin,count))return;
 mcx_chamber.actor=0;u32 initial=*(u32*)begin;
 if(actor!=local||w!=weapon||field<u32>(a,0x3c)>2||!initial||initial>cap||count<2||!field<u32>(a,0x34))return;
 McxChamberReceipt& r=mcx_chamber;r.actor=actor;r.weapon=w;r.ammo=a;r.temp=temp;r.cap=cap;r.initial=initial;r.start=start;r.reserve=field<u32>(a,0x34);r.accepted=r.applied=0;r.begin=begin;r.count=count;
 ++McxChamberDebug.captures;McxChamberDebug.capacity=cap;McxChamberDebug.initial=initial;McxChamberDebug.ammo=(u32)a;
}
static void McxChamberAccepted(){
 McxChamberReceipt& r=mcx_chamber;if(!r.actor)return;
 void *actor,*w,*temp;u32 cap,begin,count;
 if(!ActionOwnerLive(mcx_chamber_owner,r.actor,r.weapon)||!McxChamberScope(r.ammo,actor,w,temp,cap,begin,count)||actor!=r.actor||w!=r.weapon||temp!=r.temp||cap!=r.cap||begin!=r.begin||count!=r.count||field<u32>(r.ammo,0x3c)!=3||field<u32>(r.ammo,0x34)+1!=r.reserve){r.actor=0;return;}
 r.commit=field<u32>(r.ammo,0x1c);r.end=field<u32>(r.ammo,0x20);if(r.commit-r.start>r.end-r.start||!r.end||r.end-r.start>100000){r.actor=0;return;}
 r.accepted=1;++McxChamberDebug.accepted;McxChamberDebug.commit=r.commit;McxChamberDebug.end=r.end;
}
// Only our proven optional animation transaction may revise its accepted clock.
static void McxChamberRetime(void* actor,void* w,void* a,u32 start,u32 oldCommit,u32 oldEnd,u32 commit,u32 end){
 McxChamberReceipt& r=mcx_chamber;
 if(r.actor==actor&&r.weapon==w&&r.ammo==a&&r.start==start&&r.accepted&&!r.applied&&
    r.commit==oldCommit&&r.end==oldEnd&&commit-start<=end-start&&end-start<=100000&&
    ActionOwnerLive(mcx_chamber_owner,actor,w)){r.commit=commit;r.end=end;}
}
extern "C" void __cdecl McxChamberAfterFill(void* complete){
 McxChamberReceipt& r=mcx_chamber;void* a=(u8*)complete+16;
 if(!McxChamberMode||!r.actor||!r.accepted||r.applied||a!=r.ammo)return;
 void *actor,*w,*temp;u32 cap,begin,count;typedef u32 (__cdecl* Tick)();u32 tick=engine<Tick>(0x4c4420)();
 if(!ActionOwnerLive(mcx_chamber_owner,r.actor,r.weapon)||!McxChamberScope(a,actor,w,temp,cap,begin,count)||actor!=r.actor||w!=r.weapon||temp!=r.temp||cap!=r.cap||begin!=r.begin||count+1!=r.count||field<u32>(a,0x34)+1!=r.reserve||field<u32>(a,0x3c)!=3||field<u32>(a,0x1c)!=r.commit||field<u32>(a,0x20)!=r.end||tick-r.start<r.commit-r.start||tick-r.start>r.end-r.start||*(u32*)begin!=cap){++McxChamberDebug.denied;r.actor=0;return;}
 *(u32*)begin=cap+1;r.applied=1;++McxChamberDebug.filled;McxChamberDebug.result=cap+1;
}
extern "C" bool __fastcall McxChamberCanReload(void* complete,void*){
 bool roundAllowed=false;if(RoundAmmoTryCanReload(complete,roundAllowed))return roundAllowed;
 typedef bool (__thiscall* Original)(void*);bool native=engine<Original>(0x622b40)(complete);void* a=(u8*)complete+16;
 void *actor,*w,*temp;u32 cap,begin,count;if(!McxChamberScope(a,actor,w,temp,cap,begin,count))return native;
 u32 rounds=*(u32*)begin;if(rounds>=cap+1){++McxChamberDebug.fullDenied;return false;}
 if(rounds==cap&&count>=2&&field<u32>(a,0x34)){++McxChamberDebug.topupAllowed;return true;}return native;
}
#ifndef CHAMBER_HOST_TEST
extern "C" __declspec(naked) void McxChamberRefillHook(){
 __asm {
  pushfd
  pushad
  push esi
  call McxChamberAfterFill
  add esp,4
  popad
  popfd
  mov ecx,[esi+58h]
  test ecx,ecx
  push eax
  mov eax,fs:[30h]
  mov eax,[eax+8]
  lea eax,[eax+222ff5h]
  xchg eax,[esp]
  ret
 }
}

#endif
