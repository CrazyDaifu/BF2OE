#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <cstdint>
typedef unsigned int u32;typedef unsigned char u8;
template<class T> static T& field(void* p,std::ptrdiff_t offset){assert(p);return *reinterpret_cast<T*>((u8*)p+offset);}
template<class T> static T method(void* p,u32 offset){return (T)field<void*>(field<void*>(p,0),offset);}
typedef void* (__thiscall* PtrMethod)(void*);
typedef bool (__thiscall* BoolMethod)(void*);
typedef bool (__thiscall* BusyMethod)(void*,void*,bool);
static u8 actorBytes[0x400],sourceBytes[0x300],targetBytes[0x300],otherBytes[0x300],contextBytes[0x100],playerBytes[0x200],viewBytes[0x100],zoomBytes[0x80],kitBytes[0x80],fireBytes[0x20],fireVtable[0x80],playerVtable[0x200],ammoBytes[0x80];
static u8 listHead[16],listNode[16],instanceBytes[0x50],triggerBytes[0x40],bundleBytes[0x40];
static u8 hudBytes[0x200],selectorBytes[0x200];
static void* currentHud;
static bool nativeWritesSlot;
static void* actor=actorBytes;static void* source=sourceBytes;static void* target=targetBytes;static void* other=otherBytes;static void* context=contextBytes;static void* player=playerBytes;static void* view=viewBytes;static void* zoom=zoomBytes+0x10;
static void* selected;static void* inventory[8];static bool actorAlive,sourceAlive,targetAlive,otherAlive,playerValid,fireBusy,holsterAllowed,holsterReady,holsterLost,holsterLive,zoomAccept,invalidateOnExit,selectionAccept,synchronous;
static unsigned cases,exitCalls,holsterCalls,nativeCalls,reentered,resetCalls;static u32 fixtureNow;
static bool useTimingPhase;static float timingStartPhase;
static bool holsterDepartingSide;
static std::map<void*,unsigned> refs;
static bool objectLive(void* p){return p==actor?actorAlive:p==source?sourceAlive:p==target?targetAlive:p==other?otherAlive:false;}
struct NativeIdentityCell {void* object;void* proxy;u32 id;};
static void NativeIdentityClear(NativeIdentityCell& c){if(c.proxy){assert(refs[c.object]);--refs[c.object];}c={};}
static bool NativeIdentityCapture(NativeIdentityCell& c,void* p){NativeIdentityClear(c);if(!objectLive(p))return false;c={p,p,field<u32>(p,0x10)};++refs[p];return true;}
static bool NativeIdentityLive(const NativeIdentityCell& c,void* p){return objectLive(p)&&c.object==p&&c.proxy==p&&c.id==field<u32>(p,0x10);}
struct ActionOwnerSession {NativeIdentityCell actor,weapon;void *component,*context;};
static void ActionOwnerClear(ActionOwnerSession& owner){NativeIdentityClear(owner.actor);NativeIdentityClear(owner.weapon);owner.component=owner.context=0;}
static bool ActionOwnerCapture(ActionOwnerSession& owner,void* a,void* w){ActionOwnerClear(owner);return NativeIdentityCapture(owner.actor,a)&&NativeIdentityCapture(owner.weapon,w);}
static bool ActionOwnerLive(const ActionOwnerSession& owner,void* a,void* w){return NativeIdentityLive(owner.actor,a)&&NativeIdentityLive(owner.weapon,w);}
#include "equipment_switch_types.generated.hpp"
static EquipmentLifecycleState equipment_lifecycle={};
static EquipmentLifecycleDebugData EquipmentLifecycleDebug={};static EquipmentFirstTrace EquipmentFirstDebug={};static EquipmentSwitchTrace EquipmentSwitchDebug={};static EquipmentCommitTrace EquipmentCommitDebug={};
static struct {u32 equipmentLifecycle,aimMs,adsFovTimingEnabled,adsFovDelayPercent,genericHolsterEnabled;} RuntimeConfig={1,160,1,40,1};
static struct {u32 stage;} generic_holster={};
static struct {u32 captures;struct {u32 inputBlocked;} facts;} ActionCoreFrame={1,{0}};
static struct {u32 latched,down;} aim_state={};static u32 raw_aim,aim_held;static void* aim_cycle_zoom;
static void reset(decltype(aim_state)* s,u32 down,u32,u32){s->latched=0;s->down=down;++resetCalls;}
static u32 clock_ms(){return fixtureNow;}
static void* local_actor(){return actorAlive?actor:0;}
static void* inspect_weapon(void* a){return a==local_actor()?selected:0;}
struct LocalInfantryAccess {static bool aliveAndControlled(void* a){return actorAlive&&a==actor;}static void* currentLocalPlayer(){return playerValid?player:0;}};
namespace PlayerFovAccess {static bool validPlayerFovPath(void* p){return playerValid&&p==player;}static float resolveNativeFov(void*,float){return 1.f;}}
namespace SlideP1 {enum {Active=1};static struct {unsigned mode;}state={};}
namespace DiveP0 {static struct {unsigned active;}state={};}
static void* __fastcall playerActor(void*){return local_actor();}static void* __fastcall playerView(void*){return view;}
static void* GenericHolsterEquipmentContext(void* w){return objectLive(w)&&w==selected?context:0;}
static void* EquipmentContext(void* w){return GenericHolsterEquipmentContext(w);}
static void GenericHolsterClear(){generic_holster.stage=0;holsterLive=false;}
static void GenericHolsterCancel(){GenericHolsterClear();}
static bool GenericHolsterAdmit(void*,void*,void*){return holsterAllowed;}
static bool GenericHolsterBegin(void*,void*,void*,bool departingSide=false){++holsterCalls;holsterDepartingSide=departingSide;if(!holsterAllowed)return false;generic_holster.stage=1;holsterLive=true;return true;}
static bool GenericHolsterLive(){return holsterLive;}
static bool GenericHolsterReady(){return generic_holster.stage&&holsterReady;}
static bool GenericHolsterLost(){return !generic_holster.stage||holsterLost;}
static bool __fastcall nativeFireBusy(void*){return fireBusy;}
static bool __fastcall nativeBusy(void*,void*,bool){return fireBusy;}
static bool __fastcall nativeZoomActive(void*){return true;}
static bool EquipmentSwitchDefer(void*,void*,u32,u32);
static void __fastcall nativeSelect(void*,void*,void* w,u32){++nativeCalls;const u32 slot=w==target?2u:3u;if(!EquipmentSwitchDefer((u8*)actor+0x15c,w,slot,0))++reentered;else assert(false);if(selectionAccept){selected=w;if(nativeWritesSlot)field<u32>(actor,0x1e0)=slot;}}
template<class T> static T engine(u32 address){if(address==0x5a9280)return (T)nativeSelect;if(address==0x5e0510)return (T)nativeBusy;if(address==0x606830)return (T)nativeZoomActive;if(address==0xa10890)return (T)&currentHud;return (T)(std::uintptr_t)address;}
#include "GenericHolsterFireIdle.h"
static struct {void* actor;void* weapon;u32 animationUsed,delayUsed,returning;} quick_equip={};
static struct {u32 launched;void* fire;} quick_attack={};
static bool quick_equip_valid(){return quick_equip.actor!=0;}static bool quick_attack_valid(){return false;}
static bool EquipmentSelectingSynchronously(void*){return synchronous;}
static void EquipmentClearPending();
static void EquipmentCancelOwned(EquipmentPhase& p){if(p.generic)GenericHolsterCancel();}
static bool EquipmentPrepare(void* a){if(!a||!actorAlive){EquipmentClearPending();return false;}return RuntimeConfig.equipmentLifecycle!=0;}
static void* EquipmentFindInstance(EquipmentPhase&){return 0;}static bool EquipmentFinished(void*,void*){return false;}
static bool EquipmentFirstOwned(EquipmentPhase&){return false;}
static EquipmentDrawRecord* EquipmentRecord(void*){return 0;}
static void ReloadZoomUserExit(void*){}
static void EquipmentDeploySoundTick(){}
static void fixtureAcceptFovExit();
static void reconcile(void* z,bool notify){assert(notify);++exitCalls;if(zoomAccept){field<u32>(z,0xc)=0;field<float>(player,0xc0)=1;if(useTimingPhase)fixtureAcceptFovExit();}if(invalidateOnExit)sourceAlive=false;}
#include "DefaultSidePolicy.h"
static struct {bool presentationOnly,owns;DefaultSidePolicy::State motion;} default_side={};
static bool GenericHolsterDisplayOwns(void* a,void* w){return holsterLive&&a==actor&&w==source;}
#include "equipment_switch_functions.generated.hpp"
#define ADS_FOV_TIMING_FIXTURE
#include "AdsFovTiming.h"
static void fixtureAcceptFovExit(){
 AdsFovTiming::clear(AdsFovTiming::None);auto& s=AdsFovTiming::state;assert(ActionOwnerCapture(s.owner,actor,source));
 s.player=player;s.view=view;s.zoom=zoom;s.templ=field<void*>(zoom,0x20);s.kit=field<void*>(actor,0x1f0);
 s.phase=timingStartPhase;s.delay=.4f;s.hip=s.target=1;s.ads=.6f;s.duration=1;s.output=field<float>(player,0xc4);s.owned=1;s.aiming=0;
}
static void fixturePhase(float value){auto& s=AdsFovTiming::state;s.phase=value;s.output=AdsFovCurve::sample(value,s.delay,s.hip,s.ads);field<float>(player,0xc4)=s.output;}
static void packetInput(void* packet,bool down=false){raw_aim=aim_held=down?1:0;if(packet)field<float>(packet,31*4)=down?1.f:0.f;EquipmentMaintain(packet);}
static void clean(){AdsFovTiming::clear(AdsFovTiming::None);EquipmentClearPending();NativeIdentityClear(equipment_lifecycle.actorOwner);NativeIdentityClear(equipment_lifecycle.kitOwner);for(auto& r:equipment_lifecycle.records)NativeIdentityClear(r.owner);equipment_lifecycle={};for(auto r:refs)assert(r.second==0);refs.clear();}
static void setup(){clean();++cases;
 std::memset(actorBytes,0,sizeof(actorBytes));std::memset(sourceBytes,0,sizeof(sourceBytes));std::memset(targetBytes,0,sizeof(targetBytes));std::memset(otherBytes,0,sizeof(otherBytes));std::memset(contextBytes,0,sizeof(contextBytes));std::memset(playerBytes,0,sizeof(playerBytes));std::memset(viewBytes,0,sizeof(viewBytes));std::memset(zoomBytes,0,sizeof(zoomBytes));std::memset(fireBytes,0,sizeof(fireBytes));std::memset(fireVtable,0,sizeof(fireVtable));std::memset(playerVtable,0,sizeof(playerVtable));std::memset(ammoBytes,0x35,sizeof(ammoBytes));
 actorAlive=sourceAlive=targetAlive=otherAlive=playerValid=holsterAllowed=zoomAccept=selectionAccept=true;fireBusy=holsterReady=holsterLost=holsterLive=invalidateOnExit=synchronous=false;
 currentHud=nullptr;nativeWritesSlot=false;quick_equip={};
 exitCalls=holsterCalls=nativeCalls=reentered=resetCalls=0;fixtureNow=1000;selected=source;RuntimeConfig.equipmentLifecycle=1;RuntimeConfig.adsFovTimingEnabled=1;RuntimeConfig.genericHolsterEnabled=1;raw_aim=aim_held=1;aim_state.latched=1;generic_holster.stage=0;ActionCoreFrame.facts.inputBlocked=0;useTimingPhase=false;timingStartPhase=1;holsterDepartingSide=false;
 EquipmentLifecycleDebug={};EquipmentFirstDebug={};EquipmentSwitchDebug={};EquipmentCommitDebug={};
 field<u32>(actor,0x10)=11;field<u32>(source,0x10)=12;field<u32>(target,0x10)=13;field<u32>(other,0x10)=14;
 for(void* w:{source,target,other}){field<u8>(w,0x1cc)=1;field<void*>(w,0x18c)=zoom;}
 field<void*>((u8*)actor+0x15c,0)=engine<void*>(0x8e7ea0);inventory[2]=target;inventory[3]=other;
 field<u32>((u8*)actor+0x15c,0xa0)=(u32)inventory;field<u32>((u8*)actor+0x15c,0xa4)=(u32)(inventory+8);field<void*>(actor,0x1f0)=kitBytes;
 field<void*>(zoom,0)=engine<void*>(0x8f58f8);field<void*>(zoom,-4)=source;field<void*>(zoom,0x20)=bundleBytes;field<u32>(zoom,0xc)=1;
 field<void*>(player,0)=playerVtable;field<void*>(playerVtable,0x44)=(void*)playerActor;field<void*>(playerVtable,0x17c)=(void*)playerView;field<float>(player,0xc0)=.6f;field<float>(player,0xc4)=.6f;
 field<void*>(source,0x184)=fireBytes;field<void*>(source,0x194)=ammoBytes;field<void*>(fireBytes,0)=fireVtable;field<void*>(fireVtable,0x6c)=(void*)nativeFireBusy;
 equipment_lifecycle.actor=actor;equipment_lifecycle.kit=kitBytes;assert(NativeIdentityCapture(equipment_lifecycle.actorOwner,actor));}
static bool request(void* w=target,u32 slot=2){return EquipmentSwitchDefer((u8*)actor+0x15c,w,slot,0);}
static void fixtureSelector(){
 std::memset(hudBytes,0x35,sizeof(hudBytes));std::memset(selectorBytes,0x69,sizeof(selectorBytes));
 currentHud=hudBytes;nativeWritesSlot=true;
 field<void*>(hudBytes,0)=engine<void*>(0x926130);field<void*>(hudBytes,0x148)=selectorBytes;
 field<void*>(selectorBytes,0)=engine<void*>(0x933748);
 field<u32>(selectorBytes,0xc)=1;field<u32>(selectorBytes,0x14)=3;
 const u32 slots[]={2,7,3};
 for(u32 i=0;i<3;++i){field<u32>(selectorBytes,0x34+0x14*i)=slots[i];field<u8>(selectorBytes,0x38+0x14*i)=1;}
 field<u32>(actor,0x1e0)=7;
 field<u32>(zoom,0xc)=0;field<float>(player,0xc0)=field<float>(player,0xc4)=1;
}
static void playback(bool active=true,bool looping=false,float time=.5f){
 std::memset(listHead,0,sizeof(listHead));std::memset(listNode,0,sizeof(listNode));std::memset(instanceBytes,0,sizeof(instanceBytes));std::memset(triggerBytes,0,sizeof(triggerBytes));std::memset(bundleBytes,0,sizeof(bundleBytes));
 field<void*>(context,0x60)=listHead;field<u32>(context,0x64)=1;field<void*>(listHead,0)=listNode;field<void*>(listNode,0)=listHead;field<void*>(listNode,8)=instanceBytes;field<void*>(instanceBytes,8)=bundleBytes;field<void*>(instanceBytes,0xc)=triggerBytes;field<float>(instanceBytes,0x10)=time;field<float>(instanceBytes,0x28)=1;field<u8>(instanceBytes,0x34)=active;field<void*>(triggerBytes,0)=engine<void*>(0x941610);field<u32>(triggerBytes,0x30)=4;field<float>(bundleBytes,0x1c)=1;field<u8>(bundleBytes,0x2b)=looping;}
int main(){u32 packet[70]{};u8 ammoSnapshot[sizeof(ammoBytes)];
 // SIDE has to survive the gap between the zoom-out request and the
 // first cosmetic holster sample. A canceled target cannot keep it alive.
 setup();default_side.owns=true;auto& m=default_side.motion;
 m.initialized=m.side=true;m.phase=m.target=.5f;m.lowering=m.offset=1;
 assert(!DefaultSideSwitchDisplay(actor,source));
 assert(request()&&exitCalls==1&&!holsterCalls&&DefaultSideSwitchDisplay(actor,source));
 default_side.presentationOnly=true;assert(!DefaultSideSwitchDisplay(actor,source));default_side.presentationOnly=false;
 m.side=false;assert(!DefaultSideSwitchDisplay(actor,source));m.side=true;
 for(int i=0;i<5;i++){
  const float last=m.phase;
  assert(DefaultSidePolicy::Advance(m,fixtureNow, false,.2f,16.f)&&m.phase<last&&m.phase>0);
  assert(DefaultSideSwitchDisplay(actor,source));
 }
 targetAlive=false;assert(!DefaultSideSwitchDisplay(actor,source));targetAlive=true;
 field<float>(player,0xc4)=.8f;packetInput(packet,true);
 assert(holsterCalls==1&&DefaultSideSwitchDisplay(actor,source)&&!nativeCalls);
 for(int i=0;i<10;i++)assert(DefaultSidePolicy::Advance(m,fixtureNow,false,.2f,16.f));
 assert(m.phase==0&&m.lowering==0&&m.offset==0);
 EquipmentClearPending();assert(!DefaultSideSwitchDisplay(actor,source));
 default_side={};
 setup();std::memcpy(ammoSnapshot,ammoBytes,sizeof(ammoBytes));assert(request()&&exitCalls==1&&!holsterCalls&&EquipmentAdsSwitchBlocks(zoom));assert(field<u32>(zoom,0xc)==0&&!aim_held&&!aim_state.latched);
 fixtureNow+=5900;packetInput(packet,true);assert(equipment_lifecycle.holster.adsExit==1&&!nativeCalls&&!holsterCalls); // no guessed ADS completion time
 field<float>(player,0xc4)=1;playback();packetInput(packet,true);assert(holsterCalls==1&&!nativeCalls);field<float>(instanceBytes,0x10)=0;field<u32>(context,8)=4;packetInput(packet,true);assert(holsterCalls==1&&equipment_lifecycle.holster.adsExit==2&&!nativeCalls); // overlap starts before mechanical completion, stale bit and reverse endpoint do not hang
 holsterReady=true;packetInput(packet,true);assert(nativeCalls==1&&reentered==1&&selected==target&&!equipment_lifecycle.holster.weapon&&!EquipmentAdsSwitchBlocks(zoom));assert(std::memcmp(ammoSnapshot,ammoBytes,sizeof(ammoBytes))==0);
 setup();assert(request());assert(request(other,3)&&exitCalls==1&&equipment_lifecycle.target==other);field<float>(player,0xc4)=1;holsterReady=true;packetInput(packet);assert(nativeCalls==1&&selected==other);
 setup();assert(request());assert(!request(source,1)&&!equipment_lifecycle.holster.weapon&&!nativeCalls);assert(!refs[target]&&!refs[source]);
 setup();assert(request());packetInput(packet,true);assert(equipment_lifecycle.holster.weapon);packetInput(packet,false);packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&raw_aim==1); // new ADS edge, old held state is not an edge
 setup();assert(request());packetInput(nullptr);assert(!equipment_lifecycle.holster.weapon);
 setup();assert(request());ActionCoreFrame.facts.inputBlocked=1;packetInput(packet);assert(!equipment_lifecycle.holster.weapon);
 setup();assert(request());sourceAlive=false;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());targetAlive=false;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());actorAlive=false;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());view=kitBytes;packetInput(packet);assert(!equipment_lifecycle.holster.weapon);view=viewBytes;
 setup();assert(request());field<void*>(actor,0x1f0)=view;packetInput(packet);assert(!equipment_lifecycle.holster.weapon);
 setup();assert(request());field<float>(player,0xc0)=.7f;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());field<void*>(source,0x18c)=0;packetInput(packet);assert(!equipment_lifecycle.holster.weapon);
 setup();zoomAccept=false;assert(!request()&&!equipment_lifecycle.holster.weapon&&exitCalls==1&&!holsterCalls&&!refs[target]&&!refs[source]);
 setup();invalidateOnExit=true;assert(!request()&&!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();playerValid=false;assert(!request()&&!equipment_lifecycle.holster.weapon&&!holsterCalls&&!exitCalls); // canonical ADS with unproved FOV binding remains native
 setup();field<void*>(zoom,0)=engine<void*>(0x999999);assert(!request()&&!holsterCalls&&!exitCalls);
 setup();fireBusy=true;assert(!request()&&!exitCalls&&!holsterCalls);
 setup();assert(request());fireBusy=true;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!holsterCalls);
 setup();assert(request());fireBusy=true;assert(!request(other,3)&&!equipment_lifecycle.holster.weapon);
 setup();RuntimeConfig.genericHolsterEnabled=0;assert(!request()&&!exitCalls&&!holsterCalls&&!equipment_lifecycle.holster.weapon&&RuntimeConfig.equipmentLifecycle==1);
 setup();field<u32>(zoom,0xc)=0;RuntimeConfig.genericHolsterEnabled=0;assert(!request()&&!holsterCalls&&!equipment_lifecycle.holster.weapon);
 setup();holsterAllowed=false;assert(request()&&!holsterCalls);field<float>(player,0xc4)=1;packetInput(packet);assert(nativeCalls==1&&selected==target&&!equipment_lifecycle.holster.weapon); // Failed presentation admission completes the already-started exit.
 setup();field<u32>(zoom,0xc)=0;field<u32>(context,8)=16;field<float>(player,0xc0)=field<float>(player,0xc4)=1;assert(request()&&!exitCalls&&holsterCalls==1&&!holsterDepartingSide);holsterReady=true;packetInput(packet);assert(nativeCalls==1);
 setup();field<u32>(context,8)=20;assert(request()&&equipment_lifecycle.holster.adsSide&&!holsterCalls);field<u32>(context,8)=0;field<float>(player,0xc4)=.8f;packetInput(packet,true);assert(holsterCalls==1&&holsterDepartingSide);
 setup();field<u32>(context,8)=4;assert(request()&&!equipment_lifecycle.holster.adsSide&&!holsterCalls);field<u32>(context,8)=16;field<float>(player,0xc4)=.8f;packetInput(packet,true);assert(holsterCalls==1&&!holsterDepartingSide);
 setup();field<u32>(zoom,0xc)=0;field<float>(player,0xc0)=1;assert(request()&&exitCalls==0&&!holsterCalls);field<float>(player,0xc4)=1;holsterReady=true;packetInput(packet);assert(nativeCalls==1); // existing manual exit is allowed to finish
 for(unsigned kind=0;kind<4;++kind){setup();assert(request());field<float>(player,0xc4)=1;playback(kind!=0,kind==1,kind==2?1.f:kind==3?0.f:.5f);field<u32>(context,8)=4;holsterReady=true;packetInput(packet);assert(nativeCalls==1);} // inactive / loop / forward and reverse endpoint
 setup();assert(request());field<float>(player,0xc4)=1;playback();field<u32>(context,0x64)=257;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());inventory[2]=0;field<float>(player,0xc4)=1;holsterReady=true;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls);
 setup();assert(request());inventory[2]=0;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls); // membership loss during exit, before FOV endpoint
 setup();assert(request());fixtureNow+=6001;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!holsterCalls); // stalled FOV cancels, never commits on elapsed time
 setup();assert(request());field<float>(player,0xc4)=1;playback();fixtureNow+=6001;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!holsterCalls); // stalled finite playback cancels
 setup();assert(request());field<float>(player,0xc4)=1;packetInput(packet);assert(holsterCalls==1&&equipment_lifecycle.holster.adsExit==2);field<float>(player,0xc0)=.7f;holsterReady=true;packetInput(packet);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls); // a later FOV owner cannot inherit the old HIP receipt
 setup();assert(request());field<float>(player,0xc4)=1;holsterReady=true;selectionAccept=false;packetInput(packet);assert(nativeCalls==1&&EquipmentCommitDebug.rejected==1&&!equipment_lifecycle.holster.weapon&&!refs[target]&&!refs[source]);
 setup();synchronous=true;assert(!request()&&!exitCalls&&!holsterCalls);
 // Native-angle fallback: no visual begin below the actual angular midpoint;
 // holster may finish early, but neither FOV nor mechanical exit may be skipped.
 setup();std::memcpy(ammoSnapshot,ammoBytes,sizeof(ammoBytes));assert(request());field<float>(player,0xc4)=.7999f;packetInput(packet,true);assert(!holsterCalls);
 field<float>(player,0xc4)=.8f;packetInput(packet,true);assert(holsterCalls==1&&equipment_lifecycle.holster.adsExit==1);
 holsterReady=true;packetInput(packet,true);assert(!nativeCalls);field<float>(player,0xc4)=1;playback();packetInput(packet,true);assert(!nativeCalls&&holsterCalls==1);
 field<float>(instanceBytes,0x10)=0;packetInput(packet,true);assert(nativeCalls==1&&holsterCalls==1&&std::memcmp(ammoSnapshot,ammoBytes,sizeof(ammoBytes))==0);
 // Accepted FOV phase takes precedence over angular distance. With delay40,
 // phase .6 is already >50% angular expansion, but has not exited halfway.
 setup();useTimingPhase=true;assert(request()&&equipment_lifecycle.holster.adsProgressKind==1);fixturePhase(.6f);assert(field<float>(player,0xc4)>.8f);packetInput(packet,true);assert(!holsterCalls);
 AdsFovTiming::State beforeQuery;std::memcpy(&beforeQuery,&AdsFovTiming::state,sizeof(beforeQuery));const auto refCounts=refs;float actualPhase=-1;
 assert(AdsFovTiming::exitPhase(actor,source,player,view,zoom,actualPhase)&&actualPhase==.6f);assert(!std::memcmp(&beforeQuery,&AdsFovTiming::state,sizeof(beforeQuery))&&refs==refCounts);
 fixturePhase(.5001f);packetInput(packet,true);assert(!holsterCalls);fixturePhase(.5f);packetInput(packet,true);assert(holsterCalls==1&&!nativeCalls);
 holsterReady=true;packetInput(packet,true);assert(!nativeCalls);fixturePhase(0);playback();packetInput(packet,true);assert(!nativeCalls);field<float>(instanceBytes,0x10)=1;packetInput(packet,true);assert(nativeCalls==1&&holsterCalls==1);
 // A reversed, partly entered ADS normalizes the remaining actual phase,
 // rather than waiting an assumed full ADS duration or restarting the exit.
 setup();useTimingPhase=true;timingStartPhase=.6f;field<float>(player,0xc4)=AdsFovCurve::sample(.6f,.4f,1,.6f);playback();assert(request());fixturePhase(.3001f);packetInput(packet,true);assert(!holsterCalls);fixturePhase(.3f);packetInput(packet,true);assert(holsterCalls==1&&!nativeCalls);holsterReady=true;field<float>(instanceBytes,0x10)=0;packetInput(packet,true);assert(nativeCalls==1&&exitCalls==1);
 // Once captured, loss of the accepted phase does not switch clocks mid-exit.
 setup();useTimingPhase=true;assert(request());AdsFovTiming::clear(AdsFovTiming::Unsupported);field<float>(player,0xc4)=.9f;packetInput(packet,true);assert(!holsterCalls);field<float>(player,0xc4)=1;packetInput(packet,true);assert(holsterCalls==1);
 // A zero angular excursion gives no early midpoint authority. Keep the old
 // complete exit gate when no actual phase is available.
 setup();field<float>(player,0xc4)=1;playback();assert(request());packetInput(packet,true);assert(!holsterCalls);field<float>(instanceBytes,0x10)=0;packetInput(packet,true);assert(holsterCalls==1);
 // The camera can already be at HIP before the native reverse clip contributes.
 // Late publication and forward progress must preserve the completed holster.
 for(unsigned first=0;first<3;++first){
  setup();std::memcpy(ammoSnapshot,ammoBytes,sizeof(ammoBytes));
  field<float>(player,0xc4)=1;
  field<u32>(context,0xc)=4;
  assert(request());
  if(first){
   playback(true,false,first==1?1.f:.95f);
   field<float>(instanceBytes,0x38)=-1;
   if(first==2)field<float>(instanceBytes,0x28)=0;
  }
  packetInput(packet,true);
  auto& pending=equipment_lifecycle.holster;
  assert(pending.adsExit==2&&holsterCalls==1&&!nativeCalls);
  const u32 started=pending.began;
  holsterReady=true;
  playback(true,false,.75f);
  field<float>(instanceBytes,0x38)=-1;
  field<u32>(context,0xc)=0;
  assert(EquipmentAdsPoll(pending)==0);
  fixtureNow+=100;
  packetInput(packet,true);
  assert(pending.adsExit==2&&pending.began==started&&holsterLive&&holsterCalls==1&&exitCalls==1&&!nativeCalls);
  void* expected=target;
  if(first==2){
   assert(request(other,3)&&pending.began==started&&holsterCalls==1&&exitCalls==1);
   expected=other;
  }
  field<float>(instanceBytes,0x10)=.25f;
  packetInput(packet,true);
  assert(pending.adsExit==2&&pending.began==started&&holsterCalls==1&&!nativeCalls);
  field<float>(instanceBytes,0x10)=0;
  packetInput(packet,true);
  assert(nativeCalls==1&&reentered==1&&selected==expected&&!pending.weapon);
  assert(std::memcmp(ammoSnapshot,ammoBytes,sizeof(ammoBytes))==0);
 }
 // The first observed HIP milestone carries one bounded watchdog even if
 // the reverse member continues updating; neither a finished holster nor a
 // late native sample can select while the current ADS poll still waits.
 setup();field<float>(player,0xc4)=1;assert(request());packetInput(packet,true);
 assert(equipment_lifecycle.holster.adsExit==2);
 const u32 lateStarted=equipment_lifecycle.holster.began;
 holsterReady=true;playback(true,false,.8f);field<float>(instanceBytes,0x38)=-1;
 fixtureNow=lateStarted+5999;packetInput(packet,true);
 assert(equipment_lifecycle.holster.adsExit==2&&equipment_lifecycle.holster.began==lateStarted&&!nativeCalls);
 field<float>(instanceBytes,0x10)=.5f;
 fixtureNow=lateStarted+6001;packetInput(packet,true);
 assert(!equipment_lifecycle.holster.weapon&&!generic_holster.stage&&!nativeCalls&&EquipmentLifecycleDebug.canceled==1);
 // A later loss of the confirmed FOV remains a cancellation even after a
 // legitimate stage-two wait, with the original selected item still active.
 setup();field<float>(player,0xc4)=1;assert(request());packetInput(packet,true);
 playback();packetInput(packet,true);assert(equipment_lifecycle.holster.adsExit==2);
 field<float>(player,0xc0)=.7f;assert(EquipmentAdsPoll(equipment_lifecycle.holster)==-1);
 packetInput(packet,true);
 assert(!equipment_lifecycle.holster.weapon&&!generic_holster.stage&&!nativeCalls&&selected==source);
 // Duplicate/replaced targets never restart the visual presentation clock.
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);assert(holsterCalls==1);assert(request()&&request(other,3)&&exitCalls==1&&holsterCalls==1);field<float>(player,0xc4)=1;holsterReady=true;packetInput(packet,true);assert(nativeCalls==1&&selected==other&&holsterCalls==1);
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);packetInput(packet,false);packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!generic_holster.stage&&raw_aim==1); // fresh ADS cancels an overlapping holster
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);sourceAlive=false;packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!generic_holster.stage);
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);fireBusy=true;packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls&&!generic_holster.stage);
 setup();holsterAllowed=false;assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);assert(holsterCalls==1&&equipment_lifecycle.holster.adsHolster==2&&!nativeCalls);field<float>(player,0xc4)=1;packetInput(packet,true);assert(nativeCalls==1&&holsterCalls==1);
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);field<float>(player,0xc0)=.7f;packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls); // extra FOV owner cancels after midpoint too
 setup();assert(request());field<float>(player,0xc4)=.8f;packetInput(packet,true);holsterReady=true;fixtureNow+=6001;packetInput(packet,true);assert(!equipment_lifecycle.holster.weapon&&!nativeCalls); // early-complete visual never commits a stalled exit
 // The phase query rejects unrelated/reversed/modified state without writing.
 setup();useTimingPhase=true;assert(request());float deniedPhase=-1;assert(!AdsFovTiming::exitPhase(actor,other,player,view,zoom,deniedPhase)&&deniedPhase==-1);
 AdsFovTiming::state.aiming=1;assert(!AdsFovTiming::exitPhase(actor,source,player,view,zoom,deniedPhase));AdsFovTiming::state.aiming=0;
 field<float>(player,0xc4)=.8f;assert(!AdsFovTiming::exitPhase(actor,source,player,view,zoom,deniedPhase));packetInput(packet,true);assert(!holsterCalls); // stale displayed output cannot grant half progress
 // A successful ordinary holster may repair the stale row only. Skip previews,
 // uncertain layouts or selection, native rejection, quick and fallback routes.
 for(u32 scenario=0;scenario<13;++scenario){
  setup();fixtureSelector();
  switch(scenario){
   case 1:field<u32>(selectorBytes,0xc)=0;break;
   case 2:field<u32>(selectorBytes,0xc)=2;break;
   case 3:field<u32>(selectorBytes,0x34+2*0x14)=2;break;
   case 4:field<u8>(selectorBytes,0x38)=0;break;
   case 5:field<u32>(selectorBytes,0x34)=4;break;
   case 6:field<void*>(selectorBytes,0)=nullptr;break;
   case 7:selectionAccept=false;break;
   case 8:nativeWritesSlot=false;break;
   case 9:quick_equip.actor=actor;quick_equip.weapon=target;break;
   case 10:holsterLost=true;break;
   case 11:field<u8>(target,0x1cc)=0;break;
   case 12:field<u32>(selectorBytes,0x34+2*0x14)=7;break;
  }
  u8 expected[sizeof(selectorBytes)],hudSnapshot[sizeof(hudBytes)];
  std::memcpy(expected,selectorBytes,sizeof(expected));std::memcpy(hudSnapshot,hudBytes,sizeof(hudSnapshot));
  if(!scenario)field<u32>(expected,0xc)=0;
  assert(request()&&!nativeCalls);
  holsterReady=true;packetInput(packet);
  assert(nativeCalls==1&&!equipment_lifecycle.holster.weapon);
  assert(std::memcmp(expected,selectorBytes,sizeof(expected))==0);
  assert(std::memcmp(hudSnapshot,hudBytes,sizeof(hudSnapshot))==0);
 }
 clean();std::printf("PASS %u production equipment switch scenarios including stale HUD row-only correction\n",cases);
 return 0;
}
