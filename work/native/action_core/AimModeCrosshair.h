#pragma once
#include "CrosshairPresentation.h"
// Test presentation rule for the existing native index53 AimPoint reticle.
// The native update still chooses equipment/zoom HUD; only its final output is
// filtered. Do not change WeaponHud templates shared by other actors.
static bool UnifiedSideHud(){
 if(DefaultSideReticleHud())return true;
 void *p,*a,*w,*c,*z;AimModeContract contract;
 return AimFovBinding(p,a,w,c,z)&&mcx_live(c)&&field<u32>(z,0xc)&&aim_mode_capability(w,contract)&&contract.context==c&&McxM3HudSide(c,(field<u32>(c,8)&16)!=0);
}
// Geometry routing reads the live selected weapon and authored mode, without
// depending on the HUD choice or on an earlier successful lens observation.
static u32 Mk47LensSight(u32 player,u32 actor,u32 weapon){
 void* a=LensLocalActor();void* p=LocalInfantryAccess::currentLocalPlayer();
 void* w=nullptr;void* z=nullptr;
 if(!player||!actor||!weapon||p!=(void*)player||a!=(void*)actor||
    !LensSelectedContext(a,p,w,z,true)||w!=(void*)weapon||WeaponProfileIndex(w)!=WeaponProfileIdMk47)return 0;
 const auto& record=WeaponProfiles[WeaponProfileIdMk47];
 void* ac=field<void*>(w,0x1a4);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return 0;
 void* c=field<void*>(ac,4);
 void* factory=c?field<void*>(c,0x48):nullptr;
 if(!factory||field<void*>(factory,0)!=engine<void*>(0x940c74))return 0;
 if(aim_mode_switch_state.actor==a&&aim_mode_switch_state.weapon==w&&
    aim_mode_switch_state.context==c&&aim_mode_switch_state.transitionArmed)return 0;
 void* trigger=nullptr;void* mainEntry=nullptr;void* sideEntry=nullptr;
 if(aim_mode_switch_state.weapon==w&&aim_mode_switch_state.actor==a&&aim_mode_switch_state.context==c&&
    aim_mode_switch_state.checked&&aim_mode_switch_state.profileGeneration==record.generation&&
    aim_mode_switch_state.profileFactory==factory&&ActionOwnerLive(aim_switch_owner,a,w)){
     trigger=aim_mode_switch_state.root;mainEntry=aim_mode_switch_state.enterNormal;sideEntry=aim_mode_switch_state.enterSide;
 }else{
     // A graph may have loaded before the input consumer runs. Read its
     // native bindings without mutating the input state or validating a profile.
     trigger=aim_mode_named_object(field<void*>(factory,4),"root");
     if(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941610))return 0;
     const u32 children=field<u32>(trigger,0x18),childrenEnd=field<u32>(trigger,0x1c);
     if(!children||childrenEnd-children!=8)return 0;
     void* mode=*(void**)children;
     if(!mode||field<void*>(mode,0)!=engine<void*>(0x941610)||field<u32>(mode,0x30)!=16)return 0;
     void* bundles=field<void*>(factory,8);
     mainEntry=aim_mode_named_object(bundles,"ac_aim_enter_normal");
     sideEntry=aim_mode_named_object(bundles,"ac_aim_enter_side");
 }
 if(!trigger||!mainEntry||!sideEntry||mainEntry==sideEntry||
    field<void*>(trigger,0)!=engine<void*>(0x941610)||field<u32>(trigger,0x30)!=4)return 0;
 const u32 begin=field<u32>(trigger,8),end=field<u32>(trigger,0xc);
 if(!begin||end-begin!=4)return 0;
 const bool side=(field<u32>(c,8)&16u)!=0;
 if(*(void**)begin!=(side?sideEntry:mainEntry)||field<void*>(ac,4)!=c||
    field<void*>(w,0x18c)!=z||!field<u32>(z,0xc)||inspect_weapon(a)!=w||LensLocalActor()!=a||
    LocalInfantryAccess::currentLocalPlayer()!=p)return 0;
 return side?2u:1u;
}
// The dedicated MK47 SIDE uses the native AimPoint HUD even though it
// borrows the template's altGuiIndex. That index alone does not imply a lens.
static bool Mk47UsesDirectSideReticle(void* weapon,void* zoom){
 void *p,*a,*w,*c,*z;
 return AimFovBinding(p,a,w,c,z)&&w==weapon&&z==zoom&&(field<u32>(c,8)&16)!=0&&
        WeaponProfileIndex(w)==WeaponProfileIdMk47;
}
// A mask follows the current optical presentation, independently of which
// HUD branch is visible. The caller already proved a live selected ADS weapon.
static u32 LensReticleSight(void* weapon,void* zoom){
 using namespace bf2oe_hud_gui;
 if(DefaultSideReticleHud())return GenericSide;
 void *p,*a,*w,*c,*z;
 if(!AimFovBinding(p,a,w,c,z)||w!=weapon||z!=zoom)return NativeAim;
 const bool side=(field<u32>(c,8)&16)!=0;
 switch(WeaponProfileIndex(w)){
 case WeaponProfileIdMk47:return side?0u:DedicatedMain;
 case WeaponProfileIdMcx:{
  const u32 optic=McxLensOpticSelection((u32)p,(u32)a,(u32)w);
  return mcx_sight(optic,McxM3HudSide(c,side));
 }
 default:return NativeAim;
 }
}
// Request 39 only. Camera/FOV queries continue using LensReticleSight.
// A configured side HUD may use the very same GUI index as the main sight.
static u32 LensHudSight(void* weapon,void* zoom){
 const u32 sight=LensReticleSight(weapon,zoom);
 void* context=aim_mode_switch_state.context;
 if(sight==bf2oe_hud_gui::NativeAim&&context&&AuthoredAimCurrent(weapon,context)&&
    (field<u32>(context,8)&16))return bf2oe_hud_gui::AuthoredSide;
 return sight;
}
static bool ProfileSideHudIndex(void* weapon,void* hud,u32& index){
 if(!weapon||!hud)return false;
 void* actor=local_actor();
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<void*>(actor,0x1f4)||inspect_weapon(actor)!=weapon||
    !field<u8>(weapon,0x1cc)||field<void*>(weapon,0x5c)!=hud||field<void*>(hud,0)!=engine<void*>(0x90ba20))return false;
 void* tpl=field<void*>(hud,8);void* vt=tpl?field<void*>(tpl,0):0;
 if(!vt||field<void*>(vt,0x30)!=engine<void*>(0x615960)||field<void*>(vt,0x38)!=engine<void*>(0x504ac0))return false;
 void* ac=field<void*>(weapon,0x1a4);void* zoom=field<void*>(weapon,0x18c);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||!zoom||field<void*>(zoom,0)!=engine<void*>(0x8f58f8)||
    !field<u32>(zoom,0xc))return false;
  void* context=field<void*>(ac,4);
  const bool authored=AuthoredAimCurrent(weapon,context);
  if(DefaultSideReticleHud()||(authored&&(field<u32>(context,8)&16))){
  u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);
  return name&&AmmoProfile::LookupSideHud(name,length,index);
 }
 const int profile=WeaponProfileIndex(weapon);
 if(profile<0||!context)return false;
 // SIDE mode input already validated this factory. A HUD/lens draw query
 // must not validate a graph for the first time or change its bundles.
 const auto& record=WeaponProfiles[profile];
 if(record.status!=1||!record.issued||!record.validated||!record.factory||field<void*>(context,0x48)!=record.factory)return false;
 if(profile==WeaponProfileIdMcx){
  if(!UnifiedSideHud())return false;
 }else if(profile==WeaponProfileIdMk47&&(field<u32>(context,8)&16)){
  AimModeContract contract;
  if(!aim_mode_capability(weapon,contract)||contract.context!=context)return false;
 }else return false;
 index=record.profile.sideHudIndex;
 return index!=WeaponProfile::HudNoOverride;
}
static bool ProfileCrosshairOverride(void* weapon,void* hud,u32 selected,u32& gui){
 u32 index=0;
 if(!ProfileSideHudIndex(weapon,hud,index))return false;
 void* tpl=field<void*>(hud,8);void* vt=field<void*>(tpl,0);
 if(selected&255u){
  typedef bool (__thiscall* Flag)(void*);
  if(!field<void*>(vt,0x12c)||method<Flag>(tpl,0x12c)(tpl))return true;
 }
 // B420 WeaponHud::getGuiIndex returns -1 only from the authored HIP
 // getter. Sprint suppression returns zero before either authored lookup.
 // Keep any unrelated sentinel instead of assigning a visible entry to it.
 if(gui==0xffffffffu&&
    (field<void*>(field<void*>(hud,0),0x38)!=engine<void*>(0x68a480)||
     method<u32 (__thiscall*)(void*)>(tpl,0x30)(tpl)!=0xffffffffu))return true;
 gui=index;
 return true;
}
struct SideConsumerDebugData {volatile u32 hudHip,hudNative,filtered,lastNativeIndex,lastChosenIndex,movementHip,movementNative;};
extern "C" SideConsumerDebugData SideConsumerDebug={0};
// B420 68A480(bool selected) still reads firearm zoom for altGuiIndex.
// Its bound WeaponHudTemplate at +8 exposes guiIndex through virtual +30.
static u32 SideHipHudIndexFrom(void* hud,u32 fallback,u32 selected){
 if(!hud||field<void*>(hud,0)!=engine<void*>(0x90ba20))return fallback;
 void* tpl=field<void*>(hud,8);void* vt=tpl?field<void*>(tpl,0):0;
 if(!vt||field<void*>(vt,0x30)!=engine<void*>(0x615960)||field<void*>(vt,0x38)!=engine<void*>(0x504ac0))return fallback;
 // +12C reads disableOnSprint (template+104), not activation selection (+105).
 if(selected&255u){typedef bool (__thiscall* Flag)(void*);if(method<Flag>(tpl,0x12c)(tpl))return 0;}
 u32 hip=method<u32 (__thiscall*)(void*)>(tpl,0x30)(tpl);
 // Only a missing authored HIP reticle in live generic SIDE uses GUI4.
 // Keep dedicated SIDE, template identity, sprint hiding and upstream zero.
 return CrosshairPresentation::hipIndex(hip,DefaultSideReticleHud(),RuntimeConfig.defaultSideCrosshairEnabled!=0);
}
static u32 SideHipHudIndex(u32 fallback){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 // Preserve an upstream zero HUD result; do not resurrect a hidden/lost HUD.
 return fallback?SideHipHudIndexFrom(w?field<void*>(w,0x5c):0,fallback,0):fallback;
}
extern "C" u32 __cdecl AimModeFilterGuiIndex(u32 nativeIndex){
 // Explicit choices are resolved by the WeaponHud getter. Keep its result,
 // including native suppression, instead of running the legacy index filter.
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;u32 configured=nativeIndex;
 if(weapon&&ProfileSideHudIndex(weapon,field<void*>(weapon,0x5c),configured))return nativeIndex;
 if(UnifiedSideHud()){u32 hip=SideHipHudIndex(nativeIndex);++SideConsumerDebug.filtered;SideConsumerDebug.lastNativeIndex=nativeIndex;SideConsumerDebug.lastChosenIndex=hip;return hip;}
 if(nativeIndex!=53 && nativeIndex!=3620)return nativeIndex;
 void *p,*a,*w,*c,*z;if(!AimFovBinding(p,a,w,c,z))return nativeIndex;
 if(AuthoredAimCurrent(w,c))return nativeIndex;
 if(nativeIndex==3620) {
  // MCX contract marker: scoped to this weapon's live animation owner.
  void* owner=field<void*>(c,0x48);
  void* bundles=owner?field<void*>(owner,8):0;
  if(!bundles || !aim_mode_named_object(bundles,"ac_variant_hip_base"))return nativeIndex;
  return McxM3HudSide(c,(field<u32>(c,8)&16)!=0)?4:3620;
 }
 return (field<u32>(c,8)&16)?nativeIndex:52;
}
// Actual weapon-HUD consumer chooses HIP before the GUI tree/2D overlay
// selection; the real weapon zoom and its accuracy consumers are untouched.
extern "C" u32 __fastcall SideWeaponHudIndex(void* hud,void*,u32 alt){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;bool side=UnifiedSideHud()&&w&&field<void*>(w,0x5c)==hud;
 typedef u32 (__thiscall* Index)(void*,u32);u32 native=method<Index>(hud,0x38)(hud,alt);
 u32 configured=native;if(ProfileCrosshairOverride(w,hud,alt,configured))return configured;
 if(side){u32 chosen=SideHipHudIndexFrom(hud,native,alt);++SideConsumerDebug.hudHip;SideConsumerDebug.lastNativeIndex=native;SideConsumerDebug.lastChosenIndex=chosen;return chosen;}
 ++SideConsumerDebug.hudNative;return native;
}
extern "C" __declspec(naked) void SideWeaponHudIndexHook(){__asm{
 push dword ptr [esp+4]
 call SideWeaponHudIndex
 mov [edi+0a0h],eax
 ret 4
}}
// VehicleHud delegates to the active WeaponHud after its own native camera,
// disabled and selected conditions. These adapters replace only that delegation.
extern "C" __declspec(naked) void SideWeaponHudNestedCompareHook(){__asm{
 push dword ptr [esp+4]
 call SideWeaponHudIndex
 cmp eax,-1
 ret 4
}}
extern "C" __declspec(naked) void SideWeaponHudNestedReturnHook(){__asm{
 push dword ptr [esp+4]
 call SideWeaponHudIndex
 pop edx
 add esp,4
 pop edi
 pop esi
 push edx
 ret
}}
extern "C" __declspec(naked) void AimModeGuiIndexHook(){
 __asm {
  pushfd
  pushad
  push dword ptr [edi+0a0h]
  call AimModeFilterGuiIndex
  add esp,4
  mov dword ptr [edi+0a0h],eax
  mov dword ptr [esp+28],eax
  popad
  popfd
  ret
 }
}

// Mirror the native SetZoom notification only after a real mode handover.
// Query live ownership and HUD template afresh; do not retain a HUD pointer.
static bool AimModeTryNotifyGuiIndex(){
 void *p,*a,*w,*c,*z;
 const bool generic=DefaultSideFovBinding(p,a,w,c,z);
 if(!generic&&!AimFovBinding(p,a,w,c,z))return false;
 if(!z||!field<u32>(z,0xc))return false;
 void* complete=(u8*)z-0x10;if(field<void*>(complete,0xc)!=w)return false;
 typedef bool (__thiscall* NativeLocalZoom)(void*);
 if(!engine<NativeLocalZoom>(0x606830)(complete))return false;
 void* hud=field<void*>(w,0x5c);if(!hud)return false;
 void* hvt=field<void*>(hud,0);if(!hvt||!field<void*>(hvt,0x50))return false;
 void* tpl=method<PtrMethod>(hud,0x50)(hud);if(!tpl)return false;
 if(field<u32>(tpl,0x90)==0xffffffffu){
  // A configured SIDE index or the generic fallback can differ from the
  // native index even without altGuiIndex. Refresh on entry and exit.
  void* whole=field<void*>(hud,8);void* vt=whole?field<void*>(whole,0):0;
  if(hvt!=engine<void*>(0x90ba20)||!vt||tpl!=(u8*)whole+0x48||
     field<void*>(vt,0x30)!=engine<void*>(0x615960)||field<void*>(vt,0x38)!=engine<void*>(0x504ac0))return false;
  const bool fallback=generic&&field<u32>(z,0xc)==1&&RuntimeConfig.defaultSideCrosshairEnabled&&
                      !method<u32 (__thiscall*)(void*)>(whole,0x30)(whole);
  if(!fallback){
   u32 length=0,index=0;const char* name=WeaponProfileTemplateName(w,length);
   if(!name||!AmmoProfile::LookupSideHud(name,length,index))return false;
  }
 }
 void* events=*engine<void**>(0x9ff964);if(!events)return false;
 void* evt=field<void*>(events,0);if(!evt||!field<void*>(evt,0x10))return false;
 typedef void (__thiscall* Notify)(void*,u32,u32,void*,void*);
 method<Notify>(events,0x10)(events,2,31,complete,0);
 return true;
}
extern "C" void __cdecl AimModeNotifyGuiIndex(){
 AimModeTryNotifyGuiIndex();
}
