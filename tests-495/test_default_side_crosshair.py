"""x86 MSVC test of extracted production HUD choices; synthetic objects only.

Optionally execute the focused C# settings/dialog verifier against a built Host.
All outputs stay in --output under the project's temp directory. No game I/O.
"""
from pathlib import Path
import argparse
import json
import os
import re
import shutil
import subprocess


def function(source, signature):
    if source.count(signature) != 1:
        raise ValueError('Unique production signature missing: ' + signature)
    start = source.index(signature); opening = source.index('{', start)
    depth = 1; end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}'); end += 1
    return source[start:end]


PREFIX = r'''
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include "WeaponProfileParser.h"
#include "AmmoProfilePolicy.h"
#include "hud_gui_reference.hpp"
typedef unsigned int u32;
typedef unsigned char u8;
typedef char PointerWidthIsX86[sizeof(void*)==4?1:-1];
static u8 actor[0x1f8], weapon[0x1d0], hud[32], otherHud[32], tpl[224];
static u8 aimContext[80], zoomComplete[64], nativeEventObject[8], weaponFactory[16];
static u8 animation[8];
static void* hudVtable[96];
static void* tplVtable[96];
static void* contextVtable[16];
static void* eventVtable[5];
static void* animationVtable[1], *zoomVtable[1];
static void* currentWeapon=weapon;
static const char testWeaponName[]="fixture_gun";
static void* currentEvents=nativeEventObject;
static u32 authoredHip=0, authoredAds=53, nativeGui=53, nativeCalls=0, lastAlt=0;
static bool genericSide=true, dedicatedSide=false, authoredAim=false, disableSprint=false;
static bool currentAim=true, localZoom=true, acceptMask=true, mcxGraph=false;
static bool liveActor=true, boundProfile=true;
static bool genericAimBinding=false,useLiveReticle=false,reticleOwner=true,completeReticleModel=false,boltReticleModel=false,scopeReticleModel=false;
static u32 pendingReticleLevel=0xffffffffu;
static u32 cachedGui, refreshCalls, handoverStage, maskCalls, checks;
enum {WeaponProfileIdMcx=0,WeaponProfileIdMk47=1};
static int selectedProfile=-1;
static struct {WeaponProfile::Profile profile;u32 status,issued,validated;void* factory;} WeaponProfiles[2];
static struct {void* context;} aim_mode_switch_state={aimContext};
static struct {u32 defaultSideCrosshairEnabled;} RuntimeConfig={1};
struct SideConsumerDebugData {volatile u32 hudHip,hudNative,filtered,lastNativeIndex,lastChosenIndex,movementHip,movementNative;};
static SideConsumerDebugData SideConsumerDebug={0};
template<class T> T& field(void* p,u32 offset){return *reinterpret_cast<T*>(static_cast<u8*>(p)+offset);}
template<class T> T method(void* p,u32 offset){return field<T>(field<void*>(p,0),offset);}
static void check(bool,const char*);
typedef void* (__thiscall* PtrMethod)(void*);
static u32 __fastcall getHip(void*,void*){return authoredHip;}
static u32 __fastcall getAlt(void*,void*){return authoredAds;}
static bool __fastcall getDisable(void*,void*){return disableSprint;}
static u32 __fastcall getNative(void*,void*,u32 alt){++nativeCalls;lastAlt=alt;return nativeGui;}
static void* __fastcall getTemplate(void* h,void*){return static_cast<u8*>(field<void*>(h,8))+0x48;}
static bool __fastcall isLocalZoom(void* z,void*){return z==zoomComplete&&localZoom;}
static void __fastcall notify(void*,void*,u32,u32,void*,void*);
template<class T> T engine(u32 address){
 if(address==0x90ba20)return reinterpret_cast<T>(static_cast<void*>(hudVtable));
 if(address==0x8f6ca0)return reinterpret_cast<T>(static_cast<void*>(animationVtable));
 if(address==0x8f58f8)return reinterpret_cast<T>(static_cast<void*>(zoomVtable));
 if(address==0x615960)return reinterpret_cast<T>(&getHip);
 if(address==0x504ac0)return reinterpret_cast<T>(&getAlt);
 if(address==0x68a480)return reinterpret_cast<T>(&getNative);
 if(address==0x606830)return reinterpret_cast<T>(&isLocalZoom);
 if(address==0x9ff964)return reinterpret_cast<T>(&currentEvents);
 return reinterpret_cast<T>(address);
}
static void* local_actor(){return actor;}
static void* inspect_weapon(void*){return currentWeapon;}
static const char* WeaponProfileTemplateName(void* w,u32& n){n=sizeof(testWeaponName)-1;return w==weapon?testWeaponName:nullptr;}
namespace LocalInfantryAccess {static bool aliveAndControlled(void* a){return a==actor&&liveActor;}}
static int WeaponProfileIndex(void* w){return w==weapon?selectedProfile:-1;}
static int WeaponProfileBinding(void* w,void* context){return boundProfile&&context==aimContext?WeaponProfileIndex(w):-1;}
struct AimModeContract {void* context;};
static bool aim_mode_capability(void* w,AimModeContract& out){out.context=aimContext;return currentAim&&w==currentWeapon;}
static struct {
 bool presentationOnly,nativeOnly,owns;
 struct {bool side;float lowering;} motion;
 struct {void* context;u32 pose;} contract;
 void *actor,*weapon;
 bool hudRefresh,needsSync;
 u32 generation;
} default_side;
static bool mainThread=true,restored=false;
static bool RootAdsSightMainThread(){return mainThread;}
struct {u32 serial;void *skeleton,*sideLodActor;float sideLodPhase;bool sideLodReady,sideLodCommitted;
 void* mainHudWeapon;u32 mainHudGeneration;} display_scope;
namespace DisplayHistory {static struct {bool interrupted;} pending;}
namespace SwimEntryHolster {static void finishPalette(void*){}}
static bool DisplayPoseCanEvaluate(){return true;}
static void DisplayPoseEnd(void*){restored=true;}
static void BoltFallbackCommit(void*,u32){}
static void GestureEnd(void*){}
static void SideZoomLodPresent(void*,float,bool){}
static void DefaultSideRememberModelPose(void*,void*,bool){}
static void DefaultSideRememberSource(void*,bool){}
static bool DefaultSideLive(){return reticleOwner&&liveActor&&currentWeapon&&currentWeapon==default_side.weapon;}
static bool SideZoomLodHasFullModelPair(void* a){return a==actor&&completeReticleModel;}
static bool SideZoomLodMechanicalHud(void* a){return a==actor&&boltReticleModel;}
static bool SideZoomLodHasDisplayedScopeModel(void* a){return a==actor&&scopeReticleModel;}
static void* DefaultSideZoomComponent(void* w){return w?field<void*>(w,0x18c):nullptr;}
static u32 DefaultSideConsumerZoom(void* z){return pendingReticleLevel==0xffffffffu?field<u32>(z,0xc):pendingReticleLevel;}
static bool ActualDefaultSideReticleHud();
static bool DefaultSideReticleHud(){return useLiveReticle?ActualDefaultSideReticleHud():genericSide;}
static bool UnifiedSideHud(){return DefaultSideReticleHud()||dedicatedSide;}
static bool AuthoredAimCurrent(void* w,void* context){return authoredAim&&w==currentWeapon&&context==aimContext;}
static bool AimFovBinding(void*& p,void*& a,void*& w,void*& c,void*& z){
 p=nullptr;a=actor;w=currentWeapon;c=aimContext;z=zoomComplete+0x10;
 return currentAim&&w;
}
static bool DefaultSideFovBinding(void*& p,void*& a,void*& w,void*& c,void*& z){
 return genericAimBinding&&AimFovBinding(p,a,w,c,z);
}
static void* aim_mode_named_object(void*,const char*){return mcxGraph?aimContext:nullptr;}
static bool McxM3HudSide(void*,bool nativeSide){return nativeSide;}
static u32 opticalState=bf2oe_mcx_optic::Unknown;
static u32 McxLensOpticSelection(u32,u32,u32){return opticalState;}
static void __fastcall setSide(void* c,void*,u32 mask){++maskCalls;if(acceptMask)field<u32>(c,8)|=mask;}
static void __fastcall clearSide(void* c,void*,u32 mask){++maskCalls;if(acceptMask)field<u32>(c,8)&=~mask;}
static void aim_mode_sync_entry(){handoverStage=1;}
static void AimModeFovHandover(){check(handoverStage==1,"entry synchronized before FOV handover");handoverStage=2;}
'''

SUFFIX = r'''
static void check(bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"FAIL %s\n",label);std::exit(2);}}
static void __fastcall notify(void* source,void*,u32 eventClass,u32 eventId,void* complete,void* argument){
 check(source==nativeEventObject&&eventClass==2&&eventId==31&&complete==zoomComplete&&!argument,"native SetZoom event shape");
 check(handoverStage==2,"HUD event follows entry synchronization and FOV handover");
 if(useLiveReticle)check(restored&&!default_side.hudRefresh,"notify only after pose restore and consume pending refresh");
 ++refreshCalls;cachedGui=AimModeFilterGuiIndex(SideWeaponHudIndex(hud,0,0));
}
static void reset(){
 std::memset(actor,0,sizeof actor);std::memset(weapon,0,sizeof weapon);std::memset(hud,0,sizeof hud);std::memset(otherHud,0,sizeof otherHud);std::memset(tpl,0,sizeof tpl);
 std::memset(hudVtable,0,sizeof hudVtable);std::memset(tplVtable,0,sizeof tplVtable);
 std::memset(aimContext,0,sizeof aimContext);std::memset(zoomComplete,0,sizeof zoomComplete);std::memset(WeaponProfiles,0,sizeof WeaponProfiles);
 field<void*>(weapon,0x5c)=hud;field<void*>(hud,0)=hudVtable;field<void*>(otherHud,0)=hudVtable;field<void*>(hud,8)=tpl;field<void*>(otherHud,8)=tpl;field<void*>(tpl,0)=tplVtable;
 field<u8>(weapon,0x1cc)=1;field<void*>(weapon,0x1a4)=animation;field<void*>(animation,0)=animationVtable;field<void*>(animation,4)=aimContext;
 field<void*>(weapon,0x18c)=zoomComplete+0x10;field<void*>(zoomComplete,0x10)=zoomVtable;
 field<u32>(zoomComplete,0x1c)=1;
 field<void*>(aimContext,0x48)=weaponFactory;
 for(auto& r:WeaponProfiles){r.status=r.issued=r.validated=1;r.factory=weaponFactory;}
 hudVtable[0x38/4]=reinterpret_cast<void*>(&getNative);
 tplVtable[0x30/4]=reinterpret_cast<void*>(&getHip);tplVtable[0x38/4]=reinterpret_cast<void*>(&getAlt);tplVtable[0x12c/4]=reinterpret_cast<void*>(&getDisable);
 authoredHip=0;authoredAds=53;nativeGui=53;nativeCalls=0;lastAlt=0;genericSide=true;dedicatedSide=false;disableSprint=false;RuntimeConfig.defaultSideCrosshairEnabled=1;currentWeapon=weapon;
 selectedProfile=-1;liveActor=boundProfile=true;authoredAim=false;AmmoProfile::count=0;
 genericAimBinding=useLiveReticle=completeReticleModel=boltReticleModel=scopeReticleModel=false;reticleOwner=true;pendingReticleLevel=0xffffffffu;
 default_side={false,false,true,{true,.55f},{aimContext,0},actor,weapon};
}
static void sideProfile(u32 index){
 WeaponProfile::Profile p={};AmmoProfile::Copy(p.weapon,testWeaponName);p.sideHudIndex=index;
 check(AmmoProfile::StoreProfile("fixture.ini",p),"observed weapon profile stored");
}
static void checkChoice(u32 expected,const char* label,u32 alt=1){
 u8 beforeWeapon[sizeof weapon],beforeHud[sizeof hud],beforeTpl[sizeof tpl];void* beforeHudVtable[96];void* beforeTplVtable[96];
 std::memcpy(beforeWeapon,weapon,sizeof weapon);std::memcpy(beforeHud,hud,sizeof hud);std::memcpy(beforeTpl,tpl,sizeof tpl);
 std::memcpy(beforeHudVtable,hudVtable,sizeof hudVtable);std::memcpy(beforeTplVtable,tplVtable,sizeof tplVtable);
 u32 calls=nativeCalls;check(SideWeaponHudIndex(hud,0,alt)==expected,label);check(nativeCalls==calls+1&&lastAlt==alt,"exactly one native getter with original selection");
 check(!std::memcmp(beforeWeapon,weapon,sizeof weapon)&&!std::memcmp(beforeHud,hud,sizeof hud)&&!std::memcmp(beforeTpl,tpl,sizeof tpl)&&!std::memcmp(beforeHudVtable,hudVtable,sizeof hudVtable)&&!std::memcmp(beforeTplVtable,tplVtable,sizeof tplVtable),"no template/weapon/HUD/vtable mutation");
}
int main(){
 reset();checkChoice(4,"GUI0 generic SIDE default ON");
 nativeGui=0;checkChoice(4,"authored GUI0 may be selected at the real weapon HUD consumer");
 RuntimeConfig.defaultSideCrosshairEnabled=0;checkChoice(0,"explicit OFF retains absent HIP reticle");
 RuntimeConfig.defaultSideCrosshairEnabled=1;nativeGui=53;
 u32 indices[]={4,5,9,52,53,3620,777,0xffffffffu};
 for(u32 i=0;i<sizeof(indices)/sizeof(indices[0]);++i){authoredHip=indices[i];checkChoice(indices[i],"existing nonzero HIP index stays exact");}
 authoredHip=0;disableSprint=true;checkChoice(0,"native sprint hiding has priority");checkChoice(4,"unselected HIP query does not invent sprint hiding",0);
 disableSprint=false;genericSide=false;dedicatedSide=true;checkChoice(0,"dedicated SIDE gets no generic GUI0 fallback");
 authoredHip=5;checkChoice(5,"dedicated authored HIP remains unchanged");
 dedicatedSide=false;authoredHip=0;checkChoice(53,"MAIN or HIP native result untouched");
 genericSide=true;checkChoice(4,"generic SIDE re-entry");genericSide=false;checkChoice(53,"exit does not retain GUI4");
 genericSide=true;currentWeapon=0;checkChoice(53,"missing current weapon cannot receive fallback");currentWeapon=weapon;
 check(SideWeaponHudIndex(otherHud,0,1)==53,"foreign HUD cannot receive fallback");
 check(SideHipHudIndex(0)==0,"upstream zero stays hidden");check(SideHipHudIndex(53)==4,"valid upstream selection follows current HIP fallback");
 check(SideHipHudIndexFrom(0,71,0)==71,"null HUD keeps caller fallback");
 field<void*>(hud,0)=tplVtable;check(SideHipHudIndexFrom(hud,71,0)==71,"unknown HUD class rejected");field<void*>(hud,0)=hudVtable;
 field<void*>(hud,8)=0;check(SideHipHudIndexFrom(hud,71,0)==71,"missing template rejected");field<void*>(hud,8)=tpl;
 tplVtable[0x30/4]=0;check(SideHipHudIndexFrom(hud,71,0)==71,"unknown HIP getter rejected");tplVtable[0x30/4]=reinterpret_cast<void*>(&getHip);
 tplVtable[0x38/4]=0;check(SideHipHudIndexFrom(hud,71,0)==71,"unknown ALT getter rejected");tplVtable[0x38/4]=reinterpret_cast<void*>(&getAlt);
 genericSide=false;check(SideHipHudIndex(53)==0,"invalidated generic state restores original GUI0");
 reset();genericSide=false;selectedProfile=WeaponProfileIdMk47;
 WeaponProfiles[WeaponProfileIdMk47].profile.sideHudIndex=79;
 field<u32>(zoomComplete,0x1c)=0;checkChoice(53,"configured SIDE leaves HIP untouched");
 field<u32>(zoomComplete,0x1c)=1;field<u32>(aimContext,8)=2;authoredHip=4;authoredAds=53;
 checkChoice(53,"configured SIDE leaves native MAIN getter untouched");
 check(AimModeFilterGuiIndex(53)==52,"configured SIDE leaves legacy MAIN presentation untouched");
 field<u32>(aimContext,8)=18;checkChoice(79,"dedicated MK47 SIDE uses its direct numeric index");
 check(AimModeFilterGuiIndex(79)==79,"later GUI filter preserves the custom numeric index");
 nativeGui=0xffffffffu;checkChoice(0xffffffffu,"unrelated unavailable state is preserved");
 authoredHip=authoredAds=0xffffffffu;checkChoice(79,"B420 -1 from a missing authored number permits custom SIDE");
 authoredHip=4;authoredAds=53;nativeGui=53;WeaponProfiles[WeaponProfileIdMk47].validated=0;
 checkChoice(53,"a draw query cannot bind the factory for the first time");
 WeaponProfiles[WeaponProfileIdMk47].validated=1;field<void*>(aimContext,0x48)=nullptr;
 checkChoice(53,"explicit selection requires matching live profile binding");
 field<void*>(aimContext,0x48)=weaponFactory;liveActor=false;checkChoice(53,"explicit selection requires the live local actor");
 liveActor=true;disableSprint=true;nativeGui=0;checkChoice(0,"explicit selection preserves native sprint suppression");
 reset();genericSide=false;selectedProfile=WeaponProfileIdMcx;
 authoredHip=4;authoredAds=3620;nativeGui=4;
 field<u32>(zoomComplete,0x1c)=0;
 checkChoice(4,"hidden MCX SIDE leaves HIP alone");
 field<u32>(zoomComplete,0x1c)=1;nativeGui=3620;
 checkChoice(3620,"hidden MCX SIDE leaves MAIN alone");
 dedicatedSide=true;field<u32>(aimContext,8)=16;
 checkChoice(0,"dedicated MCX SIDE can hide its HUD for a sight texture");
 check(AimModeFilterGuiIndex(0)==0&&
       !bf2oe_hud_gui::distinct_ads(0,authoredHip,authoredAds)&&
       bf2oe_hud_gui::distinct_ads(3620,authoredHip,authoredAds)==3620,
       "hidden SIDE remains hidden through the filter and lens policy");
 check(SideWeaponHudIndex(otherHud,0,1)==3620,"SIDE hide requires the active HUD instance");
 dedicatedSide=false;genericSide=true;sideProfile(0);checkChoice(0,"loaded blank generic SIDE hides instead of default HIP");
 sideProfile(5432);checkChoice(5432,"ordinary generic SIDE can select any native numeric GUI");
 check(AimModeFilterGuiIndex(5432)==5432&&bf2oe_hud_gui::distinct_ads(5432,4,5432)==5432,
       "later GUI filter and lens policy use the actual custom SIDE index");
 AmmoProfile::Reject("fixture.ini");checkChoice(4,"malformed profile retires the generic override");
 sideProfile(5432);disableSprint=true;nativeGui=0;
 checkChoice(0,"SIDE hide preserves native selected sprint hiding");
 disableSprint=false;genericSide=false;field<u32>(aimContext,8)=0;nativeGui=3620;
 checkChoice(3620,"returning from actual SIDE restores MAIN");
 reset();genericSide=false;authoredAim=true;sideProfile(71);
 field<u32>(aimContext,8)=20;checkChoice(71,"authored SIDE uses its configured native index");
 check(LensHudSight(weapon,zoomComplete+0x10)==bf2oe_hud_gui::AuthoredSide,"authored side has separate HUD identity");
 check(LensReticleSight(weapon,zoomComplete+0x10)==bf2oe_hud_gui::NativeAim,"authored side preserves camera routing");
 field<u32>(aimContext,8)=16;
 check(LensHudSight(weapon,zoomComplete+0x10)==bf2oe_hud_gui::AuthoredSide,"side identity survives action bit changes");
 field<u32>(aimContext,8)=4;checkChoice(53,"authored MAIN uses the original ADS index");
 check(LensHudSight(weapon,zoomComplete+0x10)==bf2oe_hud_gui::NativeAim,"authored main restores HUD identity");
 check(AimModeFilterGuiIndex(53)==53,"authored MAIN bypasses the legacy dedicated index filter");
 field<u32>(aimContext,8)=20;authoredAim=false;checkChoice(53,"expired authored binding keeps native HUD");
 reset();genericSide=false;selectedProfile=WeaponProfileIdMk47;
 field<void*>(aimContext,0)=contextVtable;field<u32>(aimContext,8)=2;
 contextVtable[0x2c/4]=reinterpret_cast<void*>(&setSide);contextVtable[0x34/4]=reinterpret_cast<void*>(&clearSide);
 field<void*>(aimContext,0x48)=weaponFactory;field<void*>(weaponFactory,8)=aimContext;
 field<void*>(zoomComplete,0xc)=weapon;field<u32>(zoomComplete,0x1c)=1;
 field<void*>(nativeEventObject,0)=eventVtable;eventVtable[0x10/4]=reinterpret_cast<void*>(&notify);
 hudVtable[0x50/4]=reinterpret_cast<void*>(&getTemplate);
 field<u32>(tpl,0xd8)=53;
 WeaponProfiles[WeaponProfileIdMk47].profile.sideHudIndex=79;
 for(u32 first=0;first<2;++first){
  field<u32>(aimContext,8)=2|(first?16:0);cachedGui=AimModeFilterGuiIndex(SideWeaponHudIndex(hud,0,0));refreshCalls=maskCalls=0;
  check(cachedGui==(first?79u:52u),"MK47 selection on initial ADS mode");
  check(Mk47UsesDirectSideReticle(weapon,zoomComplete+0x10)==(first!=0),"only MK47 SIDE passes its AimPoint through");
  ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
  check(cachedGui==(first?52u:79u)&&refreshCalls==1&&maskCalls==1,"MK47 HUD refreshes exactly once on first switch");
  check(Mk47UsesDirectSideReticle(weapon,zoomComplete+0x10)==(first==0),"reticle permission changes with committed SIDE bit");
  ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
  check(cachedGui==(first?79u:52u)&&refreshCalls==2&&maskCalls==2,"MK47 HUD refreshes exactly once on reverse switch");
  check(Mk47UsesDirectSideReticle(weapon,zoomComplete+0x10)==(first!=0),"reverse switch restores main reticle policy");
  check(field<u32>(aimContext,8)==(2u|(first?16u:0u))&&field<u32>(zoomComplete,0x1c)==1&&field<u32>(tpl,0xd8)==53,"native context and weapon HUD values remain unchanged by notifications");
 }
 check(!Mk47UsesDirectSideReticle(weapon,zoomComplete),"foreign zoom cannot identify this side sight");
 currentAim=false;
 check(!Mk47UsesDirectSideReticle(weapon,zoomComplete+0x10),"expired aim binding cannot identify this side sight");
 currentAim=true;selectedProfile=WeaponProfileIdMcx;
 check(!Mk47UsesDirectSideReticle(weapon,zoomComplete+0x10),"other weapons keep their own lens reticle policy");
 selectedProfile=WeaponProfileIdMk47;
 refreshCalls=0;acceptMask=false;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==0,"unchanged native mode dispatches no notification");
 acceptMask=true;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMcx);
 check(refreshCalls==0,"legacy MCX fallthrough gets no extra notification");
 mcxGraph=true;
 check(AimModeFilterGuiIndex(3620)==((field<u32>(aimContext,8)&16)?4u:3620u),"existing MCX projection rule stays intact");
 check(AimModeFilterGuiIndex(4)==4&&AimModeFilterGuiIndex(0)==0,"ordinary and hidden HUD remain unchanged");
 field<u32>(tpl,0xd8)=0xffffffffu;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==0,"unconfigured weapon without a native alternate GUI has no refresh event");
 sideProfile(79);authoredAds=0xffffffffu;field<u32>(aimContext,8)=2;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==1&&cachedGui==79,"numeric SIDE refreshes even without native alternate GUI");
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==2&&cachedGui==52,"reverse switch refreshes back to native MAIN without alternate GUI");
 refreshCalls=0;
 field<u32>(tpl,0xd8)=53;localZoom=false;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==0,"nonlocal native zoom has no refresh event");
 localZoom=true;currentAim=false;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==0,"stale live aim binding cannot refresh");
 currentAim=true;field<u32>(zoomComplete,0x1c)=0;
 ApplyDedicatedAimSwitchTail(WeaponProfileIdMk47);
 check(refreshCalls==0,"HIP has no refresh event");

 using namespace bf2oe_hud_gui;
 reset();genericSide=false;selectedProfile=WeaponProfileIdMk47;void* currentZoom=zoomComplete+0x10;
 check(LensReticleSight(weapon,currentZoom)==DedicatedMain,"main sight has independent geometry identity");
 field<u32>(aimContext,8)=16;
 check(LensReticleSight(weapon,currentZoom)==0,"MK47 direct SIDE cannot use an aperture");
 selectedProfile=-1;
 check(LensReticleSight(weapon,currentZoom)==NativeAim,"ordinary zoom uses the native sight identity");
 genericSide=true;
 check(LensReticleSight(weapon,currentZoom)==GenericSide,"generic SIDE is distinct from the native sight");
 genericSide=false;selectedProfile=WeaponProfileIdMcx;
 opticalState=bf2oe_mcx_optic::Base;field<u32>(aimContext,8)=0;
 u32 base=LensReticleSight(weapon,currentZoom);
 check(base==McxBaseMain&&sight_matches_optic(base,bf2oe_mcx_optic::Base),"BASE_MAIN matches the geometry selected for BASE");
 field<u32>(aimContext,8)=16;
 check(LensReticleSight(weapon,currentZoom)==base+1,"same MCX glass in side pose changes sight identity");
 opticalState=bf2oe_mcx_optic::Combined;
 u32 combined=LensReticleSight(weapon,currentZoom);
 check(combined!=base&&sight_matches_optic(combined,bf2oe_mcx_optic::Combined)&&
       !sight_matches_optic(combined,bf2oe_mcx_optic::Base)&&
       !sight_matches_optic(NativeAim,bf2oe_mcx_optic::Base),"fresh ALT cannot label a mask built from an old BASE observation");
 opticalState=bf2oe_mcx_optic::Transition;
 check(LensReticleSight(weapon,currentZoom)==0,"moving optical transition supplies no sight proof");
 check(optical_alt(0,53)==53&&distinct_ads(0,0,53)==0&&distinct_ads(73,0,73)==73&&
       !optical_alt(0,4)&&!optical_alt(53,53),"published geometry can coexist with hidden or changing HUD eligibility");

 reset();useLiveReticle=true;genericSide=false;authoredHip=4;nativeGui=0;
 field<u32>(aimContext,4)=1; // Native crouch is visible before SIDE rebuilds its standing contract.
 auto loadLensProfile=[&](const char* profile){
  WeaponProfile::Parser parser;WeaponProfile::Profile parsed{};
  check(parser.Read(profile,(u32)std::strlen(profile),parsed),"lens settings parse");
  AmmoProfile::Copy(parsed.weapon,testWeaponName);
  check(AmmoProfile::StoreProfile("fixture.ini",parsed),"lens settings published with the same weapon owner");
 };
 for(const char* lens: {"Lens.PostProcess 1\n", "Lens.PostProcess 2\n", "Lens.Magnification 1\n"}){
  loadLensProfile(lens);
  checkChoice(4,"a short pose rebind keeps the live generic reticle for thermal, highlight or magnification");
  check(LensReticleSight(weapon,currentZoom)==GenericSide,"the same reticle mode is visible to the lens owner");
 }
 for(const char* lens: {"Lens.PostProcess 1\nHud.crosshair.side\n", "Lens.PostProcess 1\nHud.crosshair.side off\n", "Lens.PostProcess 1\nHud.crosshair.side 0\n"}){
  loadLensProfile(lens);checkChoice(0,"an explicitly hidden SIDE stays hidden while the pose rebinds");
 }
 loadLensProfile("Lens.PostProcess 1\nHud.crosshair.side 79\n");checkChoice(79,"explicit native index wins while pose rebinds");
 loadLensProfile("Lens.PostProcess 1\n");
 disableSprint=true;checkChoice(0,"native sprint hiding still wins");disableSprint=false;
 default_side.motion.side=false;completeReticleModel=true;
 nativeGui=53;
 checkChoice(4,"an outgoing full-model SIDE pose still uses the generic reticle");
 check(LensReticleSight(weapon,currentZoom)==GenericSide,"the lens consumer also keeps the outgoing full-model SIDE role");
 pendingReticleLevel=0;checkChoice(53,"a native zoom exit does not retain SIDE HUD just because the full model is selected");pendingReticleLevel=0xffffffffu;
 completeReticleModel=false;checkChoice(53,"committed native scope restores its original HUD on return");
 scopeReticleModel=true;default_side.motion.side=true;
 checkChoice(53,"a pending SIDE request keeps the native HUD while its scoped model is still displayed");
 check(LensReticleSight(weapon,currentZoom)==NativeAim,"the pending SIDE request keeps the native lens role too");
 scopeReticleModel=false;checkChoice(4,"the newly confirmed complete model can select the SIDE HUD");
 default_side.motion.side=false;
 default_side.owns=false;boltReticleModel=true;
 checkChoice(4,"a confirmed full bolt model keeps the magnified HUD off during ordinary ADS");
 boltReticleModel=false;checkChoice(53,"ending the bolt display restores the native ADS HUD");default_side.owns=true;
 nativeGui=0;default_side.motion.side=true;
 default_side.motion.lowering=0;checkChoice(0,"a lasting graph mismatch restores native when SIDE returns to MAIN");default_side.motion.lowering=.55f;
 default_side.owns=false;checkChoice(0,"SIDE has no reticle continuation without an accepted offset");default_side.owns=true;
 default_side.nativeOnly=true;checkChoice(0,"native-only motion cannot continue a stale reticle");default_side.nativeOnly=false;
 default_side.presentationOnly=true;checkChoice(0,"slide presentation cannot continue a stale manual reticle");default_side.presentationOnly=false;
 reticleOwner=false;checkChoice(0,"the reticle leaves with its owner");reticleOwner=true;
 currentWeapon=nullptr;checkChoice(0,"another selection cannot inherit the reticle");currentWeapon=weapon;
 field<u32>(currentZoom,0xc)=2;checkChoice(0,"native higher zoom remains native");field<u32>(currentZoom,0xc)=1;
 pendingReticleLevel=0;checkChoice(0,"requested exit stops continuation immediately");pendingReticleLevel=0xffffffffu;
 field<u32>(aimContext,4)=0;default_side.motion.lowering=0;
 checkChoice(4,"the newly bound pose selects its reticle during ordinary SIDE entry");

 reset();genericAimBinding=true;handoverStage=2;refreshCalls=0;
 field<void*>(zoomComplete,0xc)=weapon;
 field<void*>(nativeEventObject,0)=eventVtable;eventVtable[0x10/4]=reinterpret_cast<void*>(&notify);
 hudVtable[0x50/4]=reinterpret_cast<void*>(&getTemplate);
 authoredHip=nativeGui=0;authoredAds=0xffffffffu;field<u32>(tpl,0xd8)=authoredAds;
 AimModeNotifyGuiIndex();check(refreshCalls==1&&cachedGui==4,"generic fallback refreshes native GUI even without altGuiIndex");
 genericSide=false;
 AimModeNotifyGuiIndex();check(refreshCalls==2&&cachedGui==0,"generic reverse refresh restores native GUI zero");
 RuntimeConfig.defaultSideCrosshairEnabled=0;genericSide=true;
 AimModeNotifyGuiIndex();check(refreshCalls==2,"disabled fallback cannot trigger a redundant refresh");

 reset();genericAimBinding=useLiveReticle=true;handoverStage=2;refreshCalls=0;
 authoredAds=nativeGui=6000; // independent of the dedicated 53 -> 52 filter
 field<void*>(zoomComplete,0xc)=weapon;field<u32>(tpl,0xd8)=authoredAds;
 hudVtable[0x50/4]=reinterpret_cast<void*>(&getTemplate);
 default_side.motion.side=false;default_side.hudRefresh=true;default_side.generation=12;
 display_scope={42,actor,actor,1,false,true,weapon,12};
 auto finish=[](){restored=false;RootLocalRestore(actor);};
 completeReticleModel=true;finish();
 check(!refreshCalls&&default_side.hudRefresh,"held full pose keeps SIDE");
 completeReticleModel=false;scopeReticleModel=true;
 DisplayHistory::pending.interrupted=true;finish();DisplayHistory::pending.interrupted=false;
 mainThread=false;finish();mainThread=true;
 display_scope.mainHudGeneration=11;finish();display_scope.mainHudGeneration=12;
 currentWeapon=nullptr;finish();currentWeapon=weapon;
 pendingReticleLevel=0;finish();pendingReticleLevel=0xffffffffu;
 default_side.motion.side=true;finish();default_side.motion.side=false;
 default_side.needsSync=true;finish();default_side.needsSync=false;
 localZoom=false;finish();localZoom=true;
 currentEvents=nullptr;finish();currentEvents=nativeEventObject;
 check(!refreshCalls&&default_side.hudRefresh,"failed, reversed or stale handover preserves input fallback");
 finish();
 check(refreshCalls==1&&cachedGui==6000&&!default_side.hudRefresh,"MAIN GUI restored on commit without another input");
 check(LensReticleSight(weapon,currentZoom)==NativeAim,"same-frame MAIN clipping branch");
 finish();check(refreshCalls==1,"no duplicate notification");
 std::printf("{\"scope\":\"SOURCE_EXTRACTED_X86_SYNTHETIC_HUD\",\"checks\":%u,\"passed\":true}\n",checks);return 0;
}
'''


def fixture(source, presentation, runtime, side_input, reload_policy):
    signatures = ('static bool Mk47UsesDirectSideReticle(', 'static u32 LensReticleSight(', 'static u32 LensHudSight(', 'static bool ProfileSideHudIndex(', 'static bool ProfileCrosshairOverride(', 'static u32 SideHipHudIndexFrom(', 'static u32 SideHipHudIndex(', 'extern "C" u32 __fastcall SideWeaponHudIndex(',
                  'extern "C" u32 __cdecl AimModeFilterGuiIndex(', 'static bool AimModeTryNotifyGuiIndex(', 'extern "C" void __cdecl AimModeNotifyGuiIndex(')
    dispatch = function(runtime, 'static void AimModeSwitchInput(void* ring,void* packet,void* actor) {')
    switch_tail = dispatch[dispatch.index('    typedef void (__thiscall* Mask)(void*,u32);'):]
    pending_scope = function(side_input, 'static bool DefaultSidePendingScopeHandoff()')
    reticle = function(side_input, 'static bool DefaultSideReticleHud()').replace('DefaultSideReticleHud', 'ActualDefaultSideReticleHud', 1)
    return (PREFIX + presentation + '\n' + pending_scope + '\n' + reticle + '\n' + '\n'.join(function(source, signature) for signature in signatures)
            + '\n' + function(reload_policy, 'static void RefreshCommittedMainHud(')
            + '\n' + function(reload_policy, 'static void __cdecl RootLocalRestore(')
            + '\nstatic void ApplyDedicatedAimSwitchTail(int profileIndex){\n'
            + '    const bool authored=AuthoredAimCurrent(currentWeapon,aimContext);\n' + switch_tail + SUFFIX)


def vc_environment():
    if os.name != 'nt':
        raise RuntimeError('Windows x86 MSVC is required')
    vswhere = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    root = subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-utf8', '-property', 'installationPath'], text=True, encoding='utf-8').strip()
    vcvars = Path(root) / 'VC/Auxiliary/Build/vcvarsall.bat'
    if not vcvars.is_file():
        raise FileNotFoundError(vcvars)
    env = dict(os.environ, BF2OE_CROSSHAIR_VCVARS=str(vcvars))
    result = subprocess.run('cmd.exe /d /u /c call "%BF2OE_CROSSHAIR_VCVARS%" x86 && set', env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=True)
    captured = {}
    for line in result.stdout.decode('utf-16-le').lstrip('\ufeff').splitlines():
        if '=' in line and not line.startswith('='):
            key, value = line.split('=', 1)
            if key.upper() != 'BF2OE_CROSSHAIR_VCVARS':
                captured[key] = value
    path = next((value for key, value in captured.items() if key.upper() == 'PATH'), None)
    if not path or not any(key.upper() == 'INCLUDE' for key in captured):
        raise RuntimeError('Missing x86 MSVC environment')
    cl = shutil.which('cl.exe', path=path)
    if not cl:
        raise RuntimeError('x86 cl.exe missing')
    return captured, cl


def check_registry(root):
    host = root / 'work/bf2-native'
    r = json.loads((host / 'settings-registry.json').read_text(encoding='utf-8-sig'))
    f = next(f for f in r['fields'] if f['stableKey'] == 'aim-mode-switch.default-crosshair-enabled')
    project = json.loads((host / 'project.json').read_text(encoding='utf-8-sig'))
    assert r['runtimeAbi'] == dict(configVersion=project['NativeConfigVersion'], configBytes=project['NativeConfigBytes'], configWords=project['NativeConfigWords'])
    assert r['counts']['persistedCanonicalKeys'] == project['SettingsKeys'] and r['settingsSemanticsVersion'] == project['SettingsSemanticsVersion']
    assert f['default'] is True and f['type'] == 'bool' and f['persist'] is True
    assert f['nativeEncoding']['offset'] == 672 and f['nativeEncoding']['member'] == 'defaultSideCrosshairEnabled'
    assert f['stableKey'] not in {x['key'] for x in r['fixedFeaturePolicy']['fields']}
    generated = json.loads((host / 'native-config-generated.json').read_text(encoding='utf-8-sig'))
    assert generated['Defaults'][168] == 1 and len(generated['Defaults']) == project['NativeConfigWords']
    assert generated['Offsets']['DefaultSideCrosshairEnabled'] == 672
    workspace = (host / 'MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
    groups = function(workspace, 'static readonly string[][] WorkspaceFeatureKeys=')
    rows = [set(item.strip() for item in row.split(','))
            for row in re.findall(r'new\s*\[\s*\]\s*\{([^}]*)\}', groups)]
    hud_rows = [row for row in rows if '"hud-widescreen"' in row]
    assert len(hud_rows) == 1
    assert {'"dynamic-crosshair"', '"persistent-weapon-crosshair"', 'WorkspaceLensRegionKey',
            'WorkspaceLensMagnificationKey', 'WorkspaceLensPostProcessKey'} <= hud_rows[0]
    # The generic HUD follows the live graph and only its supported ADS level.
    side = (root / 'work/native/action_core/DefaultSideInput.h').read_text(encoding='utf-8-sig')
    hud = function(side, 'static bool DefaultSideHud(')
    assert '!default_side.presentationOnly&&DefaultSideGraphCurrent()' in hud
    assert 'DefaultSideConsumerZoom(z)==1' in hud
    assert 'DefaultSideLive()' in function(side, 'static bool DefaultSideGraphCurrent(')
    return dict(scope='REGISTRY_AND_SOURCE_CONTRACT', passed=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--header', type=Path, help='Preview header for native-only check before source application')
    parser.add_argument('--host', type=Path, help='Final built Host to verify through reflection; never Apply')
    args = parser.parse_args(); root = args.source_root.resolve(); out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    source = args.header or root / 'work/native/action_core/AimModeCrosshair.h'
    presentation = root / 'work/native/action_core/CrosshairPresentation.h'
    cpp = out / 'side_crosshair_fixture.cpp'; exe = out / 'side_crosshair_fixture.exe'
    runtime = root / 'work/native/runtime.cpp'
    side_input = root / 'work/native/action_core/DefaultSideInput.h'
    cpp.write_text(fixture(source.read_text(encoding='utf-8-sig'), presentation.read_text(encoding='utf-8-sig'),
                           runtime.read_text(encoding='utf-8-sig'), side_input.read_text(encoding='utf-8-sig'),
                           (side_input.parent/'NativeRootReloadPolicy.h').read_text(encoding='utf-8-sig')), encoding='utf-8')
    env, cl = vc_environment()
    subprocess.run([cl, '/nologo', '/EHsc', '/W4', '/O2', '/utf-8', '/I' + str(presentation.parent), '/I' + str(root / 'lens-mvp/source'), str(cpp), '/Fo' + str(out / 'side_crosshair_fixture.obj'), '/Fe' + str(exe), '/link', '/MACHINE:X86'], cwd=out, env=env, check=True)
    result = json.loads(subprocess.check_output([str(exe)], cwd=out, env=env, text=True))
    report = dict(native=result, productBuilt=False, gameExecuted=False, header=str(source))
    if not args.header:
        report['registry'] = check_registry(root)
    if args.host:
        verifier_source = Path(__file__).with_name('VerifyDefaultSideCrosshair.cs')
        csc = Path(os.environ.get('WINDIR', 'C:/Windows')) / 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
        verifier = out / 'VerifyDefaultSideCrosshair.exe'
        subprocess.run([str(csc), '/nologo', '/target:exe', '/platform:x86', '/r:System.Core.dll', '/r:System.Web.Extensions.dll', '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll', '/out:' + str(verifier), str(verifier_source)], cwd=out, check=True)
        report['managed'] = json.loads(subprocess.check_output([str(verifier), str(args.host.resolve())], cwd=out, text=True, encoding='utf-8'))
    (out / 'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
