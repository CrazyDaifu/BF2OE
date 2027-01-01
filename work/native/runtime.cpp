// Native hold-to-aim payload for the identified BF2 1.50 executable.
// No Win32 input synthesis, PE imports, or external polling. Optional texture
// fallback resolves its Win32 startup/reporting calls into a copied POD table.
extern "C" unsigned long __readfsdword(unsigned long);
#pragma intrinsic(__readfsdword)
typedef unsigned int u32;
typedef unsigned char u8;
#include "action_core/WeaponProfileState.h"
#include "action_core/WeaponProfilePolicy.h"
#include "action_core/WeaponActionNative.h"
#include "action_core/WeaponMultiZoomPolicy.h"
extern "C" volatile u32 UnifiedMcxResourceIssued=0;
extern "C" const u32 DefaultSideU7DiagnosticIdentity[4]={0x55374f45u,10u,120u,88u};
static void UnifiedAimMapFov(void*,float&,float&,const void*);
static bool DefaultSideMapFov(void*,float&,float&);
static bool DefaultSideFovHandover();
static bool SlideSideDefaultOwns();
static float SlideSideDefaultPhase(float);
static float SlideSideDefaultLowering(float);
static void SlideSideObserveAction(void*);
static void SlideSideDefaultUserEdge();
static void SlideSideRelease();
static void SlideSideUpdate();
static bool SlideSideRecoveryBlocksAim(void*);
static bool DefaultSideAvailable(void*);
static bool RootSkeletonProfile(void*,bool allowDirectHands=true);
static void RootRigInput(void*,u32);
static bool DefaultSideHud();
static bool DefaultSideReticleHud();
static int WeaponProfileIndex(void* weapon);
static u32 Mk47LensSight(u32 player,u32 actor,u32 weapon);
extern "C" unsigned long __cdecl BF2OEDynamicCrosshairEnabled();
static bool GenericHolsterDisplayOwns(void*,void*);
static void SideZoomLodSync(void*);
static void SideMovementReconcile();
static bool DefaultSideHipConsumers(void*);
static bool DefaultSideFovBinding(void*&,void*&,void*&,void*&,void*&);
extern "C" void __cdecl AimModeNotifyGuiIndex();
static bool DefaultSideDisplay(void*,void*,u32);
extern "C" void __fastcall SlideP1PlayerFov(void*,void*,float,float);
#include "input_focus_trace.hpp"
extern "C" int _fltused = 0;

static volatile u32 have_input;
static volatile u32 aim_held;
static u32 raw_aim;
static void* reload_ammo(void*);
static bool reload_empty(void*,bool&);
static void* inspect_weapon(void*);
static bool WeaponProfileSprintFireEnabled(void*);
static bool EquipmentStartup(void*);
extern "C" void __cdecl EquipmentMaintain(void*);
extern "C" bool __fastcall EquipmentInstanceUpdate(void*,void*,void*,float);
static void AdsReloadBindInput(void*,void*,void*);
static void LensPreparationInput(void*,void*);
static int LensReferenceQuery(int);
extern "C" bool __cdecl RootReloadInput(void*,void*,void*);
static bool RootReloadEvent(void*,u32);
static void RootHybridReloadApply(void*,void*,void*);
static int ReloadAcceptedZoomGuard(void*);
static void ReloadZoomUserExit(void*);
static void ReloadReentryInputBegin(void*,void*,void*);
static void ReloadReentryInputApply(void*,void*,void*);
static bool ReloadReentryEvent(void*,u32);
static bool ReloadReentrySession(void*,void*);
static void ReloadHybridInputApply(void*,void*,void*);
static bool RootOwnerBound(void*,void*);
static void GestureBegin(void*);
static void GestureEnd(void*);
static void GesturePostBlend(void*,void*,u32);
static void GestureDispatchRaw(u32,const u8*);
static void* GestureRequestPlayer(const u8*);
namespace MotionDiagnostic {
static volatile long scheduleActive=0;
static void SchedulePlay(void*,u32,void*,void*,u32,float,float,void*);
static int ScheduleSprint(void*,void*,u32,bool,float,float,float);
}
extern "C" u32 __cdecl MotionPlayBefore(void*,void*,void*);
extern "C" void __cdecl MotionPlayAfter(void*,void*,u32);
extern "C" void __cdecl MotionObserveEnter(void*,u32,u32,u32);
extern "C" void __cdecl MotionObserveBoundary(u32,void*,void*,void*,u32);
extern "C" void __cdecl MotionObserveLeave(void*,u32,u32);
#include "runtime_config.generated.hpp"
#include "cleanup_iteration.hpp"
#include "../../lens-mvp/source/lens_effect_policy.hpp"
extern "C" unsigned long __cdecl BF2OEMissingTextureFallbackEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.MissingTextureFallbackEnabled!=0 ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OEDebugHotkeysEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.DebugHotkeysEnabled==1u ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OELensComponentFlags() {
    if(RuntimeConfig.magic!=0x32434642u || RuntimeConfig.version!=RuntimeConfigVersion)return 0;
    return bf2oe_lens_effect::configured_flags(RuntimeConfig.LensRegionRecognitionEnabled!=0,
        RuntimeConfig.LensMagnificationPrototypeEnabled!=0,RuntimeConfig.LensAdsReticleClipEnabled!=0);
}
extern "C" unsigned long __cdecl BF2OELensMagnificationPrototypeEnabled() {
    return (BF2OELensComponentFlags() & bf2oe_lens_effect::Magnification) ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OELensMagnificationPermille() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensMagnificationPermille : 1500ul;
}
extern "C" unsigned long __cdecl BF2OELensFinalMagnificationCoefficientPermille() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensFinalMagnificationCoefficientPermille : 1100ul;
}
extern "C" unsigned long __cdecl BF2OELensMinimumMagnificationPermille() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensMinimumMagnificationPermille : 1600ul;
}
extern "C" unsigned long __cdecl BF2OELensPreserveDetailsEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensPreserveDetailsEnabled : 1ul;
}
extern "C" int __cdecl BF2OELensRegionScalePercent() {
    if(RuntimeConfig.magic!=0x32434642u || RuntimeConfig.version!=RuntimeConfigVersion)return 0;
    const int percent=static_cast<int>(RuntimeConfig.lensRegionScalePercent);
    return percent>=-50 && percent<=50 ? percent : 0;
}
extern "C" unsigned long __cdecl BF2OELensFovCouplingEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensFovCouplingEnabled : 1ul;
}
extern "C" unsigned long __cdecl BF2OELensFovCompensationPercent() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensFovCompensationPercent : 100ul;
}
extern "C" unsigned long __cdecl BF2OELensFovTransitionMs() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensFovTransitionMs : 0ul;
}
extern "C" unsigned long __cdecl BF2OELensMaximumComponentExtentPercent() {
    const u32 v=RuntimeConfig.LensMaximumComponentExtentPercent;
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && v>=1u && v<=85u ? v : 80ul;
}
extern "C" unsigned long __cdecl BF2OELensMaskResolutionMode() {
    const u32 v=RuntimeConfig.LensMaskResolutionMode;
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && v<=2u ? v : 1ul;
}
extern "C" unsigned long __cdecl BF2OELensSpatialEdgeTransitionPercent() {
    const u32 v=RuntimeConfig.LensSpatialEdgeTransitionPercent;
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && v<=100u ? v : 25ul;
}
extern "C" unsigned long __cdecl BF2OELensMaskRefreshFrames() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.LensMaskRefreshFrames : 2ul;
}
extern "C" unsigned long __cdecl BF2OELensDisableModPostProcessZoomEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
        RuntimeConfig.LensRegionRecognitionEnabled && RuntimeConfig.LensDisableModPostProcessZoomEnabled!=0 ? 1ul : 0ul;
}
#include "mod_postprocess_zoom.hpp"
#include "ai_async_query.hpp"
extern "C" unsigned long __cdecl BF2OEAIEnhancementEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.AiEnhancementEnabled!=0 ? 1ul : 0ul;
}
// Selection only: does not initialize bridge control, start an owner or prove readiness.
extern "C" unsigned long __cdecl BF2OEAIAsyncBridgeRequested() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.AiEnhancementEnabled==1u && RuntimeConfig.AiAsyncEnabled==1u ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OEAIEnhancementBudgetPermille() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.AiBudgetFactorPermille : 300ul;
}
extern "C" unsigned long __cdecl BF2OEAITrajectoryRequested() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.AiEnhancementEnabled==1u && RuntimeConfig.AiTrajectoryEnabled==1u ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OEAIEnhancementFollowEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.AiFollowEnabled : 1ul;
}
extern "C" unsigned long __cdecl BF2OEAudioEnhancementEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && RuntimeConfig.AudioEnhancementEnabled==1u ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OEHudWidescreenEnabled() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && RuntimeConfig.hudWidescreenMode==2 ? 1ul : 0ul;
}
#include "hud_product_query.hpp"
extern "C" unsigned long __cdecl BF2OEHudProductMode() {
 return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion ? RuntimeConfig.hudWidescreenMode : 0;
}
namespace SwimRuntime { static bool enabled(); }
extern "C" unsigned long __cdecl BF2OESwimSceneEnabled() {
    return SwimRuntime::enabled() ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OEAdsSightRequested() {
    return RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion &&
           RuntimeConfig.adsReloadEnabled!=0 ? 1ul : 0ul;
}
extern "C" unsigned long __cdecl BF2OENativeStartupRequested() {
    return BF2OEDynamicCrosshairEnabled() || BF2OEMissingTextureFallbackEnabled() || BF2OELensComponentFlags() || BF2OESwimSceneEnabled() || BF2OEAdsSightRequested() || BF2OEDebugHotkeysEnabled() || BF2OEAIEnhancementEnabled() || BF2OEAudioEnhancementEnabled() || BF2OEHudWidescreenEnabled() ||
           (RuntimeConfig.magic==0x32434642u && RuntimeConfig.version==RuntimeConfigVersion && RuntimeConfig.FarBotCollisionPrecisionEnabled!=0);
}
struct Hybrid { u32 down, latched, wasLatched, started; };
static Hybrid aim_state, sprint_state, crouch_state;
static void* last_actor;
static void* last_zoom;
static u32 WeaponMultiZoomEntryLevel(void* z,void* weapon);
static bool WeaponMultiZoomHipEntry(void* z);
// Hybrid aim short taps on an already latched ADS state advance the native
// zoom-level sequence. Bind the pending step to the current ZoomComp so a
// weapon/actor change can never replay it on another weapon.
static void* aim_cycle_zoom;
static void* processed_ring;
static void* processed_packet;
static u32 processed_serial, processed_block;

extern "C" u32 __cdecl HybridStep(Hybrid* state,u32 down,u32 now,u32 threshold) {
    if(down && !state->down) {
        state->wasLatched=state->latched; state->started=now;
    }
    if(!down && state->down) {
        state->latched=(now-state->started < threshold) ? !state->wasLatched : 0;
    }
    state->down=down;
    return down || state->latched;
}
// Aim needs one extra state transition that sprint/crouch do not: if a
// short tap begins while ADS is already latched, BF2 may have another native
// magnification level to visit. Keep ADS latched until reconcile() advances
// exactly one native level on release. A long hold still exits on release.
static u32 HybridAimStep(Hybrid* state,u32 down,u32 now,u32 threshold) {
    if(down && !state->down) {
        aim_cycle_zoom=0;
        state->wasLatched=state->latched; state->started=now;
    }
    if(!down && state->down) {
        if(now-state->started < threshold) {
            if(state->wasLatched && last_zoom) aim_cycle_zoom=last_zoom;
            state->latched=1;
        } else {
            state->latched=0; aim_cycle_zoom=0;
        }
    }
    state->down=down;
    return down || state->latched;
}
static void reset(Hybrid* state,u32 down,u32 now,u32 threshold) {
    state->down=down; state->latched=0; state->wasLatched=0; state->started=now-threshold;
}
static u32 ToggleStep(Hybrid* state,u32 down) {
    if(down && !state->down)state->latched=!state->latched;
    state->down=down;return state->latched;
}

static u32 image_base() {
    return *(u32*)(__readfsdword(0x30) + 8);
}
// engine() accepts preferred virtual addresses from the stock BF2 image, not
// RVAs. Convert to an RVA only here so relocated image bases remain correct.
template<class T> static T engine(u32 preferred_va) {
    return (T)(image_base() + preferred_va - 0x400000);
}
template<class T> static T field(void* p, int offset) {
    return *(T*)((u8*)p + offset);
}
template<class T> static T method(void* p, u32 offset) {
    return *(T*)(field<u8*>(p, 0) + offset);
}
#include "action_core/WeaponActionFades.h"
#include "particle_gas/live.hpp"
#include "player_presence.hpp"
#include "collision_batch_metrics.hpp"

typedef void* (__thiscall* PtrMethod)(void*);
typedef u32 (__thiscall* IntMethod)(void*);
typedef bool (__thiscall* BoolMethod)(void*);
typedef void (__thiscall* VoidMethod)(void*);
typedef void (__thiscall* EventMethod)(void*, u32);
typedef void (__thiscall* UpdateMethod)(void*, u32, u32);
typedef void (__thiscall* SetZoomMethod)(void*, u32, bool);
typedef bool (__thiscall* BusyMethod)(void*, void*, bool);
static u32 clock_ms() {
    typedef u32 (__stdcall* Clock)();
    return (*engine<Clock*>(0x87f0ac))();
}

// N-01: read the configured thermal toggle key directly from user32. Resolve
// GetAsyncKeyState once through the existing B420 main-image IAT slots for
// GetModuleHandleA (0x87f148) and GetProcAddress (0x87f14c), caching only the
// function pointer. No synthesized input, external polling or Controls.con edit.
static bool LensThermalKeyDown() {
    if(!BF2OELensComponentFlags())return false;
    const u32 key=RuntimeConfig.LensThermalToggleKey;
    if(key<8u||key>255u)return false;
    typedef short (__stdcall* KeyState)(int);
    typedef void* (__stdcall* Module)(const char*);
    typedef void* (__stdcall* Proc)(void*,const char*);
    static KeyState getAsyncKeyState=0;
    if(!getAsyncKeyState) {
        Module module=*engine<Module*>(0x87f148);
        Proc proc=*engine<Proc*>(0x87f14c);
        void* user=module&&proc?module("user32.dll"):0;
        if(!user)return false;
        getAsyncKeyState=(KeyState)proc(user,"GetAsyncKeyState");
        if(!getAsyncKeyState)return false;
    }
    return (getAsyncKeyState((int)key)&0x8000)!=0;
}

// N-01: only the binding that owns the configured key is captured. B420
// binding layout: kind at +4 (2/3 = keyboard), virtual key at +0xC.
static bool LensThermalBindingOwnsKey(void* binding) {
    if(!binding)return false;
    const u32 kind=field<u32>(binding,4);
    return (kind==2u||kind==3u)&&
           field<u8>(binding,0x0c)==(u8)RuntimeConfig.LensThermalToggleKey;
}

// N-03a: reserve one configurable modifier key while the feature is usable.
// Only the original toggle and hold aim modes are eligible; hybrid aim keeps
// native key/right-click/multi-level behavior. A key collision with N-01's
// thermal toggle fails open so the thermal shortcut is never stolen.
static bool WeaponMultiZoomActive() {
    if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return false;
    if(RuntimeConfig.WeaponMultiZoomEnabled==0||!bf2oe_weapon_zoom::mode_allowed(RuntimeConfig.aimMode))return false;
    return bf2oe_weapon_zoom::key_allowed(RuntimeConfig.WeaponMultiZoomKey,RuntimeConfig.LensThermalToggleKey);
}

static bool WeaponMultiZoomKeyDown() {
    if(!WeaponMultiZoomActive())return false;
    typedef short (__stdcall* KeyState)(int);
    typedef void* (__stdcall* Module)(const char*);
    typedef void* (__stdcall* Proc)(void*,const char*);
    static KeyState getAsyncKeyState=0;
    if(!getAsyncKeyState) {
        Module module=*engine<Module*>(0x87f148);
        Proc proc=*engine<Proc*>(0x87f14c);
        void* user=module&&proc?module("user32.dll"):0;
        if(!user)return false;
        getAsyncKeyState=(KeyState)proc(user,"GetAsyncKeyState");
        if(!getAsyncKeyState)return false;
    }
    return (getAsyncKeyState((int)RuntimeConfig.WeaponMultiZoomKey)&0x8000)!=0;
}

// Suppress the original action bound to the multi-zoom modifier key. The
// binding layout is the same B420 keyboard record used by N-01's toggle key.
static bool WeaponMultiZoomBindingOwnsKey(void* binding) {
    if(!WeaponMultiZoomActive()||!binding)return false;
    const u32 kind=field<u32>(binding,4);
    return (kind==2u||kind==3u)&&
           field<u8>(binding,0x0c)==(u8)RuntimeConfig.WeaponMultiZoomKey;
}

// N-01: T gesture state. Short presses are suppressed; holding the key for the
// threshold releases the original binding so T's tactical-comm/tooltip still
// works. A second short press within the tap window toggles on its release.
static const u32 thermal_toggle_hold_ms=350u;
static const u32 thermal_toggle_tap_ms=300u;
static u32 thermal_toggle_down,thermal_toggle_press_start,thermal_toggle_armed;
static u32 thermal_toggle_released_at,thermal_toggle_second,thermal_toggle_long_press;
static void ThermalToggleReset() {
    thermal_toggle_down=thermal_toggle_press_start=thermal_toggle_armed=0;
    thermal_toggle_released_at=thermal_toggle_second=thermal_toggle_long_press=0;
}

#include "action_core/CameraPairTrace.h"

namespace AirborneP0 { static bool active(); static void damagePost(void*,float,float,float); }
#include "health_rules/SegmentedRegen.h"
#include "action_core/HealthRegenKillHook.h"
#include "action_core/VehicleAiSpawn.h"
#include "action_core/FineRpmTable.h"

struct FineRpmEntry {
    void* key;
    unsigned short schedule;
    u8 phase;
    u8 pad;
    u32 lastSeenTick;
};
static FineRpmEntry FineRpmCache[512*4];

extern "C" u32 __cdecl FineRpmInterval(void* fire) {
    if(!fire) return 1;
    void* templ=field<void*>(fire,0x148);
    if(!templ) return 1;
    u32 original=field<u32>(templ,0x40);
    u32 rpm=field<u32>(templ,0x3c);
    if(rpm<1 || rpm>1800) return original;
    u32 schedule=FineRpmTable[rpm];
    u32 base=schedule>>3, frac=schedule&7;
    if(!frac) return base;

    u32 tick=field<u32>(fire,0x1c);
    u32 hash=(((u32)fire>>4)^((u32)fire>>13))&511;
    FineRpmEntry* set=&FineRpmCache[hash*4];
    FineRpmEntry* entry=0;
    FineRpmEntry* victim=&set[0];
    u32 oldest=0;
    for(u32 i=0;i<4;i++) {
        FineRpmEntry* e=&set[i];
        if(e->key==fire && e->schedule==schedule) { entry=e; break; }
        if(!e->key && !entry) entry=e;
        u32 age=tick-e->lastSeenTick;
        if(i==0 || age>oldest) { oldest=age; victim=e; }
    }
    if(!entry || (entry->key && (entry->key!=fire || entry->schedule!=schedule))) entry=victim;
    if(entry->key!=fire || entry->schedule!=schedule) {
        entry->key=fire;
        entry->schedule=(unsigned short)schedule;
        entry->phase=4;
        entry->pad=0;
    }
    entry->lastSeenTick=tick;
    u32 next=entry->phase+frac;
    u32 carry=next>=8;
    entry->phase=(u8)(next-(carry?8:0));
    return base+carry;
}
static void* local_actor() {
    void* manager=*engine<void**>(0xa08f60);
    if(!manager) return 0;
    void* player=method<PtrMethod>(manager,0x30)(manager);
    if(!player || !method<BoolMethod>(player,0x184)(player)) return 0;
    void* actor=method<PtrMethod>(player,0x44)(player);
    if(!actor) return 0;
    void* type=field<void*>(actor,0x14);
    if(!type || method<IntMethod>(type,0x10)(type)!=*engine<u32*>(0x91c240)) return 0;
    return actor;
}

static void* grenade_for(void* actor) {
    if(!actor) return 0;
    typedef void* (__thiscall* Slot)(void*,u32);
    void* weapon=engine<Slot>(0x5a9570)(actor,4);
    if(!weapon) return 0;
    void* fire=field<void*>(weapon,0x184);
    // Exact known ThrownFireComp interface. Never treat a gun in slot 4 as a grenade.
    return fire && field<void*>(fire,0)==engine<void*>(0x8f7c98) ? weapon : 0;
}

static void* melee_for(void* actor) {
    if(!actor) return 0;
    typedef void* (__thiscall* Slot)(void*,u32);
    void* weapon=engine<Slot>(0x5a9570)(actor,1);
    if(!weapon) return 0;
    void* fire=field<void*>(weapon,0x184);
    return fire && field<void*>(fire,0)==engine<void*>(0x8f4fb0) ? weapon : 0;
}
// One-shot local equip ticket. The shared weapon template is never modified.
struct RecoveryInstance { void *instance,*bundle,*trigger; };
static RecoveryInstance recovery_instances[256];
static void* recovery_context;
static u32 recovery_count,recovery_seen;
static void* recovery_ammo;
static u32 recovery_delay_stages;
static bool grenade_recovery_startup(void* context);
static bool keep_grenade_release_pose(void* context);
static bool tracked_grenade_recovery(void* instance,void* context);
static bool grenade_recovery_delay(void* iface);
static u32 scaled_delay(u32 delay,u32 rate);
static void begin_recovery_instances(void* context) {
    if(recovery_context!=context)recovery_count=0;
    recovery_seen=1;recovery_context=context;
}
static void remember_recovery_instance(void* instance) {
    for(u32 i=0;i<recovery_count;i++)
        if(recovery_instances[i].bundle==field<void*>(instance,8) && recovery_instances[i].trigger==field<void*>(instance,0xc))return;
    if(recovery_count>=256)return;
    RecoveryInstance* item=&recovery_instances[recovery_count++];
    item->instance=instance;item->bundle=field<void*>(instance,8);item->trigger=field<void*>(instance,0xc);
}
#include "action_core/ActionBareOwner.h"
static ActionBareOwner quick_equip_owner={0},quick_attack_owner={0};
static bool quick_rhythm_enabled(u32 actionSlot) { return actionSlot==1?RuntimeConfig.meleeFast:actionSlot==4?RuntimeConfig.quickFast:false; }
static u32 quick_draw_rate(u32 actionSlot) { return actionSlot==1?RuntimeConfig.meleeDrawPercent:RuntimeConfig.quickDrawPercent; }
static u32 quick_recover_rate(u32 actionSlot) { return actionSlot==1?RuntimeConfig.meleeRecoverPercent:RuntimeConfig.quickRecoverPercent; }
static u32 quick_return_rate(u32 actionSlot) { return actionSlot==1?RuntimeConfig.meleeFastPercent:RuntimeConfig.quickFastPercent; }
#include "action_core/QuickEquipService.h"
static void clear_quick_equip() {
    quick_equip.actor=0;
    ActionBareClear(quick_equip_owner);
}
struct QuickAttackTicket { void *actor,*weapon,*fire; u32 slot,started,launched,delayUsed; };
static QuickAttackTicket quick_attack;
static void clear_quick_attack() {
    quick_attack.actor=0;
    ActionBareClear(quick_attack_owner);
}
static void begin_quick_attack(void* actor,void* weapon,u32 slot) {
    clear_quick_attack();
    recovery_seen=recovery_count=0;recovery_context=0;
    recovery_ammo=0;recovery_delay_stages=0;
    if(!quick_rhythm_enabled(slot))return;
    if(!ActionBareCapture(quick_attack_owner,actor,weapon))return;
    quick_attack.weapon=weapon;quick_attack.fire=field<void*>(weapon,0x184);
    quick_attack.slot=slot;quick_attack.started=clock_ms();
    quick_attack.launched=quick_attack.delayUsed=0;quick_attack.actor=actor;
}
static bool quick_attack_owned() {
    if(!ActionBareLive(quick_attack_owner,quick_attack.actor,quick_attack.weapon)){clear_quick_attack();return false;}
    if(!quick_rhythm_enabled(quick_attack.slot) || !quick_attack.actor || local_actor()!=quick_attack.actor || clock_ms()-quick_attack.started>30000)return false;
    typedef void* (__thiscall* Slot)(void*,u32);
    if(engine<Slot>(0x5a9570)(quick_attack.actor,quick_attack.slot)!=quick_attack.weapon)return false;
    if(field<void*>(quick_attack.weapon,0x184)!=quick_attack.fire)return false;
    return true;
}
static bool quick_attack_valid() {
    if(!quick_attack_owned())return false;
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)quick_attack.actor+0x154;
    return method<Current>(control,0x74)(control,0)==quick_attack.weapon && field<u8>(quick_attack.weapon,0x1cc);
}
static bool grenade_recovery_delay(void* iface) {
    if(!quick_attack.launched || quick_attack.slot!=4 || !quick_attack_owned() || (u8*)quick_attack.weapon+0x170!=iface)return false;
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)quick_attack.actor+0x154;
    return method<Current>(control,0x74)(control,0)==quick_attack.weapon;
}
static bool grenade_recovery_startup(void* context) {
    if(!quick_attack.launched || quick_attack.slot!=4 || !quick_attack_valid())return false;
    void* animation=field<void*>(quick_attack.weapon,0x1a4);
    return animation && field<void*>(animation,4)==context;
}
static void shorten_grenade_recovery_waits() {
    if(!quick_attack.launched || quick_attack.slot!=4 || !quick_attack_valid())return;
    u32 rate=quick_recover_rate(4);
    if(rate==100)return;
    void* ammo=field<void*>(quick_attack.weapon,0x194);
    // Exact observed AmmoComp interface; let native code refill and advance
    // its states. Only shorten this throw's wait timestamps, never its ammo.
    if(!ammo || field<void*>(ammo,0)!=engine<void*>(0x8f5420))return;
    if(recovery_ammo && recovery_ammo!=ammo)return;
    recovery_ammo=ammo;
    u32 state=field<u32>(ammo,0x3c);
    typedef u32 (__cdecl* Now)();
    u32 now=engine<Now>(0x4c4420)();
    if(state==1 && !(recovery_delay_stages&1)) {
        recovery_delay_stages|=1;
        u32* deadline=(u32*)((u8*)ammo+0x18);
        u32 old=*deadline,remaining=old-now;
        if(remaining<=30000) {
            *deadline=rate?now+scaled_delay(remaining,rate):now-1;
            if(field<u32>(ammo,0x28)==old)*((u32*)((u8*)ammo+0x28))=*deadline;
        }
    }
    if(state>=3 && state<=6 && !(recovery_delay_stages&2)) {
        recovery_delay_stages|=2;
        for(u32 offset=0x1c;offset<=0x20;offset+=4) {
            u32* deadline=(u32*)((u8*)ammo+offset);
            u32 remaining=*deadline-now;
            if(remaining<=30000)*deadline=now+scaled_delay(remaining,rate);
        }
    }
}
static bool tracked_grenade_recovery(void* instance,void* context) {
    if(context!=recovery_context || !quick_attack.launched || quick_attack.slot!=4 || !quick_attack_valid())return false;
    for(u32 i=0;i<recovery_count;i++) {
        RecoveryInstance* item=&recovery_instances[i];
        // Live M67 recovery restarts the same bundle and resets its playback rate.
        // Match its captured bundle/trigger inside this exact context, not time or
        // an allocation address. Apply the rate per update, never cumulatively.
        if(item->bundle==field<void*>(instance,8) && item->trigger==field<void*>(instance,0xc))return true;
    }
    return false;
}
extern "C" u32 __fastcall QuickLaunch(void* complete,void*,u32 arg) {
    typedef u32 (__thiscall* Launch)(void*,u32);
    u32 result=engine<Launch>(0x621a60)(complete,arg);
    if((result&255) && !quick_attack.launched && quick_attack_valid() && (u8*)complete+0x10==quick_attack.fire)quick_attack.launched=1;
    return result;
}
extern "C" void __fastcall ModernReloadBlend(void*,void*,float);
extern "C" bool __fastcall QuickRecoverUpdate(void* instance,void* context,void* object,float dt) {
    typedef bool (__thiscall* Update)(void*,void*,float);
    bool finish=false;
    if(quick_attack.launched && quick_attack_valid()) {
        void* animation=field<void*>(quick_attack.weapon,0x1a4);
        void* trigger=field<void*>(instance,0xc);
        void* bundle=field<void*>(instance,8);
        // ThrownAnimationComp emits message 2 to restore the next grenade.
        u32 messages=quick_attack.slot==4?23u:1u;
        if(animation && field<void*>(animation,4)==context && trigger &&
           ((field<void*>(trigger,0)==engine<void*>(0x941408) && (field<u32>(trigger,0x30)&messages)) || tracked_grenade_recovery(instance,context)) &&
           bundle && !field<u8>(bundle,0x29) && !field<u8>(bundle,0x2b)) {
            u32 rate=quick_recover_rate(quick_attack.slot);
            float length=field<float>(bundle,0x1c),elapsed=field<float>(instance,0x10),speed=field<float>(instance,0x38);
            if(dt>0 && dt<=1 && length>0 && length<=60 && elapsed>=0 && elapsed<=length && speed>0 && speed<=16) {
                // Advance the ordinary native instance; never erase a trigger tree
                // or synthesize an attack. Zero consumes only the remaining tail.
                dt=rate?dt*((float)rate/100.0f):(length-elapsed)/speed+0.001f;
                // Hold-final-pose bundles clamp at length, then fade on another
                // clock. Zero must finish that fade through the native updater.
                float fade=field<float>(bundle,0x24);
                if(!rate && fade>0.0f && fade<=60.0f)dt+=fade;
                finish=rate==0;
                if(!quick_attack.delayUsed) {
                    quick_attack.delayUsed=1;
                    typedef u32 (__cdecl* Now)();
                    u32 now=engine<Now>(0x4c4420)();
                    u32* deadline=(u32*)((u8*)quick_attack.fire+(quick_attack.slot==4?0x17c:0x128));
                    u32 remaining=*deadline-now;
                    if(remaining<=30000)*deadline=now+scaled_delay(remaining,rate);
                }
            }
        }
    }
    bool alive=EquipmentInstanceUpdate(instance,0,object,dt);
    if(alive)ModernReloadBlend(instance,context,dt);
    if(finish) {
        void* trigger=field<void*>(instance,0xc);
        if(trigger && field<void*>(trigger,0)==engine<void*>(0x941408) &&
           (field<u32>(trigger,0x30)&5u) && keep_grenade_release_pose(context)) {
            // Keep the released pose until the origin is actually selected.
            // Removing it exposes the idle/ready pose for the remaining return
            // frames. This does not extend the native busy/return deadline.
            *((float*)((u8*)instance+0x10))=field<float>(field<void*>(instance,8),0x1c);
            *((u8*)instance+0x34)=1;
            *((float*)((u8*)instance+0x28))=1.0f;
            *((float*)((u8*)instance+0x1c))=1.0f;
            return true;
        }
        // Match the native terminal state at 0x7fe528. A zero-fade hold-final-
        // pose bundle otherwise remains alive forever at time == length.
        // The caller owns unlink/destruction; no shared bundle is changed.
        *((u8*)instance+0x34)=0;
        *((float*)((u8*)instance+0x28))=0.0f;
        *((float*)((u8*)instance+0x1c))=0.0f;
        return false;
    }
    return alive;
}
extern "C" __declspec(naked) void QuickRecoverUpdateHook() {
    __asm { mov edx,esi
        jmp QuickRecoverUpdate }
}
struct ReturnAction {
    void *actor,*target,*fire,*origin;
    u32 originSlot,targetSlot,launched,started;
    ActionBareOwner owner;
    NativeIdentityCell attackOwner;
};
static ReturnAction return_action;
struct MeleeStrike { void *actor,*target,*fire; u32 started,launched; };
static MeleeStrike melee_strike;
static MeleeStrike grenade_strike;
struct ReturnGuard {
    void *actor,*origin;
    u32 originSlot,targetSlot,started;
    ActionBareOwner owner;
};
static ReturnGuard return_guard;
// The native selector may acknowledge a melee return later than the request.
static void *melee_return_actor,*melee_return_origin;
static u32 melee_return_slot,melee_return_started;
static void clear_return_action() {
    return_action.actor=0;
    ActionBareClear(return_action.owner);
    NativeIdentityClear(return_action.attackOwner);
}
static void clear_return_guard() {
    return_guard.actor=0;
    ActionBareClear(return_guard.owner);
}
static bool return_origin_live(const ActionBareOwner& owner,void* actor,u32 originSlot) {
    if(!NativeIdentityLive(owner.actor,actor))return false;
    typedef void* (__thiscall* Slot)(void*,u32);
    return NativeIdentityLive(owner.weapon,engine<Slot>(0x5a9570)(actor,originSlot));
}
static bool return_action_live(void* actor,void*& target) {
    if(!return_action.actor||!return_origin_live(return_action.owner,actor,return_action.originSlot))return false;
    typedef void* (__thiscall* Slot)(void*,u32);
    target=engine<Slot>(0x5a9570)(actor,return_action.targetSlot);
    // An accepted throw may have exhausted and retired the held item.
    if(!target)return return_action.launched!=0;
    return NativeIdentityLive(return_action.attackOwner,target)&&field<void*>(target,0x184)==return_action.fire;
}
static bool return_guard_live(void* actor) {
    return return_guard.actor&&return_origin_live(return_guard.owner,actor,return_guard.originSlot);
}
static void prune_return_identity(void* actor) {
    void* target=0;
    if(return_action.actor&&!return_action_live(actor,target))clear_return_action();
    if(return_guard.actor&&!return_guard_live(actor)){
        if(melee_return_actor==return_guard.actor&&melee_return_origin==return_guard.origin)melee_return_actor=0;
        clear_return_guard();
    }
}
static bool keep_grenade_release_pose(void* context) {
    if(quick_recover_rate(4) || !grenade_recovery_startup(context))return false;
    void* target=0;
    return (return_action.launched && return_action_live(quick_attack.actor,target) && return_action.target==quick_attack.weapon &&
            return_action.origin && return_action.origin!=quick_attack.weapon) ||
           (return_guard_live(quick_attack.actor) && return_guard.targetSlot==4 &&
            return_guard.origin && return_guard.origin!=quick_attack.weapon);
}
static bool ModernReloadVisual(void* component,void* context,void* nativeTrigger);
extern "C" void __fastcall QuickGrenadeReload(void* component,void*,u32 reload) {
    void* context=field<void*>(component,4);
    if(!context || !reload)return;
    // The original 0x60c790 visual notification resets the context and emits
    // reload animation message 2. Preserve both for every ordinary invocation.
    // Destruction and global context reset are separate, unmodified methods.
    typedef void (__thiscall* Resume)(void*,u32);
    if(!keep_grenade_release_pose(context)) {
        method<Resume>(context,0x14)(context,0);
        context=field<void*>(component,4);
        method<Resume>(context,0x30)(context,2);
    }
    *((u8*)component+0x10)=0;
}
static bool quick_attack_playing(void* weapon,u32 slot);
static void arm_return(void* actor,void* target,void* origin,u32 targetSlot) {
    clear_return_action();
    if(!origin || origin==target) return;
    typedef void* (__thiscall* Slot)(void*,u32);
    for(u32 slot=1;slot<=9;slot++) if(engine<Slot>(0x5a9570)(actor,slot)==origin) {
        if(!ActionBareCapture(return_action.owner,actor,origin)||
           !NativeIdentityCapture(return_action.attackOwner,target)){clear_return_action();return;}
        return_action.target=target;return_action.fire=field<void*>(target,0x184);
        return_action.origin=origin;return_action.originSlot=slot;return_action.targetSlot=targetSlot;
        return_action.launched=0;return_action.started=clock_ms();return_action.actor=actor;
        return;
    }
}
extern "C" void __cdecl QuickFireState(void* complete,u32 state) {
    // Both identified fire components enter state 4 at the actual launch phase.
    if(state==4 && return_action.actor && (u8*)complete+0x10==return_action.fire &&
       ActionBareLive(return_action.owner,return_action.actor,return_action.origin) &&
       NativeIdentityLive(return_action.attackOwner,return_action.target) &&
       field<void*>(return_action.target,0x184)==return_action.fire) return_action.launched=1;
    if(state==4 && melee_strike.actor && (u8*)complete+0x10==melee_strike.fire)melee_strike.launched=1;
    if(state==4 && grenade_strike.actor && (u8*)complete+0x10==grenade_strike.fire)grenade_strike.launched=1;
}
extern "C" __declspec(naked) void QuickFireStateHook() {
    __asm {
        pushfd
        pushad
        push dword ptr [esp+40]
        push ecx
        call QuickFireState
        add esp,8
        popad
        popfd
        // Replay the entire original setter, preserving its return value and flags.
        push ebp
        mov ebp,esp
        mov eax,[ebp+8]
        mov [ecx+130h],eax
        pop ebp
        ret 4
    }
}
static bool infantry_map(void* map) {
    if(!map) return false;
    // ControlMap::getName (0x659ec0) returns its std::string at +8.
    // Use BF2's existing MSVCP string comparison; no private string-layout guess.
    typedef int (__thiscall* Compare)(void*,u32,u32,const char*,u32);
    static const char name[]="InfantryPlayerInputControlMap";
    return (*engine<Compare*>(0x87f2f4))((u8*)map+8,0,0xffffffffu,name,sizeof(name)-1)==0;
}
static bool default_reload_map(void* map) {
    if(!map)return false;
    typedef int (__thiscall* Compare)(void*,u32,u32,const char*,u32);
    static const char name[]="defaultPlayerInputControlMap";
    return (*engine<Compare*>(0x87f2f4))((u8*)map+8,0,0xffffffffu,name,sizeof(name)-1)==0;
}
static bool reload_map(void* map) {return infantry_map(map) || default_reload_map(map);}
static bool grenade_binding(u32 action) {
    if(action==17 && RuntimeConfig.quickGrenade) return grenade_for(local_actor())!=0;
    if(action==14 && RuntimeConfig.quickMelee) return melee_for(local_actor())!=0;
    return false;
}

// Physical binding results precede HUD/cycle-generated slot selection. Keep the
// two bindings separate: an inactive secondary must not erase a held primary.
struct ShortcutSource { void* actor; u32 primary,secondary; };
static ShortcutSource grenade_source,melee_source,weapon_mode_source,inspect_source,inspect_default_source;
static bool suppress_melee_binding(void* map);
static bool mcx_binding_enabled(void*);
static bool authored_optic_binding_enabled(void*);
static bool McxRBindingOwned(void*);
static void record_shortcut(void* map,u32 action,bool secondary,bool down) {
    if(action!=14 && action!=16 && action!=17 && action!=32) return;
    bool infantry=infantry_map(map);
    if(!infantry && !(action==32 && default_reload_map(map)))return;
    ShortcutSource* source=action==17?&grenade_source:action==14?&melee_source:action==16?&weapon_mode_source:action==32?(infantry?&inspect_source:&inspect_default_source):0;
    if(!source) return;
    void* actor=local_actor();
    if(source->actor!=actor) {source->primary=source->secondary=0;source->actor=actor;}
    if(secondary) source->secondary=down;
    else {source->primary=down;source->secondary=0;}
}
static bool shortcut_down(ShortcutSource* source) {
    return source->actor && source->actor==local_actor() && (source->primary || source->secondary);
}
namespace DiveP0 { static void binding(bool,bool); }
namespace AirborneP0 { static void binding(u32 action,bool primary,bool down,void* map,const void* binding,void* device); }
namespace JetP1 { static void binding(u32 action,bool primary,void* binding,void* device); }
namespace SwimRuntime {
    static bool watchBinding(u32 action);
    static void recordBinding(int mapKind,bool secondary,u32 action,const void* binding,bool held);
    static unsigned readInput(void* ring,void* packet);
}

static int swim_binding_map(void* map,u32 action) {
    if (!SwimRuntime::watchBinding(action)) return -1;
    if (infantry_map(map)) return 0;
    return default_reload_map(map) ? 1 : -1;
}

static bool probe_shortcut_alongside_native(void* map,u32 action) {
    if(action==32)return reload_map(map)&&(RuntimeConfig.inspectMode||McxRBindingOwned(map));
    return ((action==14||action==16)&&mcx_binding_enabled(map))||(action==14&&authored_optic_binding_enabled(map));
}

extern "C" bool __cdecl ReadGrenadePrimary(void* map,void* device,void* binding,float dt,u32 action) {
    // N-03a: the configured multi-zoom modifier is reserved while usable.
    if(WeaponMultiZoomBindingOwnsKey(binding))return false;
    // N-01: suppress only the binding that owns the configured toggle key
    // (keyboard kind 2/3 at +4, virtual key at +0xC), and only while this press
    // is still short. Reaching the hold threshold releases the original binding
    // so T's tactical-comm/tooltip action can fire; other keyboard bindings,
    // mouse buttons and axis reads keep their original path.
    if(LensThermalKeyDown()&&LensThermalBindingOwnsKey(binding)&&!thermal_toggle_long_press)return false;
    typedef bool (__thiscall* Read)(void*,void*,void*,float);
    const int swimMap=swim_binding_map(map,action);
    if(swimMap>=0){
        u32 held[12];for(u32 i=0;i<12;i++)held[i]=((u32*)binding)[i];held[10]=0;
        SwimRuntime::recordBinding(swimMap,false,action,binding,engine<Read>(0x6ae910)(map,device,held,dt));
    }
    if(probe_shortcut_alongside_native(map,action)) {
        u32 held[12];for(u32 i=0;i<12;i++)held[i]=((u32*)binding)[i];held[10]=0;
        record_shortcut(map,action,false,engine<Read>(0x6ae910)(map,device,held,dt));
        return engine<Read>(0x6ae910)(map,device,binding,dt);
    }
    u32 copy[12];
    if((action==14 || action==17) && infantry_map(map) && grenade_binding(action)) {
        for(u32 i=0;i<12;i++) copy[i]=((u32*)binding)[i];
        copy[10]=0; // repeat delay zero exposes held state through the game's own device.
        binding=copy;
    }
    bool down=engine<Read>(0x6ae910)(map,device,binding,dt);
    record_shortcut(map,action,false,down);
    if(action==37 && infantry_map(map)) DiveP0::binding(down,false);
    if((action==9||action==38) && infantry_map(map)){AirborneP0::binding(action,true,down,map,binding,device);JetP1::binding(action,true,binding,device);}
    return down && !(action==14 && suppress_melee_binding(map));
}

extern "C" bool __cdecl ReadGrenadeSecondary(void* map,void* binding,float dt,u32 action) {
    // N-03a: same scoped reservation for the secondary binding.
    if(WeaponMultiZoomBindingOwnsKey(binding))return false;
    // N-01: same scoped suppression for the secondary binding. A short press is
    // withheld; a held press releases the original action. Mouse bindings
    // (kind==1) and other keyboard bindings are untouched.
    if(LensThermalKeyDown()&&LensThermalBindingOwnsKey(binding)&&!thermal_toggle_long_press)return false;
    typedef bool (__thiscall* Read)(void*,void*,float);
    const int swimMap=swim_binding_map(map,action);
    const u32 bindingKind=field<u32>(binding,4);
    if(swimMap>=0&&(bindingKind==2||bindingKind==3)){
        u32 held[12];for(u32 i=0;i<12;i++)held[i]=((u32*)binding)[i];held[10]=0;
        SwimRuntime::recordBinding(swimMap,true,action,binding,engine<Read>(0x6aee40)(map,held,dt));
    }
    if(probe_shortcut_alongside_native(map,action)) {
        u32 held[12];for(u32 i=0;i<12;i++)held[i]=((u32*)binding)[i];held[10]=0;
        record_shortcut(map,action,true,engine<Read>(0x6aee40)(map,held,dt));
        return engine<Read>(0x6aee40)(map,binding,dt);
    }
    u32 copy[12];
    if((action==14 || action==17) && infantry_map(map) && grenade_binding(action)) {
        for(u32 i=0;i<12;i++) copy[i]=((u32*)binding)[i];
        copy[10]=0;
        binding=copy;
    }
    bool down=engine<Read>(0x6aee40)(map,binding,dt);
    record_shortcut(map,action,true,down);
    if(action==37 && infantry_map(map)) DiveP0::binding(down,true);
    if((action==9||action==38) && infantry_map(map))AirborneP0::binding(action,false,down,map,binding,0);
    return down && !(action==14 && suppress_melee_binding(map));
}

extern "C" __declspec(naked) void GrenadeBindingPrimary() {
    __asm {
        push ebp
        mov ebp,esp
        push dword ptr [edi+0ch]
        push dword ptr [ebp+10h]
        push dword ptr [ebp+0ch]
        push dword ptr [ebp+8]
        push ecx
        call ReadGrenadePrimary
        add esp,20
        pop ebp
        ret 12
    }
}
extern "C" __declspec(naked) void GrenadeBindingSecondary() {
    __asm {
        push ebp
        mov ebp,esp
        push dword ptr [edi+0ch]
        push dword ptr [ebp+0ch]
        push dword ptr [ebp+8]
        push ecx
        call ReadGrenadeSecondary
        add esp,16
        pop ebp
        ret 8
    }
}

static void *grenade_actor,*grenade_target,*grenade_origin;
static u32 grenade_down,grenade_phase,grenade_started,grenade_preparing_at;
static u32 grenade_selection_pending;
#include "action_core/ActionButtonEdges.h"
static bool other_selection(void* packet,u32 ownAction,const u32* sampledLowMask=0) {
    const u32 flags=sampledLowMask?*sampledLowMask:field<u32>(packet,0x100);
    u32 high=sampledLowMask?0:field<u32>(packet,0x104);
    for(u32 i=14;i<=22;i++) if(i!=ownAction && (flags&(1u<<i)) && field<float>(packet,i*4)>0.5f) return true;
    if(sampledLowMask)high=field<u32>(packet,0x104);
    for(u32 i=45;i<=61;i++) if((i==45||i==60||i==61) && (high&(1u<<(i-32))) && field<float>(packet,i*4)>0.5f) return true;
    return false;
}
extern "C" void __cdecl GrenadeInput(void* ring,void* packet) {
    if(!RuntimeConfig.quickGrenade) {grenade_actor=0;grenade_phase=grenade_down=0;return;}
    u32 flags=packet?field<u32>(packet,0x100):0;
    u32 down=packet && shortcut_down(&grenade_source);
    bool admitted=packet && (flags&(1u<<17)) && field<float>(packet,17*4)>0.5f;
    void* actor=packet?local_actor():0;
    bool edge=actioninput::sampleButton(down,grenade_down).pressed;
    if(!actor || actor!=grenade_actor || !ring || field<u32>(ring,0x38)) {
        grenade_actor=actor;grenade_phase=0;return;
    }
    if(!down && !grenade_phase) return;
    void* weapon=grenade_for(actor);
    if(!weapon) {grenade_phase=0;return;}
    // Convert the held slot action back to a single native equipment-selection press.
    if(flags&(1u<<17)) *((float*)packet+17)=(edge && admitted && !grenade_phase && !(return_action.actor==actor && return_action.targetSlot==4))?1.0f:0.0f;
    if(other_selection(packet,17,&flags)) {grenade_phase=0;return;}
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)actor+0x154;
    void* current=method<Current>(control,0x74)(control,0);
    if(edge && !grenade_phase) {
        if(!admitted)return;
        if(return_action.actor==actor && return_action.targetSlot==4) return;
        clear_return_action();
        clear_quick_attack(); // Prior throw must not own this new entry's animation.
        grenade_target=weapon;grenade_origin=current;grenade_phase=1;grenade_started=clock_ms();
        grenade_selection_pending=RuntimeConfig.quickFast && !RuntimeConfig.quickDrawPercent && current!=weapon;
        if(!grenade_selection_pending && current!=weapon)begin_quick_equip(actor,weapon,4);
    }
    if(!grenade_phase) return;
    void* fire=field<void*>(weapon,0x184);
    bool prepared=current==weapon && field<u8>(weapon,0x1cc) && field<u8>(fire,0x138)!=0;
    if(weapon!=grenade_target ||
       (current!=weapon && current!=grenade_origin) ||
       (grenade_phase==1 && clock_ms()-grenade_started>5000) ||
       (grenade_phase==2 && !prepared && clock_ms()-grenade_preparing_at>5000)) {grenade_phase=0;return;}
    if(grenade_selection_pending) {
        *((float*)packet+17)=0.0f;
        // Classify while the origin remains selected, instead of displaying
        // the grenade idle pose during the tap/hold threshold.
        if(down && clock_ms()-grenade_started<RuntimeConfig.grenadeMs)return;
        grenade_selection_pending=0;
        if(current!=weapon) {
            *((u32*)((u8*)packet+0x100))|=1u<<17;
            *((float*)packet+17)=1.0f;
            begin_quick_equip(actor,weapon,4);
            return; // Never emit fire before the engine acknowledges selection.
        }
    }
    // A held preparation may be temporarily suppressed during movement. Keep
    // ownership instead of treating inactive equipment as an unrelated choice.
    if(grenade_phase==2 && (!(flags&(1u<<8)) || !(flags&(1u<<31)))) {
        if(!down)grenade_phase=0; // never blindly replay an unacknowledged release
        return;
    }
    if(current!=weapon || !field<u8>(weapon,0x1cc)) return;
    if(grenade_phase==1) {
        // Native fire may reject a pulse while the previous sprint state is
        // still active, even after this frame asks to walk. Wait for its ack.
        if(method<BoolMethod>(control,0xf8)(control))return;
        // Transient action-mask restrictions defer an unissued request, bounded by
        // the existing timeout. Never retry after an attack pulse was emitted.
        if(!(flags&(1u<<8)) || !(flags&(1u<<31))) return;
        // Wait for the real equip deadline/ammo busy state before emitting a pulse.
        // Primary fire does NOT acknowledge +138; only alternate fire prepares.
        if(engine<BusyMethod>(0x5e0510)(weapon,fire,false)) return;
        u32 state=field<u32>(fire,0x120);
        if(state>1) return;
        if(!down) {
            begin_quick_attack(actor,weapon,4);
            arm_return(actor,weapon,grenade_origin,4);
            grenade_strike.actor=actor;grenade_strike.target=weapon;grenade_strike.fire=fire;
            grenade_strike.started=clock_ms();grenade_strike.launched=0;
            *((float*)packet+8)=1.0f;
            grenade_phase=0; // one primary-fire sample, never retry until another key press
            return;
        }
        if(clock_ms()-grenade_started<RuntimeConfig.grenadeMs) return;
        grenade_phase=2;grenade_preparing_at=clock_ms();
    }
    // Long press owns only alternate fire. Preserve independent physical left fire.
    bool hold=down || !prepared;
    *((float*)packet+31)=hold?1.0f:0.0f;
    if(!hold) {
        begin_quick_attack(actor,weapon,4);
        arm_return(actor,weapon,grenade_origin,4);
        grenade_strike.actor=actor;grenade_strike.target=weapon;grenade_strike.fire=fire;
        grenade_strike.started=clock_ms();grenade_strike.launched=0;
        grenade_phase=0;
    }
}

static void *melee_actor,*melee_target,*melee_origin;
static u32 melee_down,melee_pending,melee_started;
// A gesture belongs to one quick-melee cycle; never a general fire FIFO.
static u32 melee_cycle,melee_repeat_started,melee_repeat_press;
static u32 melee_buffered,melee_buffer_started,melee_buffer_cycle;
static void* melee_buffer_origin;
static u32 melee_buffer_slot;
static void clear_melee_buffer() {melee_buffered=melee_repeat_press=0;}
static bool suppress_melee_binding(void* map) {
    if(!RuntimeConfig.quickMelee || !infantry_map(map))return false;
    void* actor=local_actor();
    prune_return_identity(actor);
    return actor && ((actor==melee_actor && melee_pending) ||
        (actor==return_action.actor && return_action.targetSlot==1) || actor==melee_return_actor || actor==melee_strike.actor ||
        (actor==return_guard.actor && return_guard.targetSlot==1));
}
#include "action_core/MeleeChainP1.h"
extern "C" void __cdecl MeleeInput(void* ring,void* packet) {
    if(!RuntimeConfig.quickMelee) {MeleeP1Cancel(melee_actor,1);melee_actor=0;melee_down=0;return;}
    u32 flags=packet?field<u32>(packet,0x100):0;
    // Track real releases even while the binding output is suppressed upstream.
    u32 down=packet && shortcut_down(&melee_source);
    bool admitted=packet && (flags&(1u<<14)) && field<float>(packet,14*4)>0.5f;
    const auto buttons=actioninput::sampleButton(down,melee_down);
    bool edge=buttons.pressed;bool released=buttons.released;
    void* actor=packet?local_actor():0;
    if(!actor || actor!=melee_actor || !ring || ring!=melee_p1_ring || field<u32>(ring,0x38) || !MeleeP1Alive(actor)) {MeleeP1Cancel(melee_actor,2);melee_actor=actor;melee_p1_ring=ring;return;}
    MeleeP1Observe(actor);
    if(other_selection(packet,14) || ((flags&(1u<<8))&&field<float>(packet,8*4)>.5f) || ((field<u32>(packet,0x104)&1)&&field<float>(packet,32*4)>.5f)) {MeleeP1Cancel(actor,3);return;}
    u32 now=clock_ms();
    typedef void* (__thiscall* Slot)(void*,u32);
    bool cycleBusy=melee_pending==2 || melee_strike.actor==actor || melee_return_actor==actor ||
        (return_action.actor==actor && return_action.targetSlot==1) ||
        (return_guard.actor==actor && return_guard.targetSlot==1);
    // One short tap may buffer during equip, strike or return. No unbounded FIFO.
    // Its lifetime spans a native knife cycle, not the old 100ms return-only gap.
    if(edge){++MeleeChainP1Debug.presses;}
    if(edge && cycleBusy) {melee_repeat_press=1;melee_repeat_started=now;}
    if(down && melee_repeat_press && now-melee_repeat_started>=MeleeP1TapMs){
        melee_keep_knife=1;clear_melee_buffer();
    }
    if(released && melee_repeat_press) {
        melee_repeat_press=0;
        if(now-melee_repeat_started<MeleeP1TapMs && !melee_buffered && cycleBusy && !melee_keep_knife) {
            for(u32 slot=1;slot<=9;slot++)if(engine<Slot>(0x5a9570)(actor,slot)==melee_origin) {
                ++MeleeChainP1Debug.queued;melee_buffered=1;melee_buffer_started=now;melee_buffer_cycle=melee_cycle;
                melee_buffer_origin=melee_origin;melee_buffer_slot=slot;break;
            }
        }
    }
    // Expiring an old queued tap must not erase a new physical gesture.
    if(melee_buffered && now-melee_buffer_started>=MeleeP1BufferMs){
        ++MeleeChainP1Debug.expired;melee_buffered=0;
    }
    if(melee_buffered && (melee_buffer_cycle!=melee_cycle ||
       engine<Slot>(0x5a9570)(actor,melee_buffer_slot)!=melee_buffer_origin || melee_for(actor)!=melee_target ||
       ((flags&(1u<<8)) && field<float>(packet,8*4)>.5f) ||
       ((field<u32>(packet,0x104)&1) && field<float>(packet,32*4)>.5f))){++MeleeChainP1Debug.expired;clear_melee_buffer();}
    if(melee_keep_knife && !melee_strike.actor){
        ++MeleeChainP1Debug.keptKnife;MeleeP1Cancel(actor,5);
        *(u32*)((u8*)packet+0x100)|=1u<<14;*((float*)packet+14)=1.0f;return;
    }
    if(return_guard.actor==actor && return_guard.targetSlot==1) {
        if(flags&(1u<<14))*((float*)packet+14)=0.0f;
        return;
    }
    if(melee_strike.actor) {
        void* target=melee_for(actor);
        if(actor!=melee_strike.actor || target!=melee_strike.target || !target ||
           field<void*>(target,0x184)!=melee_strike.fire ||
           clock_ms()-melee_strike.started>(melee_strike.launched?30000u:5000u)){MeleeP1Cancel(actor,4);return;}
        else if(!melee_strike.launched || field<u32>(melee_strike.fire,0x120)!=0 ||
                engine<BusyMethod>(0x5e0510)(target,0,false) ||
                (quick_rhythm_enabled(1) && quick_attack_playing(target,1))) {
            if(flags&(1u<<14))*((float*)packet+14)=0.0f;
            return;
        } else {
            if(melee_keep_knife){++MeleeChainP1Debug.keptKnife;MeleeP1Cancel(actor,5);return;}
            if(down && melee_repeat_press){if(flags&(1u<<14))*((float*)packet+14)=0.0f;return;}
            if(melee_buffered){
                // Stay on the same knife; do not route the pending tap through a gun draw.
                if(return_action.actor==actor&&return_action.targetSlot==1)clear_return_action();
                melee_ready_wait=0;
            } else {
                if(!melee_ready_wait){melee_ready_wait=1;melee_ready_at=now;}
                if(now-melee_ready_at<MeleeP1LinkMs)return;
                melee_ready_wait=0;
            }
            melee_strike.actor=0;
        }
    }
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)actor+0x154;
    void* current=method<Current>(control,0x74)(control,0);
    if(melee_return_actor) {
        typedef void* (__thiscall* Slot)(void*,u32);
        void* origin=engine<Slot>(0x5a9570)(actor,melee_return_slot);
        if(actor!=melee_return_actor || origin!=melee_return_origin ||
           current==origin || clock_ms()-melee_return_started>5000) melee_return_actor=0;
        else {
            if(flags&(1u<<14)) *((float*)packet+14)=0.0f;
            return;
        }
    }
    if(return_action.actor==actor && return_action.targetSlot==1) {
        if(flags&(1u<<14)) *((float*)packet+14)=0.0f;
        return;
    }
    bool replay=false;
    if(melee_buffered && !melee_pending && !down && (current==melee_buffer_origin || current==melee_target)) {
        replay=true;edge=true;admitted=true;melee_buffered=0;
        flags|=1u<<14;*(u32*)((u8*)packet+0x100)=flags;
    }
    if(!down && !melee_pending && !replay) return;
    void* weapon=melee_for(actor);
    if(!weapon) {melee_pending=0;return;}
    if(flags&(1u<<14)) *((float*)packet+14)=(replay && !melee_pending && current!=weapon)?1.0f:0.0f;
    if(edge && !melee_pending) {
        // A press consumed while busy cannot reappear when completion occurs in
        // this same frame. It must have been admitted by the binding reader.
        if(!admitted)return;
        clear_return_action();
        ++melee_cycle;clear_melee_buffer();melee_ready_wait=melee_keep_knife=0;
        if(replay&&current==weapon)++MeleeChainP1Debug.chained;
        melee_target=weapon;melee_origin=replay?melee_buffer_origin:current;melee_pending=replay?2:1;melee_started=clock_ms();
        // Do not select speculatively: a skipped startup cannot be restored
        // after discovering that the physical gesture was a long press.
        if(replay && current!=weapon)begin_quick_equip(actor,weapon,1);
    }
    if(!melee_pending) return;
    if(weapon!=melee_target || (current!=weapon && current!=melee_origin) || clock_ms()-melee_started>5000) {melee_pending=0;return;}
    if(melee_pending==1) {
        // Commit selection only after classifying this physical gesture.
        if(now-melee_started>=MeleeP1TapMs) {
            melee_pending=0;clear_melee_buffer();
            if(quick_equip.actor==actor && quick_equip.slot==1)clear_quick_equip();
            *(u32*)((u8*)packet+0x100)|=1u<<14;
            *((float*)packet+14)=1.0f;
            return;
        }
        if(down)return;
        melee_pending=2;
        if(current!=weapon){
            *(u32*)((u8*)packet+0x100)|=1u<<14;*((float*)packet+14)=1.0f;
            begin_quick_equip(actor,weapon,1);
        }
    }
    if(!(flags&(1u<<8)) || current!=weapon || !field<u8>(weapon,0x1cc)) return;
    if(method<BoolMethod>(control,0xf8)(control))return;
    void* fire=field<void*>(weapon,0x184);
    if(engine<BusyMethod>(0x5e0510)(weapon,fire,false) || field<u32>(fire,0x120)>1) return;
    arm_return(actor,weapon,melee_origin,1);
    begin_quick_attack(actor,weapon,1);
    melee_strike.actor=actor;melee_strike.target=weapon;melee_strike.fire=fire;
    melee_strike.started=clock_ms();melee_strike.launched=0;
    *((float*)packet+8)=1.0f;melee_pending=0;
    ++MeleeChainP1Debug.issued;MeleeChainP1Debug.lastIssue=now;
    MeleeChainP1Debug.fireState=field<u32>(fire,0x120);
}

static bool quick_attack_playing(void* weapon,u32 slot) {
    void* animation=field<void*>(weapon,0x1a4);
    void* context=animation?field<void*>(animation,4):0;
    if(!context)return false;
    if(slot==4 && field<u8>(context,0x59) && grenade_recovery_startup(context))return true;
    u32 messages=slot==4?23u:1u;
    if((field<u32>(context,8)|field<u32>(context,0x10))&messages)return true;
    void* head=field<void*>(context,0x60);
    if(!head || field<u32>(context,0x64)>256)return false;
    void* node=field<void*>(head,0);
    for(u32 n=0;node && node!=head && n<256;n++,node=field<void*>(node,0)) {
        void* instance=field<void*>(node,8);
        void* trigger=instance?field<void*>(instance,0xc):0;
        if(!trigger || !((field<void*>(trigger,0)==engine<void*>(0x941408) && (field<u32>(trigger,0x30)&messages)) || tracked_grenade_recovery(instance,context)))continue;
        void* bundle=field<void*>(instance,8);
        // A held final pose is not unfinished playback. Waiting for its weight
        // to vanish can deadlock return when the mod uses a zero fade-out.
        if(bundle && field<float>(instance,0x10)<field<float>(bundle,0x1c) && field<float>(instance,0x28)>0.0f)return true;
    }
    return false;
}
#include "action_core/EquipmentReturnService.h"
static void refresh_movement_guards(void* ring,void* packet,void* actor) {
    bool blocked=!actor || !ring || !packet || field<u32>(ring,0x38);
    if(return_guard.actor) {
        if(blocked || !return_guard_live(actor) || clock_ms()-return_guard.started>5000 ||
           other_selection(packet,return_guard.originSlot+13))clear_return_guard();
        else {
            typedef void* (__thiscall* Current)(void*,u32);
            void* control=(u8*)actor+0x154;
            if(method<Current>(control,0x74)(control,0)==return_guard.origin) {
                typedef void* (__thiscall* Query)(void*,u32);
                void* origin=return_guard.origin;
                void* iface=method<Query>(origin,0xc)(origin,*engine<u32*>(0x91c3dc));
                if(iface!=(u8*)origin+0x170 || (field<u8>(origin,0x1cc) && !engine<BusyMethod>(0x5e0510)(origin,0,false)))clear_return_guard();
            }
        }
    }
    if(grenade_strike.actor) {
        void* weapon=blocked?0:grenade_for(actor);
        if(blocked || !RuntimeConfig.quickGrenade || grenade_strike.actor!=actor || weapon!=grenade_strike.target ||
           !weapon || field<void*>(weapon,0x184)!=grenade_strike.fire || other_selection(packet,17) ||
           clock_ms()-grenade_strike.started>(grenade_strike.launched?30000u:5000u))grenade_strike.actor=0;
        else if(grenade_strike.launched && field<u32>(grenade_strike.fire,0x120)==0 &&
                (!field<u8>(weapon,0x1cc) || !engine<BusyMethod>(0x5e0510)(weapon,0,false)) &&
                (!quick_rhythm_enabled(4) || !quick_attack_playing(weapon,4)))grenade_strike.actor=0;
    }
}
static bool quick_movement_active(void* actor) {
    return actor && ((grenade_actor==actor && grenade_phase) || (melee_actor==actor && melee_pending) ||
        melee_strike.actor==actor || grenade_strike.actor==actor || return_action.actor==actor ||
        melee_return_actor==actor || return_guard.actor==actor);
}
static bool grenade_action_allows_jump(void* actor) {
    if(!actor || !RuntimeConfig.quickGrenade || return_guard.actor==actor ||
       melee_strike.actor==actor || (melee_actor==actor && melee_pending))return false;
    void* weapon=grenade_for(actor);
    if(!weapon || !field<u8>(weapon,0x1cc))return false;
    void* fire=field<void*>(weapon,0x184);
    bool owned=(grenade_actor==actor && grenade_phase==2 && grenade_target==weapon) ||
        (grenade_strike.actor==actor && grenade_strike.target==weapon && grenade_strike.fire==fire);
    if(!owned)return false;
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)actor+0x154;
    if(method<Current>(control,0x74)(control,0)!=weapon)return false;
    // Only after the engine has entered preparation/throw/release. Selection,
    // unacknowledged attack and return readiness retain the existing protection.
    u32 state=field<u32>(fire,0x120);
    return state>=2 && state<=4;
}

// This wrapper is used ONLY by the strafe-suppression call at 0x5a7c68.
// Do not change the actual sprint state or its other consumers (gear/stamina).
extern "C" bool __fastcall OmniStrafePredicate(void* iface,void*) {
    bool sprint=method<BoolMethod>(iface,0xf8)(iface);
    if(sprint && RuntimeConfig.omniSprint) {
        void* actor=local_actor();
        if(actor && (u8*)actor+0x154==(u8*)iface) return false;
    }
    return sprint;
}

static void ProneSprintClassify(void* actor,void* copy);
extern "C" void __cdecl OmniClassifyAxes(void* actor,void* copy) {
    ProneSprintClassify(actor,copy);
    if(RuntimeConfig.omniSprint!=2 || !actor || actor!=local_actor()) return;
    // 0x4ee050 receives a BY-VALUE 0x118-byte input packet. Only this disposable
    // classifier copy is changed, never the actual movement/input packet.
    u32 flags=field<u32>(copy,0x100);
    float f=(flags&8)?field<float>(copy,12):0.0f;
    float s=(flags&1)?field<float>(copy,0):0.0f;
    // Ignore non-finite axes; sign-independent movement replaces forward-only.
    if((field<u32>(&f,0)&0x7f800000)==0x7f800000)f=0;
    if((field<u32>(&s,0)&0x7f800000)==0x7f800000)s=0;
    bool moving=f>0 || f<0 || s>0 || s<0;
    *((float*)copy+3)=moving?1.0f:0.0f;
    *((u32*)((u8*)copy+0x100))=flags|8;
}

extern "C" __declspec(naked) void OmniSprintRequest() {
    __asm {
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,0fffffff0h
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        lea eax,[ebp+40]
        push eax
        push dword ptr [ebp+24]
        call OmniClassifyAxes
        add esp,8
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        // Replay exactly the original 5-byte prologue, including TEST flags.
        push ebp
        mov ebp,esp
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,0ee055h
        xchg eax,[esp]
        test ecx,ecx
        ret
    }
}

static void RoundAmmoObserveLocal();
// Opt-in observer only: no state repair, input synthesis, I/O, or OS queries.
static u32 InputFocusSample(u32 stage,void* ring,void* packet,u32 reasons,u32 call=0) {
    using namespace InputFocusDiag;
    if(InputFocusTrace.enabled!=1)return 0;
    if(stage==InputFocusDiag::Entry)RoundAmmoObserveLocal();
    Row r={};r.stage=stage;r.reasons=reasons;r.call=call;r.now=clock_ms();
    r.ring=(u32)ring;r.packet=(u32)packet;
    r.serial=ring?field<u32>(ring,0x28):0;r.block=ring?field<u32>(ring,0x38):0;
    r.filters=ring?field<u32>(ring,0x20):0;
    void* actor=local_actor();r.actor=(u32)actor;r.lastActor=(u32)last_actor;
    if(!packet)r.reasons|=NoPacket;if(!actor)r.reasons|=NoActor;
    if(r.block)r.reasons|=Blocked;if(actor!=last_actor)r.reasons|=ActorChanged;
    r.validLow=packet?field<u32>(packet,0x100):0;r.validHigh=packet?field<u32>(packet,0x104):0;
    const u32 actions[8]={0,3,8,9,13,31,37,38};
    for(u32 i=0;i<8;++i)r.actions[i]=packet?field<u32>(packet,actions[i]*4):0;
    const u32* a=(const u32*)&aim_state;const u32* b=(const u32*)&sprint_state;const u32* c=(const u32*)&crouch_state;
    for(u32 i=0;i<4;++i){r.aim[i]=a[i];r.sprint[i]=b[i];r.crouch[i]=c[i];}
    r.aimHeld=aim_held;r.lastZoom=(u32)last_zoom;
    r.currentStance=actor?field<u32>(actor,0x230):0xffffffffu;
    r.requestedStance=actor?field<u32>(actor,0x234):0xffffffffu;
    if(actor){
        if(grenade_actor==actor&&grenade_phase)r.quickMask|=1;
        if(melee_actor==actor&&melee_pending)r.quickMask|=2;
        if(melee_strike.actor==actor)r.quickMask|=4;if(grenade_strike.actor==actor)r.quickMask|=8;
        if(return_action.actor==actor)r.quickMask|=16;if(melee_return_actor==actor)r.quickMask|=32;
        if(return_guard.actor==actor)r.quickMask|=64;
    }
    r.haveInput=have_input;r.rawAim=raw_aim;
    r.dedupMatch=ring&&packet&&processed_ring==ring&&processed_packet==packet&&processed_serial==r.serial&&processed_block==r.block;
    r.aimMode=RuntimeConfig.aimMode;r.sprintMode=RuntimeConfig.sprintMode;r.crouchMode=RuntimeConfig.crouchMode;
    r.aimMs=RuntimeConfig.aimMs;r.sprintMs=RuntimeConfig.sprintMs;
    return publish(r);
}

// z is the DefaultZoomComp interface at complete-object + 0x10.
static bool eligible(void* z) {
    if (!RuntimeConfig.aimMode || !have_input || !z) return false;
    void* w = field<void*>(z, -4); // owner weapon, [z - 4]
    if (!w || !field<u8>(w, 0x1cc)) return false;
    void* t = field<void*>(z, 0x20);
    if (!t || field<u32>(t, 8) != 31) return false; // c_PIAltFire
    u32 begin = field<u32>(t, 0x18), end = field<u32>(t, 0x1c);
    if (!begin || end < begin || end - begin < 8) return false;

    // Reuse the game's own local-view ownership guard.
    void* root = (u8*)z - 0x10;
    if (!engine<BoolMethod>(0x606830)(root)) return false;
    void* wiface = (u8*)w + 0x170;
    void* player = method<PtrMethod>(wiface, 0x64)(wiface);
    if (!player) return false;
    void* controlled = method<PtrMethod>(player, 0x44)(player);
    if (!controlled) return false;
    void* object_template = field<void*>(controlled, 0x14);
    if (!object_template) return false;
    // Same Soldier type test as BF2's onlyZoomWhenProne check.
    return method<IntMethod>(object_template, 0x10)(object_template) ==
        *engine<u32*>(0x91c240);
}

static bool playing_reload(void* context);
static bool ReloadPostureAcceptedPlaying(void* context);
static bool playing_message(void* context,u32 message);
static void* bolt_auto_event;
static bool BoltKeepAutoZoom(void* zoom);
static bool bolt_template(void* z) {
    void* t=z?field<void*>(z,0x20):0;
    return t&&field<u8>(t,0x30)!=0; // native zoomOutAfterFire
}
static bool bolt_playing(void* animation) {
    if(!animation)return false;
    // DefaultAnimationComp owns both the queued shift and its accepted timer.
    // A native message can play through a child trigger with a different type.
    if(field<void*>(animation,0)==engine<void*>(0x8f6ca0)&&
       (field<u8>(animation,0x14)||field<u32>(animation,0x18)))return true;
    void* context=field<void*>(animation,4);
    return context&&(((field<u32>(context,8)|field<u32>(context,0x10))&32)!=0||playing_message(context,32));
}
static u32 zoom_level_count(void* z) {
    void* t=z?field<void*>(z,0x20):0;if(!t)return 0;
    u32 b=field<u32>(t,0x18),e=field<u32>(t,0x1c);
    if(!b||e<b||e-b>256||((e-b)&3))return 0;
    return (e-b)>>2;
}

static bool FireAimReconcileBusy(void*,void*);
static bool EquipmentAdsSwitchBlocks(void* zoom);
static bool VaultBlocksAim(void* zoom);
static bool VaultOwnsJump(void* actor);
static void VaultInput(void*,void*,bool,u32&);
static void VaultSuspendForSwim();
namespace VaultPresentation {
    static long publishedGeneration();
    static void cancelObserved(long);
}
static void reconcile(void* z, bool notify) {
    if(RuntimeConfig.aimMode==2 && z!=last_zoom) {
        if(aim_cycle_zoom&&aim_cycle_zoom!=z)aim_cycle_zoom=0;
        if(last_zoom) {
            InputFocusSample(InputFocusDiag::ZoomReset,0,0,InputFocusDiag::ZoomChanged);
            reset(&aim_state,raw_aim,clock_ms(),RuntimeConfig.aimMs);
            aim_held=raw_aim;
        }
        last_zoom=z;
    }
    void* w = field<void*>(z, -4);
    // Native event 7 advances the current index through the zoom-factor vector
    // and wraps the last level to hip. Hybrid mode previously collapsed this
    // to 1/0. On a short release from latched ADS, reproduce one native step.
    if(RuntimeConfig.aimMode==2 && aim_cycle_zoom==z && !raw_aim) {
        aim_cycle_zoom=0;
        u32 current=field<u32>(z,0xc),count=zoom_level_count(z);
        if(current && count>=2 && current<count) {
            u32 next=(current+1<count)?current+1:0;
            if(!next)ReloadZoomUserExit(z);
            engine<SetZoomMethod>(0x606c20)((u8*)z-0x10,next,false);
            u32 actual=field<u32>(z,0xc);
            aim_state.latched=actual?1:0; aim_held=actual?1:0;
            if(notify && current!=actual) {
                void* animation=field<void*>(w,0x190);
                if(animation)method<VoidMethod>(animation,0x88)(animation);
            }
            return;
        }
        // If the component left ADS before the release is reconciled, treat the
        // gesture as an exit instead of replaying a stale magnification step.
        aim_state.latched=0; aim_held=0;
    }
    u32 currentLevel=field<u32>(z,0xc);
    u32 desired = aim_held ? (currentLevel?currentLevel:WeaponMultiZoomEntryLevel(z,w)) : 0;
    if(desired&&EquipmentAdsSwitchBlocks(z))return;
    // Holding an already-aimed multi-level weapon must preserve its current
    // magnification. Only a fresh entry from hip is forced to level 1.
    if (desired == currentLevel) return;
    if (desired) {
        // Accepted reload entry belongs to a fresh input packet. A failed press
        // or an old held/latch value must not become a delayed Update retry.
        void* actor=local_actor();
        if(!currentLevel&&actor&&inspect_weapon(actor)==w&&ReloadReentrySession(actor,w))return;
        void* ac=field<void*>(w,0x1a4);void* ctx=ac?field<void*>(ac,4):0;
        if(bolt_template(z)) {
            // The engine's forced zoom-out is followed by message 32 (shift).
            // Do not turn ADS back on in the gap before that message is played.
            if(field<u8>(z,0x1c)||field<u8>(z,0x15)||bolt_playing(ac))return;
            // The normal branch cannot publish shift until zoom-out finishes.
            // Follow its real context/animation state, not a guessed frame delay.
            if(ctx&&((field<u32>(ctx,8)&4)||playing_message(ctx,4)))return;
            void* ammo=field<void*>(w,0x194);
            if(ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5420)&&field<u32>(ammo,0x3c)==1)return;
        }
        // DefaultAmmoComp state 2 precedes reload playback and is deliberately
        // excluded by the native busy predicate (0x605220 checks >2). Preserve
        // native zoom-out during that window instead of re-entering held ADS.
        void* ammo=field<void*>(w,0x194);
        if(ammo && field<void*>(ammo,0)==engine<void*>(0x8f5420) &&
           field<u32>(ammo,0x3c)==2)return;
        // Delay ADS re-entry while standard first-person reload playback lives.
        // Do not change reload timing, ADS exit, or event/animation notifications.
        void* animation1p=field<void*>(w,0x1a4);
        void* context=animation1p?field<void*>(animation1p,4):0;
        if(context && playing_reload(context))return;
        // Preserve stance, equip/reload/component-busy and owner restrictions.
        if (!method<BoolMethod>(z, 0xac)(z)) return;
        if (FireAimReconcileBusy(w,z)) return;
        void* wiface = (u8*)w + 0x170;
        if (method<BoolMethod>(wiface, 0x2c)(wiface)) return;
    }
    u32 previous = field<u32>(z, 0xc);
    if(!desired)ReloadZoomUserExit(z);
    // false retains the normal zoom/FOV/LOD transition path.
    engine<SetZoomMethod>(0x606c20)((u8*)z - 0x10, desired, false);
    if (!desired && field<u32>(z, 0xc) == 0) {
        // A rapid release must also cancel pending aimed LOD/FOV work.
        *((u8*)z + 0x14) = 0;
        *((u8*)z + 0x16) = 0;
    }
    if (notify && previous != field<u32>(z, 0xc)) {
        void* animation = field<void*>(w, 0x190);
        if (animation) method<VoidMethod>(animation, 0x88)(animation);
    }
}

static void* LensLocalActor();
static int LensSelectedContext(void* actor,void* player,void*& weapon,void*& zoom,bool requireAds);
namespace LocalInfantryAccess { static void* currentLocalPlayer(); }
// N-03a toggle-aim right-click owns the exit edge while the feature is usable.
// This follows the same native zoom/LOD/FOV path as the hybrid reconcile exit,
// but never wraps through higher levels. If the native setter refuses, return
// false so HoldEvent can fall back to the original event 7 behavior.
static bool WeaponMultiZoomExitAim(void* z) {
    if(!z||!WeaponMultiZoomActive()||RuntimeConfig.aimMode!=0||!field<u32>(z,0xc))return false;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,true)||zoom!=z)return false;
    const u32 before=field<u32>(z,0xc);
    ReloadZoomUserExit(z);
    engine<SetZoomMethod>(0x606c20)((u8*)z-0x10,0,false);
    if(field<u32>(z,0xc)==0) {
        *((u8*)z+0x14)=0;
        *((u8*)z+0x16)=0;
    }
    const u32 after=field<u32>(z,0xc);
    if(after!=before) {
        void* animation=field<void*>(weapon,0x190);
        if(animation)method<VoidMethod>(animation,0x88)(animation);
    }
    return after==0;
}

static void ReloadKeyInput(void* ring,void* packet,void* actor);
static void InspectMaintainPlayback();
static void* inspect_weapon(void* actor);
static void AimModeSwitchInput(void* ring,void* packet,void* actor);
#include "action_core/EngineAdapter.h"
namespace AirborneP0 {
static void submitPre(void*,const float*);
static void submitPost(void*,const float*);
static void consumePre(void*);
static void consumePost(void*);
}
#include "action_core/MovementAccess.h"
#include "action_core/SwimVerticalPolicy.h"
#include "action_core/GroundActionFov.h"
#include "action_core/SlideP1.h"
#include "action_core/DiveP0.h"
#include "action_core/ProneSprint.h"
static void ProneSprintClassify(void* actor,void* copy){ProneSprint::classify(actor,copy);}
extern "C" u32 __cdecl ProneSprintChoose(void* actor,u32 prone,u32 crouch){
    u32 action=ProneSprint::consume(actor,prone,crouch);
    return (action==1?1u:(prone&255u))|((action==2?0u:(crouch&255u))<<8);
}
extern "C" __declspec(naked) void __fastcall ProneSprintConsume(void*,void*,u32,u32){__asm{
    pushfd
    pushad
    mov ebp,esp
    sub esp,528
    and esp,-16
    fxsave [esp]
    fninit
    push 01f80h
    ldmxcsr [esp]
    add esp,4
    push dword ptr [ebp+44]
    push dword ptr [ebp+40]
    push dword ptr [ebp+24]
    call ProneSprintChoose
    add esp,12
    mov byte ptr [ebp+40],al
    shr eax,8
    mov byte ptr [ebp+44],al
    fxrstor [esp]
    mov esp,ebp
    popad
    popfd
    // Tail-enter the unchanged native handler. Its RET8, return registers and
    // flags go directly to the original caller; LEA does not alter entry flags.
    push eax
    mov eax,fs:[30h]
    mov eax,[eax+8]
    lea eax,[eax+1a8000h]
    xchg eax,[esp]
    ret
}}
namespace AdsFovTiming { static void captureFov(void*,float,float); }
#include "action_core/LensFovProbe.h"
#include "action_core/LensCameraReceiverProbe.h"
#include "action_core/MovementHooks.h"
#include "action_core/AirborneObserverP0.h"
#include "action_core/JetP1.h"

extern "C" bool __cdecl JetP1ShouldSuppressSkydive(void* actor){
    return JetP1::suppressSkydive(actor);
}
// Original 0x5ABAAB: fld dword ptr [eax+4]; mov eax,[0x9EC294].
// Living local infantry uses the native non-skydive branch regardless of
// Jetpack. Other actors replay both native instructions.
extern "C" __declspec(naked) void JetP1SkydiveGate(){
    __asm {
        pushfd
        pushad
        push esi
        call JetP1ShouldSuppressSkydive
        add esp,4
        test al,al
        jnz suppress_skydive
        popad
        popfd
        fld dword ptr [eax+4]
        push ecx
        mov ecx,fs:[30h]
        mov ecx,[ecx+8]
        mov eax,[ecx+5ec294h]
        lea ecx,[ecx+1abab3h]
        xchg ecx,[esp]
        ret
    suppress_skydive:
        popad
        popfd
        push ecx
        mov ecx,fs:[30h]
        mov ecx,[ecx+8]
        lea ecx,[ecx+1abaech]
        xchg ecx,[esp]
        ret
    }
}
static bool MeleeP1Alive(void* actor){return LocalInfantryAccess::aliveAndControlled(actor)&&!PhysicsAccess::swim(actor,field<void*>(actor,0x48));}

static bool SlideBlocksAim(void* actor) {
    const auto& slide=SlideP1::state;
    if(!actor)return false;
    const bool active=slide.mode==SlideP1::Active&&SlideP1::enabled()&&slide.actor==actor&&
        slide.actorEpoch==ActionCoreFrame.facts.actorEpoch&&
        field<void*>(actor,0x44)==slide.physics&&field<void*>(actor,0x48)==slide.response;
    return active||SlideSideRecoveryBlocksAim(actor);
}

static bool SlideBlocksZoom(void* complete) {
    if(!complete)return false;
    void* actor=local_actor();
    if(!SlideBlocksAim(actor))return false;
    void* weapon=inspect_weapon(actor);
    return weapon&&field<void*>(complete,0xc)==weapon&&field<void*>(weapon,0x18c)==(u8*)complete+0x10;
}

static void SlideClearAim() {
    raw_aim=aim_held=0;
    aim_cycle_zoom=0;
    reset(&aim_state,0,clock_ms(),RuntimeConfig.aimMs);
}

static void ThermalToggleInput(void* ring,void* packet);

extern "C" void* __fastcall HoldInput(void* input_ring, void*) {
    void* packet = engine<PtrMethod>(0x6a47d0)(input_ring);
    const u32 diagnosticCall=InputFocusSample(InputFocusDiag::Entry,input_ring,packet,0);
    u32 diagnosticReasons=0;
    // Landing returns movement ownership before visual recovery ends. Observe
    // the existing publication before refreshing ownership or reading swim input.
    const long vaultGeneration=VaultPresentation::publishedGeneration();
    const u32 previousWeaponEpoch=ActionCoreFrame.facts.weaponEpoch;
    CaptureActionCore(input_ring,packet,DiveP0::pendingBindingEdge());
    const unsigned swimControls=SwimRuntime::readInput(input_ring,packet);
    if(vaultGeneration&&(previousWeaponEpoch!=ActionCoreFrame.facts.weaponEpoch||
       ActionCoreFrame.facts.inputBlocked||(swimControls&SwimVerticalPolicy::Owns)))
        VaultPresentation::cancelObserved(vaultGeneration);
    AirborneP0::input();
    // N-01: sample the T hold/double-tap gesture every fresh input packet,
    // before the duplicate-packet return below and before other input consumers.
    ThermalToggleInput(input_ring,packet);
    JetP1::input(swimControls);
    if(swimControls&SwimVerticalPolicy::Crouch){
        SlideP1::exit(SlideP1::ExitSwim);
        SlideP1::state.lastCapture=ActionCoreFrame.captures;
        SlideP1::state.lastRawCrouch=ActionCore::down(ActionCoreFrame.input,38);
        ((float*)packet)[38]=0.f;
    }else SlideP1Input();
    if(swimControls&SwimVerticalPolicy::Prone){
        DiveP0::clearActive();
        DiveP0::state.pendingBindingEdge=DiveP0::state.pendingDiveEdge=0;
        DiveP0::state.lastCapture=ActionCoreFrame.captures;
        DiveP0::state.lastRawProne=ActionCore::down(ActionCoreFrame.input,37);
        ((float*)packet)[37]=0.f;
    }else DiveP0Input();
    if(swimControls&SwimVerticalPolicy::Rise){
        ((float*)packet)[9]=0.f;
        diagnosticReasons|=InputFocusDiag::JumpSuppressed;
    }
    if(swimControls&SwimVerticalPolicy::PairedSlot)((float*)packet)[22]=0.f;
    bool hybrid=RuntimeConfig.aimMode==2 || RuntimeConfig.sprintMode || RuntimeConfig.crouchMode;
    // The input-ring getter can be read more than once. Do not reinterpret our
    // own latched sprint/crouch output as a fresh physical press on that packet.
    if(packet) {
        u32 serial=field<u32>(input_ring,0x28),block=field<u32>(input_ring,0x38);
        if(processed_ring==input_ring && processed_packet==packet && processed_serial==serial && processed_block==block) {
            if(diagnosticCall)InputFocusSample(InputFocusDiag::Duplicate,input_ring,packet,0,diagnosticCall);
            return packet;
        }
        processed_ring=input_ring; processed_packet=packet; processed_serial=serial; processed_block=block;
    } else if(!packet) { processed_ring=0; processed_packet=0; }
    void* quickActor=packet?local_actor():0;
    RootRigInput(packet&&input_ring?quickActor:nullptr,clock_ms());
    if(SlideBlocksAim(quickActor)) {
        *((float*)packet+31)=0.0f;
        // Clear a hybrid tap or pending zoom-level step before it can replay
        // after the slide ends.
        SlideClearAim();
    }
    // Capture a value, never retain the ring buffer pointer.
    raw_aim = packet && field<float>(packet, 31 * 4) > 0.5f;
    aim_held = raw_aim;
    have_input = packet != 0;
    bool physicalFire=packet && field<float>(packet,8*4)>0.5f;
    // Consume repeated knife selection before it can invalidate a returning
    // equip ticket. Keep physical release tracking inside MeleeInput unchanged.
    ReloadReentryInputBegin(input_ring,packet,quickActor);
    AdsReloadBindInput(input_ring,packet,quickActor);
    RootReloadInput(input_ring,packet,quickActor);
    if(BF2OELensMagnificationPrototypeEnabled())LensPreparationInput(input_ring,packet);
    AimModeSwitchInput(input_ring,packet,quickActor);
    SlideSideUpdate();
    SideMovementReconcile();
    EquipmentMaintain(packet);
    prune_return_identity(quickActor);
    bool startingQuick=packet && quickActor &&
        ((RuntimeConfig.quickMelee && field<float>(packet,14*4)>0.5f && shortcut_down(&melee_source) && melee_for(quickActor)) ||
         (RuntimeConfig.quickGrenade && field<float>(packet,17*4)>0.5f && shortcut_down(&grenade_source) && grenade_for(quickActor)));
    if(packet && quickActor && input_ring && !field<u32>(input_ring,0x38) &&
       (startingQuick || quick_movement_active(quickActor))) {
        // Default/profile Space binds Jump and WeaponSelect9 together. Consume
        // the paired slot request before any "manual weapon change" cancellation.
        if(field<float>(packet,9*4)>0.5f)*((float*)packet+22)=0.0f;
        if(!grenade_action_allows_jump(quickActor)){diagnosticReasons|=InputFocusDiag::JumpSuppressed;*((float*)packet+9)=0.0f;}
    }
    if(packet && quickActor && ((melee_actor==quickActor && melee_pending) || melee_strike.actor==quickActor ||
       melee_return_actor==quickActor || (return_action.actor==quickActor && return_action.targetSlot==1) ||
       (return_guard.actor==quickActor && return_guard.targetSlot==1)))
        *((float*)packet+14)=0.0f;
    // Consume repeats before guard refresh drops a completed ticket. Keep raw
    // release tracking so rejected/held presses cannot queue another throw.
    if(packet && quickActor && !grenade_phase &&
       ((return_action.actor==quickActor && return_action.targetSlot==4) ||
        (return_guard.actor==quickActor && return_guard.targetSlot==4)))
        *((float*)packet+17)=0.0f;
    refresh_movement_guards(input_ring,packet,quickActor);
    bool movementConflict=quick_movement_active(quickActor);
    if(quick_equip.actor && (!packet || !input_ring || field<u32>(input_ring,0x38) || !quick_equip_valid() || other_selection(packet,quick_equip.slot+13)))clear_quick_equip();
    if(quick_attack.actor && (!packet || !input_ring || field<u32>(input_ring,0x38) || !quick_attack_owned() || other_selection(packet,quick_attack.slot+13) || field<float>(packet,8*4)>0.5f || field<float>(packet,31*4)>0.5f))clear_quick_attack();
    GrenadeInput(input_ring,packet);
    MeleeInput(input_ring,packet);
    shorten_grenade_recovery_waits();
    ReturnInput(input_ring,packet);
    ReloadKeyInput(input_ring,packet,quickActor);
    if(packet && quickActor && input_ring && !field<u32>(input_ring,0x38)) {
        movementConflict=movementConflict || quick_movement_active(quickActor);
        if(movementConflict && !grenade_action_allows_jump(quickActor)) {
            diagnosticReasons|=InputFocusDiag::JumpSuppressed;
            *((float*)packet+9)=0.0f;
        }
    } else movementConflict=false;
    if(movementConflict)diagnosticReasons|=InputFocusDiag::QuickConflict;
    void* actor=quickActor;
    u32 now=0,run=0;
    bool blocked=false;
    if(hybrid) {
        // Hybrid stance reads the actor again after immediate equip/return.
        now=clock_ms();
        actor=packet ? local_actor() : 0;
        run=packet && field<float>(packet,13*4)>0.5f;
        const u32 crouch=packet && field<float>(packet,38*4)>0.5f;
        blocked=!actor || field<u32>(input_ring,0x38)>0;
        if(blocked || actor!=last_actor) {
            if(diagnosticCall){
                if(!actor)diagnosticReasons|=InputFocusDiag::NoActor;
                if(input_ring&&field<u32>(input_ring,0x38))diagnosticReasons|=InputFocusDiag::Blocked;
                if(actor!=last_actor)diagnosticReasons|=InputFocusDiag::ActorChanged;
            }
            reset(&aim_state,raw_aim,now,RuntimeConfig.aimMs);
            reset(&sprint_state,run,now,RuntimeConfig.sprintMs);
            reset(&crouch_state,crouch,now,RuntimeConfig.crouchMs);
            aim_cycle_zoom=0; last_zoom=0;
        }
        last_actor=actor;
        if(swimControls&SwimVerticalPolicy::Crouch)reset(&crouch_state,0,now,RuntimeConfig.crouchMs);
        else if(RuntimeConfig.crouchMode && actor && packet && !blocked) {
            u32 want;
            // Prone/jump remain hard cancels. Keep a Slide-owned short crouch
            // even while the physical sprint key would ordinarily clear it.
            const bool slideOwnsCrouch=SlideP1::ownsCrouchGesture();
            if(field<float>(packet,37*4)>0.5f || field<float>(packet,9*4)>0.5f || (run&&!slideOwnsCrouch)) {
                diagnosticReasons|=InputFocusDiag::CrouchCancel;
                reset(&crouch_state,crouch,now,RuntimeConfig.crouchMs); want=crouch;
            } else want=RuntimeConfig.crouchMode==2?ToggleStep(&crouch_state,crouch):HybridStep(&crouch_state,crouch,now,RuntimeConfig.crouchMs);
            *((float*)packet+38)=want ? 1.0f : 0.0f;
        }
        if(RuntimeConfig.aimMode!=2)aim_cycle_zoom=0;
        if(RuntimeConfig.aimMode==2) {
            if(blocked || run) {
                if(run)diagnosticReasons|=InputFocusDiag::AimRunCancel;
                reset(&aim_state,raw_aim,now,RuntimeConfig.aimMs);
                aim_cycle_zoom=0; aim_held=blocked ? 0 : raw_aim;
            } else aim_held=HybridAimStep(&aim_state,raw_aim,now,RuntimeConfig.aimMs);
        }
    } else {
        diagnosticReasons|=InputFocusDiag::NonHybrid;
    }
    // Apply accepted ADS requests after stance reconciliation and before
    // the sprint consumer sees the resulting aim state.
    ReloadHybridInputApply(input_ring,packet,actor);
    ReloadReentryInputApply(input_ring,packet,actor);
    if(hybrid && RuntimeConfig.sprintMode && actor && packet && !blocked) {
        float forward=field<float>(packet,3*4),strafe=field<float>(packet,0);
        bool moving=RuntimeConfig.omniSprint==2 ? forward>0.1f || forward< -0.1f || strafe>0.1f || strafe< -0.1f : forward>0.1f;
        const bool sprintFire = !physicalFire || WeaponProfileSprintFireEnabled(actor);
        bool allowed=moving && !raw_aim && !aim_held &&
            field<float>(packet,37*4)<=0.5f &&
            (field<float>(packet,38*4)<=0.5f || ProneSprint::crouchCanYield(actor)) &&
            (sprintFire || !physicalFire);
        u32 want;
        if(allowed) want=RuntimeConfig.sprintMode==2?ToggleStep(&sprint_state,run):HybridStep(&sprint_state,run,now,RuntimeConfig.sprintMs);
        else {
            if(diagnosticCall){
                // First rejecting predicate only, matching native short-circuit order.
                if(!moving)diagnosticReasons|=InputFocusDiag::SprintNoMovement;
                else if(raw_aim||aim_held)diagnosticReasons|=InputFocusDiag::SprintAim;
                else if(!(field<float>(packet,37*4)<=0.5f))diagnosticReasons|=InputFocusDiag::SprintProne;
                else if(!(field<float>(packet,38*4)<=0.5f))diagnosticReasons|=InputFocusDiag::SprintCrouch;
                else if(physicalFire && !sprintFire)diagnosticReasons|=InputFocusDiag::SprintFire;
            }
            reset(&sprint_state,run,now,RuntimeConfig.sprintMs); want=run;
        }
        // Never synthesize movement; only the sprint action itself is transformed.
        // Engine stamina, movement, stance and weapon restrictions remain in force.
        *((float*)packet+13)=want ? 1.0f : 0.0f;
    }
    // A long Hybrid-Sprint press remains physically held while the short crouch
    // gesture is trying to enter native crouch. Suppress only the transformed
    // Sprint action for the lifetime of the Slide-owned crouch transaction; the
    // raw key and Hybrid state machine are not rewritten. This lets BF2 accept
    // crouch instead of seeing Sprint and Crouch asserted together.
    if(hybrid && packet && SlideP1::ownsCrouchGesture())*((float*)packet+13)=0.0f;
    if(movementConflict && packet)*((float*)packet+13)=0.0f;
    if(swimControls&SwimVerticalPolicy::Controls){ProneSprint::gesture={};ProneSprint::attempt={};}
    else ProneSprint::input(input_ring,packet,actor,movementConflict);
    if(swimControls&SwimVerticalPolicy::Rise)VaultSuspendForSwim();
    else VaultInput(packet,actor,movementConflict,diagnosticReasons);
    if(diagnosticCall)InputFocusSample(InputFocusDiag::Exit,input_ring,packet,diagnosticReasons,diagnosticCall);
    InspectMaintainPlayback();
    return packet;
}

extern "C" void __fastcall HoldEvent(void* z, void*, u32 event) {
    if((event==7||event==8)&&(EquipmentAdsSwitchBlocks(z)||VaultBlocksAim(z)))return;
    if(ReloadReentryEvent(z,event))return;
    if(RootReloadEvent(z,event))return;
    const bool boltAutoEvent=event==7&&bolt_auto_event==z;
    if(boltAutoEvent) {
        bolt_auto_event=0;
        if(BoltKeepAutoZoom(z))return;
        // Generated immediately after the native +0x90 one-shot notification.
        // A prior manual exit must not turn this native toggle into zoom-in.
        if(eligible(z)) {
            if(field<u32>(z,0xc))engine<EventMethod>(0x6070e0)(z,event);
            return;
        }
    }
    if(event==7&&!boltAutoEvent&&raw_aim&&RuntimeConfig.aimMode==0&&WeaponMultiZoomActive()&&
       !SlideBlocksZoom((u8*)z-0x10)) {
        // N-03a: right-click leaves ADS directly in toggle mode instead of
        // walking the multi-level sequence; the next click from hip enters at
        // the remembered main level in one transition. Hybrid aim stays native.
        if(field<u32>(z,0xc)) {
            if(WeaponMultiZoomExitAim(z))return;
        } else if(WeaponMultiZoomHipEntry(z))return;
    }
    if ((event == 7 || event == 8) && eligible(z)) {
        // The latest engine input is authoritative, including release.
        // GenericFireArm's enclosing event wrapper owns the notification.
        reconcile(z, false);
        return;
    }
    engine<EventMethod>(0x6070e0)(z, event);
}

static void ModernReloadAdsUpdate(void* z);
static void WeaponMultiZoomPostUpdate(void* z);
extern "C" void __fastcall HoldUpdate(void* z, void*, u32 a, u32 b) {
    // Reconcile even if a busy weapon previously dropped its release event.
    // Run before the original update to service its normal transition flags.
    if (SlideBlocksZoom((u8*)z-0x10)) {
        // ADS can commit between the crouch request and slide activation.
        // Retire it through the normal zoom and animation paths.
        if(field<u32>(z,0xc)) {
            SlideClearAim();
            reconcile(z,true);
        }
    } else if (eligible(z)) { if(!VaultBlocksAim(z))reconcile(z, true); }
    engine<UpdateMethod>(0x606ad0)(z, a, b);
    WeaponMultiZoomPostUpdate(z);
    if(bolt_auto_event==z)bolt_auto_event=0;
    if((eligible(z)||BoltKeepAutoZoom(z)||(RuntimeConfig.aimMode==0&&WeaponMultiZoomActive()))&&bolt_template(z)&&field<u8>(z,0x15)) {
        bolt_auto_event=z;
    }
    ModernReloadAdsUpdate(z);
    SideZoomLodSync(z);
}

extern "C" void __stdcall PayloadEntry() {}

// Filter only candidates of the native c_PIToggleWeapon loop. Explicit slot
// selection and the HUD wheel path never pass through this hook.
extern "C" bool __cdecl TwoWeaponAllowed(void* firearm,void* control,void* packet,u32 channel) {
    if(!RuntimeConfig.twoWeapon || channel || !packet) return true;
    if(!(field<u32>(packet,0x104)&0x2000) || !(field<float>(packet,45*4)>0.5f)) return true;
    void* actor=local_actor();
    if(!actor || (u8*)actor+0x154!=control) return true;
    typedef void* (__thiscall* Query)(void*,u32);
    void* weapon=(u8*)firearm-0x170;
    void* item=method<Query>(weapon,0xc)(weapon,*engine<u32*>(0x91c194));
    if(!item) return false;
    u32 slot=method<IntMethod>(item,0x30)(item);
    return slot==2 || slot==3;
}

extern "C" __declspec(naked) void TwoWeaponCandidate() {
    __asm {
        pushfd
        pushad
        push dword ptr [ebp+0ch]
        lea eax,[ebp+10h]
        push eax
        push dword ptr [ebp+128h]
        push ebx
        call TwoWeaponAllowed
        add esp,16
        test al,al
        jz reject_candidate
        popad
        popfd
        // Replay the displaced MOV. Remaining native availability checks follow.
        mov ebx,[ebx-15ch]
        ret
    reject_candidate:
        popad
        popfd
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,0f2fd1h
        mov [esp+4],eax
        pop eax
        ret
    }
}

// Same x87 correction as the supplied Mouse Fix, moved out of the old code
// cave into relocatable code. Preserve original EAX and EFLAGS on both paths.
extern "C" __declspec(naked) void MouseLeft() {
    __asm {
        push eax
        pushfd
        fstp dword ptr [ebx+248h]
        cmp dword ptr [RuntimeConfig+24],0
        je finish_left
        fld dword ptr [ebp-2ch]
        mov eax,fs:[30h]
        mov eax,[eax+8]
        mov eax,[eax+5ec2cch]
        fcomp dword ptr [eax]
        fnstsw ax
        test ah,45h
        je correct_left
        mov dword ptr [ebp-2ch],0
        jmp finish_left
    correct_left:
        fld dword ptr [ebx+240h]
        fsub dword ptr [ebp-4]
        fstp dword ptr [ebx+240h]
    finish_left:
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,1ae80bh
        push eax
        mov eax,[esp+8]
        push dword ptr [esp+4]
        popfd
        ret 8
    }
}
extern "C" __declspec(naked) void MouseRight() {
    __asm {
        push eax
        pushfd
        fstp dword ptr [ebx+248h]
        cmp dword ptr [RuntimeConfig+24],0
        je finish_right
        fld dword ptr [ebp-2ch]
        fchs
        mov eax,fs:[30h]
        mov eax,[eax+8]
        mov eax,[eax+5ec2cch]
        fcomp dword ptr [eax]
        fnstsw ax
        test ah,45h
        je correct_right
        mov dword ptr [ebp-2ch],0
        jmp finish_right
    correct_right:
        fld dword ptr [ebx+240h]
        fsub dword ptr [ebp-4]
        fstp dword ptr [ebx+240h]
    finish_right:
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,1ae82ch
        push eax
        mov eax,[esp+8]
        push dword ptr [esp+4]
        popfd
        ret 8
    }
}

// ADS mouse FOV match. BF2 0x5A61A0 already contains the current-view
// FOV ratio and the weapon zoom.mouseSpeedMod. Remove only the weapon-specific
// mouseSpeedMod, keep BF2's single current-FOV scaling, then apply user fine tune.
// Do NOT multiply addZoomFactor again: that double-scales high magnification.
// Both mouse X/Y paths MUST use this function: 0x5A99AF (temporary view)
// and 0x5AE27B (persistent input update). Keep the movement-speed callers native.
extern "C" float __fastcall AdsMouseSensitivity(void* actor,void*) {
    typedef float (__thiscall* NativeFactor)(void*);
    float native=engine<NativeFactor>(0x5a61a0)(actor);
    if(!RuntimeConfig.adsMouseMode) return native;
    if(!actor || actor!=local_actor()) return native;
    typedef void* (__thiscall* ItemMethod)(void*,u32);
    void* control=(u8*)actor+0x154;
    void* item=method<ItemMethod>(control,0x74)(control,0);
    if(!item || !field<u8>(item,0x1cc)) return native;
    void* firearm=method<ItemMethod>(item,0xc)(item,*engine<u32*>(0x91c3dc));
    if(firearm!=(u8*)item+0x170) return native;
    void* zoom=field<void*>(item,0x18c);
    if(!zoom || field<void*>(zoom,0)!=engine<void*>(0x8f58f8)) return native;
    u32 level=field<u32>(zoom,0xc);
    if(!level) return native;

    typedef float (__thiscall* FloatMethod)(void*);
    float oldMouse=method<FloatMethod>(zoom,0xb4)(zoom);
    if(!(oldMouse>0.01f && oldMouse<16.0f)) return native;

    u32 percent=RuntimeConfig.adsMousePercent;
    if(percent<25 || percent>200) return native;
    return (native/oldMouse)*((float)percent/100.0f);
}

struct SideMovementFrameData {volatile u32 sequence;u32 samples,clock,actor,weapon,mode,stance,rawGear,selectedGear,finalGear,tableBits,speedBits,factorSeen,nativeFactorBits,factorBits,adsMode,adsPercent,zoom,sideIntent,slideMode,dtBits,strafeBits,forwardBits,rampElapsedBits,rampDurationBits,rampFromBits,finalSeen,afterFactorBits,finalSpeedBits,positionValid,positionX,positionY,positionZ,slideLease,slideReleasing,motor,worldScaleBits,rightX,rightY,rightZ,frontX,frontY,frontZ,smoothedStrafeBits,smoothedForwardBits,specialTimerBits,specialSpeedBits,endClock;};
extern "C" SideMovementFrameData SideMovementFrameDebug={0};
static void* side_movement_frame_actor=0;static u32 side_movement_frame_thread=0;
extern "C" void __cdecl SideMovementFinalSpeed(void* actor,u32 factorSpeed,u32 finalSpeed){
 if(side_movement_frame_actor!=actor||side_movement_frame_thread!=__readfsdword(0x24))return;SideMovementFrameDebug.afterFactorBits=factorSpeed;SideMovementFrameDebug.finalSpeedBits=finalSpeed;SideMovementFrameDebug.finalSeen=1;
}
extern "C" __declspec(naked) void SideMovementFinalHook(){__asm{
 pushfd
 pushad
 push dword ptr [ebp-4]
 push dword ptr [ebp-8]
 push esi
 call SideMovementFinalSpeed
 add esp,12
 popad
 popfd
 push eax
 mov eax,fs:[30h]
 mov eax,[eax+8]
 fld dword ptr [eax+53c850h]
 pop eax
 ret
}}
struct DefaultSideMovementData {volatile u32 sequence;u32 actor,gear,chosenGear,stance,speedBits,factorBits,guard;};
extern "C" DefaultSideMovementData DefaultSideMovementDebug={0};
// Three native speed-table consumers share this local ADS multiplier.
// Keep the original stance/mass/zoom sensitivity adjustments downstream.
static float AdsSpeedValue(void* actor,u32 gear) {
    float speed=engine<float*>(0x9ec428)[gear];
    if(DefaultSideHipConsumers(actor)){
      u32 chosen=gear==4?3:gear;float hip=engine<float*>(0x9ec428)[chosen];return hip;
    }
    if(!RuntimeConfig.adsMode || gear>3 || !actor || actor!=local_actor()) return speed;
    void* iface=(u8*)actor+0x154;
    typedef void* (__thiscall* ItemMethod)(void*,u32);
    void* item=method<ItemMethod>(iface,0x74)(iface,0);
    if(!item) return speed;
    void* firearm=method<ItemMethod>(item,0xc)(item,*engine<u32*>(0x91c3dc));
    if(!firearm || !method<IntMethod>(firearm,0x108)(firearm)) return speed;
    float adjusted=speed*((float)RuntimeConfig.adsPercent/100.0f);
    u32 stance=field<u32>(actor,0x230);
    float limit=(stance==0 && gear==2) ? engine<float*>(0x9ec428)[3] : speed;
    if(stance==1) {
        // The original crouch path later multiplies by the zoom mouse-speed
        // factor (0x5A61A0). Divide the cap by that factor here so the final
        // speed cannot exceed the same stance's unzoomed speed. Its independent
        // player/template ratio remains downstream on both sides of the cap.
        typedef float (__thiscall* FloatMethod)(void*);
        float zoomFactor=method<FloatMethod>(firearm,0x10c)(firearm);
        if(zoomFactor>0.0f) limit=limit/zoomFactor;
        else return speed;
    }
    return adjusted>limit ? limit : adjusted;
}
extern "C" float __cdecl AdsSpeed(void* actor,u32 gear){
 float result=AdsSpeedValue(actor,gear);
 if(actor&&actor==local_actor()){
  bool guard=DefaultSideHipConsumers(actor);u32 chosen=guard&&gear==4?3:gear;
  ++DefaultSideMovementDebug.sequence;DefaultSideMovementDebug.actor=(u32)actor;DefaultSideMovementDebug.gear=gear;DefaultSideMovementDebug.chosenGear=chosen;DefaultSideMovementDebug.stance=field<u32>(actor,0x230);DefaultSideMovementDebug.speedBits=*(u32*)&result;DefaultSideMovementDebug.guard=guard?1:0;++DefaultSideMovementDebug.sequence;
  if(side_movement_frame_actor==actor&&side_movement_frame_thread==__readfsdword(0x24)){SideMovementFrameDebug.selectedGear=chosen;SideMovementFrameDebug.tableBits=*(u32*)&engine<float*>(0x9ec428)[chosen];SideMovementFrameDebug.speedBits=*(u32*)&result;}
 }
 return result;
}
// AnimationContext::setMovement receives a direction, speed and angular velocity.
// Normalize only the active local weapon's context, not the soldier/3P context.
// Preserve dt and all attack/reload timing; normalize movement input only.
static float DefaultSideVisualMovementScale(void* context);
static bool InspectKeepStill(void* context);
static void InspectFallback(void* context);
static bool GestureVisualWalkForContext(void* context);
extern "C" void __fastcall AdsVisualMovement(void* context,void*,float dt,void* direction,float speed,void* angular) {
    float stationary[3]={0,0,0};
    const bool inspectIdle=InspectKeepStill(context);
    if(SlideP1::visualIdleForContext(context)||inspectIdle) {direction=stationary;speed=0.0f;}
    // SIDE uses authored movement-graph normalization, independently of ADS settings.
    if(speed>=0 && speed<1000)speed*=DefaultSideVisualMovementScale(context);
    if(RuntimeConfig.adsMode && !DefaultSideHipConsumers(local_actor()) && RuntimeConfig.adsPercent!=100 && speed>=0 && speed<1000) {
        void* actor=local_actor();
        if(actor) {
            typedef void* (__thiscall* Item)(void*,u32);
            void* item=method<Item>((u8*)actor+0x154,0x74)((u8*)actor+0x154,0);
            void* firearm=item?method<Item>(item,0xc)(item,*engine<u32*>(0x91c3dc)):0;
            if(item && firearm==(u8*)item+0x170 && field<u8>(item,0x1cc)) {
                void* animation=field<void*>(item,0x1a4);
                u32 gear=field<u32>(actor,0x2d8);
                if(animation && field<void*>(animation,4)==context && gear<=3 && method<IntMethod>(firearm,0x108)(firearm)) {
                    float original=engine<float*>(0x9ec428)[gear];
                    float adjusted=AdsSpeed(actor,gear);
                    if(original>0 && original<100 && adjusted>0 && adjusted<100)speed*=original/adjusted;
                }
            }
        }
    }
    // B420 standing HIP uses gear 3. Cap only visual sprint speed so its
    // movement layer plays at the ordinary cadence without changing physics.
    if(speed>0 && speed<1000 && GestureVisualWalkForContext(context)) {
        const float ordinary=engine<float*>(0x9ec428)[3];
        if(ordinary>0 && ordinary<speed)speed=ordinary;
    }
    typedef void (__thiscall* Movement)(void*,float,void*,float,void*);
    engine<Movement>(0x7f6370)(context,dt,direction,speed,angular);
    InspectFallback(context);
}
// Only the three physical movement consumers of 5A61A0. Mouse input keeps
// its existing native/FOV factor and its independent optional fine tune.
extern "C" float __fastcall SideMovementFactor(void* actor,void*){
 typedef float (__thiscall* Factor)(void*);float native=engine<Factor>(0x5a61a0)(actor);float value=DefaultSideHipConsumers(actor)?1.0f:native;
 if(actor==local_actor()){++DefaultSideMovementDebug.sequence;DefaultSideMovementDebug.factorBits=*(u32*)&value;++DefaultSideMovementDebug.sequence;}
 if(side_movement_frame_actor==actor&&side_movement_frame_thread==__readfsdword(0x24)){SideMovementFrameDebug.factorSeen=1;SideMovementFrameDebug.nativeFactorBits=*(u32*)&native;SideMovementFrameDebug.factorBits=*(u32*)&value;}return value;
}
// The identified movement-state zoom restriction, not the firearm's getter.
extern "C" u32 __fastcall SideMovementZoom(void* firearm,void*){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 if(w&&DefaultSideHipConsumers(a)&&firearm==(u8*)w+0x170)return 1;
 return method<IntMethod>(firearm,0x108)(firearm);
}
extern "C" __declspec(naked) void AdsMoveSpeed() {
    __asm {
        pushfd
        pushad
        push ecx
        push esi
        call AdsSpeed
        add esp,8
        popad
        popfd
        ret
    }
}
extern "C" __declspec(naked) void AdsQuerySpeed() {
    __asm {
        pushfd
        pushad
        push eax
        push esi
        call AdsSpeed
        add esp,8
        popad
        popfd
        ret
    }
}
extern "C" __declspec(naked) void AdsStateSpeed() {
    __asm {
        pushfd
        pushad
        push eax
        lea ecx,[esi-15ch]
        push ecx
        call AdsSpeed
        add esp,8
        popad
        popfd
        ret
    }
}

// Preserve an already playing standard reload bundle across entering/leaving prone.
// Inspect the live playback instance, not just message bit 2: a normal reload
// may be started by a one-frame message that is cleared before it finishes.
static bool playing_message(void* context,u32 message) {
    void* head=field<void*>(context,0x60);
    if(!head || field<u32>(context,0x64)>256) return false;
    void* node=field<void*>(head,0);
    for(u32 count=0;node && node!=head && count<256;count++,node=field<void*>(node,0)) {
        void* instance=field<void*>(node,8);
        if(!instance) continue;
        void* trigger=field<void*>(instance,0xc);
        if(!trigger || field<void*>(trigger,0)!=engine<void*>(message==4?0x941610:0x941408) || field<u32>(trigger,0x30)!=message) continue;
        void* bundle=field<void*>(instance,8);
        if(!bundle) continue;
        float elapsed=field<float>(instance,0x10),length=field<float>(bundle,0x1c);
        if(elapsed>=0.0f && elapsed<length && field<float>(instance,0x28)>0.0f) return true;
    }
    return false;
}
static bool playing_reload(void* context) { return playing_message(context,2); }
extern "C" void __fastcall ProneReloadPose(void* context,void*,u32 pose) {
    if(pose<=2 && field<u32>(context,4)<=2 && (pose==2 || field<u32>(context,4)==2) && field<u32>(context,4)!=pose && (playing_reload(context)||ReloadPostureAcceptedPlaying(context))) {
        // Record the new visual pose so the engine does not replay the skipped
        // transition when reloading ends. Do not touch playback time/ammo/input.
        *(u32*)((u8*)context+4)=pose;
        return;
    }
    typedef void (__thiscall* PoseMethod)(void*,u32);
    engine<PoseMethod>(0x7f6c90)(context,pose);
}

// Submit the native weapon-slot action after the original selector has stepped.
// No synthetic click, no firing action, and no bypass of weapon deployment.
extern "C" void __cdecl CommitSelectedItem(void* hud,void* packet) {
    if(!RuntimeConfig.directSwitch || !hud || !packet || !local_actor()) return;
    if(method<IntMethod>(hud,0x1e0)(hud)!=10) return;
    void* selector=field<void*>(hud,0x148);
    if(!selector) return;
    u32 count=field<u32>(selector,0x14),index=field<u32>(selector,0xc);
    if(count==0 || count>10 || index>=count || !field<u8>(selector,0x38+index*0x14)) return;
    u32 slot=field<u32>(selector,0x34+index*0x14);
    if(slot<1 || slot>9) return;
    engine<IntMethod>(0x79e1a0)(selector);
    typedef void (__thiscall* SetInput)(void*,u32,u32);
    engine<SetInput>(0x4fd880)(packet,slot+13,1);
    typedef void (__thiscall* SetHud)(void*,u32,u32);
    method<SetHud>(hud,0x1dc)(hud,0,0);
}
extern "C" __declspec(naked) void DirectNextItem() {
    __asm {
        pushfd
        pushad
        push dword ptr [esp+40]
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,39e610h
        call eax
        push edi
        push esi
        call CommitSelectedItem
        add esp,8
        popad
        popfd
        ret 4
    }
}
extern "C" __declspec(naked) void DirectPrevItem() {
    __asm {
        pushfd
        pushad
        push dword ptr [esp+40]
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,39e660h
        call eax
        push edi
        push esi
        call CommitSelectedItem
        add esp,8
        popad
        popfd
        ret 4
    }
}

// An accepted hold can wait briefly for the current animation context to tick.
enum InspectRoute {InspectNoRoute,InspectAnimation,InspectFireModeAnimation};
struct InspectTicket { void *actor,*weapon,*context; u32 queuedAt; bool ready,tryConfigured; InspectRoute route; };
static InspectTicket inspect_ticket;
static const u32 inspect_request_ms=100;
#include "action_core/ActionOwnerSession.h"
static ActionOwnerSession aim_switch_owner={0},inspect_ticket_owner={0},inspect_playback_owner={0};
static void* inspect_weapon(void* actor) {
    typedef void* (__thiscall* Current)(void*,u32);
    return actor?method<Current>((u8*)actor+0x154,0x74)((u8*)actor+0x154,0):0;
}
// Lens-only ownership. B420 Player::+44 is the current control, while
// +A0 reads the soldier weak reference (+CC). The native split at 4FEF90
// tests isOpenVehicle (52CDC3) on the control template when these differ.
// Read the weak holder without invoking the getter that retires stale refs.
static void* LensActorFor(void* player,void*& control){
    if(!PlayerFovAccess::validPlayerFovPath(player)||!field<void*>(field<void*>(player,0),0x68)||
       !method<BoolMethod>(player,0x184)(player)||!method<BoolMethod>(player,0x68)(player))return 0;
    control=method<PtrMethod>(player,0x44)(player);
    void* type=control?field<void*>(control,0x14):0;
    if(!type)return 0;
    const u32 kind=method<IntMethod>(type,0x10)(type);
    if(!kind)return 0;
    if(kind==*engine<u32*>(0x91c240))return control;
    // Only a live, local open PCO. Reject alternate camera/control paths
    // (4FDDE0) before considering any retained personal weapon.
    if(kind!=*engine<u32*>(0x91c404)||field<void*>(player,0)!=engine<void*>(0x8ac530)||
       field<u8>(player,0x8c)||field<u8>(player,0x8d)||!field<u8>(type,0x3ff))return 0;
    void* holder=field<void*>(player,0xcc);
    void* soldier=holder?field<void*>(holder,4):0;
    if(!soldier||((field<u8>(soldier,4)|field<u8>(control,4))&0x20))return 0;
    void* tpl=field<void*>(soldier,0x14);
    if(!tpl||method<IntMethod>(tpl,0x10)(tpl)!=*engine<u32*>(0x91c240))return 0;
    typedef void* (__thiscall* Query)(void*,u32);
    void* seat=method<Query>(control,0xc)(control,*engine<u32*>(0x91c410));
    return seat&&method<PtrMethod>(seat,0x10)(seat)==player?soldier:0;
}
static void* LensLocalActor(){
    void* control=0;
    return LensActorFor(LocalInfantryAccess::currentLocalPlayer(),control);
}

// Stateless renderer query. Only native committed ZoomComp level is ADS proof;
// no request, FOV value, retained owner/session, proxy creation or engine write.
static int LensSelectedContext(void* actor,void* player,void*& weapon,void*& zoom,bool requireAds) {
    void* control=0;
    if(!actor||LensActorFor(player,control)!=actor)return 0;
    void* pvt=field<void*>(player,0);
    if(!field<void*>(pvt,0x17c)||!method<PtrMethod>(player,0x17c)(player))return 0;
    weapon=inspect_weapon(actor);
    if(!weapon||!field<u8>(weapon,0x1cc))return 0;
    void* wvt=field<void*>(weapon,0);
    if(!wvt||!field<void*>(wvt,0xc))return 0;
    typedef void* (__thiscall* Query)(void*,u32);
    void* firearm=(u8*)weapon+0x170;
    if(method<Query>(weapon,0xc)(weapon,*engine<u32*>(0x91c3dc))!=firearm)return 0;
    void* fvt=field<void*>(firearm,0);
    if(!fvt||!field<void*>(fvt,0x64)||method<PtrMethod>(firearm,0x64)(firearm)!=player)return 0;
    zoom=field<void*>(weapon,0x18c);
    if(!zoom||field<void*>(zoom,0)!=engine<void*>(0x8f58f8)||field<void*>(zoom,0x20)==0||
       field<void*>((u8*)zoom-0x10,0xc)!=weapon)return 0;
    if(!engine<BoolMethod>(0x606830)((u8*)zoom-0x10))return 0;
    if(requireAds&&field<u32>(zoom,0xc)==0)return 0; // EXE:X130, current committed level.
    // Recheck the current owner/selection after native query calls. Never use a
    // prior frame's selected item, identity cell or cached ADS state.
    void* current=0;
    return LocalInfantryAccess::currentLocalPlayer()==player&&LensActorFor(player,current)==actor&&
           control==current&&inspect_weapon(actor)==weapon&&field<u8>(weapon,0x1cc)&&
           field<void*>(weapon,0x18c)==zoom&&(!requireAds||field<u32>(zoom,0xc)!=0) ? 1 : 0;
}

extern "C" int __cdecl BF2OELensMVPAdsActive() {
    void* weapon=0;void* zoom=0;
    return LensSelectedContext(LensLocalActor(),LocalInfantryAccess::currentLocalPlayer(),weapon,zoom,true);
}

#include "action_core/WeaponTemplateName.h"
static u32 LensWeaponEffectFlags(void* weapon) {
    const u32 available=BF2OELensComponentFlags()&bf2oe_lens_effect::All;
    if(!available||!LensProfile::count)return available&bf2oe_lens_effect::Magnification;
    u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);
    return bf2oe_lens_effect::weapon_flags(available,name?LensProfile::Lookup(name,length):bf2oe_lens_effect::Magnification);
}
// N-01: per-local-actor slot toggles (slots 1..9, 1 = post-processing on).
// Losing the actor, death/respawn or an actor/player identity change restores
// every slot to on; leaving ADS or changing weapons keeps the table.
struct ThermalSlotTable {
    void* actor;
    void* player;
    volatile u8 enabled[10];
};
static ThermalSlotTable thermal_slots={0,0,{0,1,1,1,1,1,1,1,1,1}};
static void ThermalSlotsReset(void* actor,void* player) {
    thermal_slots.actor=actor;thermal_slots.player=player;
    thermal_slots.enabled[0]=0;
    for(u32 slot=1;slot<=9;slot++)thermal_slots.enabled[slot]=1;
}
static void ThermalSlotsRefresh() {
    void* actor=LensLocalActor();
    void* player=actor?LocalInfantryAccess::currentLocalPlayer():0;
    if(!actor||!player||!LocalInfantryAccess::aliveAndControlled(actor)) {
        ThermalSlotsReset(0,0);
        return;
    }
    if(thermal_slots.actor!=actor||thermal_slots.player!=player)ThermalSlotsReset(actor,player);
}
static u32 ThermalSlotForWeapon(void* actor,void* weapon) {
    if(!actor||!weapon)return 0;
    typedef void* (__thiscall* Slot)(void*,u32);
    for(u32 slot=1;slot<=9;slot++)if(engine<Slot>(0x5a9570)(actor,slot)==weapon)return slot;
    return 0;
}
static bool ThermalSlotEnabled(u32 slot) {
    return slot<1u||slot>9u||thermal_slots.enabled[slot]!=0;
}
static void ThermalSlotToggle(u32 slot) {
    if(slot<1u||slot>9u)return;
    thermal_slots.enabled[slot]=(u8)(thermal_slots.enabled[slot]?0:1);
}
// N-01: T gesture. A short press is withheld from the original binding and a
// single short tap does nothing. Holding to thermal_toggle_hold_ms releases the
// original binding so T's tactical-comm/tooltip can trigger. A second short
// press within thermal_toggle_tap_ms of the first release toggles the current
// slot on release when the current weapon is in ADS with post-processing.
// After a successful toggle the next press starts over as a first press, so a
// third click cannot toggle again immediately.
static bool ThermalToggleAttempt() {
    void* actor=LensLocalActor();
    void* player=LocalInfantryAccess::currentLocalPlayer();
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,true)||
       !(LensWeaponEffectFlags(weapon)&bf2oe_lens_effect::PostProcessing))return false;
    ThermalSlotsRefresh();
    if(LensLocalActor()!=actor||LocalInfantryAccess::currentLocalPlayer()!=player||
       inspect_weapon(actor)!=weapon||!LocalInfantryAccess::aliveAndControlled(actor))return false;
    const u32 slot=ThermalSlotForWeapon(actor,weapon);
    if(!slot)return false;
    ThermalSlotToggle(slot);
    return true;
}
static void ThermalToggleInput(void* ring,void* packet) {
    // Keep the identity/death table current on every input packet, so respawn
    // and map changes restore every slot even when no query or toggle runs.
    ThermalSlotsRefresh();
    const u32 key=RuntimeConfig.LensThermalToggleKey;
    if(!packet||!ring||field<u32>(ring,0x38)||!BF2OELensComponentFlags()||key<8u||key>255u) {
        ThermalToggleReset();
        return;
    }
    const bool down=LensThermalKeyDown();
    const u32 now=clock_ms();
    if(down) {
        if(!thermal_toggle_down) {
            thermal_toggle_down=1;
            thermal_toggle_press_start=now;
            thermal_toggle_long_press=0;
            if(thermal_toggle_armed&&u32(now-thermal_toggle_released_at)<=thermal_toggle_tap_ms) {
                thermal_toggle_second=1;
                thermal_toggle_armed=0;
                thermal_toggle_released_at=0;
            } else {
                // No live first-tap window: this is a new first press.
                thermal_toggle_second=0;
                thermal_toggle_armed=0;
                thermal_toggle_released_at=0;
            }
        }
        if(!thermal_toggle_long_press&&u32(now-thermal_toggle_press_start)>=thermal_toggle_hold_ms) {
            // Holding releases the original binding; this press never toggles.
            thermal_toggle_long_press=1;
            thermal_toggle_second=0;
            thermal_toggle_armed=0;
        }
        return;
    }
    if(!thermal_toggle_down)return;
    thermal_toggle_down=0;
    if(thermal_toggle_long_press) {
        thermal_toggle_long_press=0;
        thermal_toggle_second=0;
        thermal_toggle_armed=0;
        thermal_toggle_released_at=0;
        return;
    }
    if(thermal_toggle_second) {
        thermal_toggle_second=0;
        if(ThermalToggleAttempt()) {
            thermal_toggle_armed=0;
            thermal_toggle_released_at=0;
        } else {
            // Not toggled: this release starts a fresh double-tap window, and a
            // following press can still become a long press.
            thermal_toggle_armed=1;
            thermal_toggle_released_at=now;
        }
        return;
    }
    // First short press released: arm the double-tap window.
    thermal_toggle_armed=1;
    thermal_toggle_released_at=now;
}
static unsigned LensWeaponSettings(u32 expectedPlayer,u32 expectedActor,u32 expectedWeapon) {
    const bool currentOwner=!(expectedPlayer||expectedActor||expectedWeapon);
    if(!currentOwner&&(!expectedPlayer||!expectedActor||!expectedWeapon))return 0;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    if(!currentOwner&&((u32)actor!=expectedActor||(u32)player!=expectedPlayer))return 0;
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,currentOwner)||
       (!currentOwner&&(u32)weapon!=expectedWeapon))return 0;
    u32 effects=LensWeaponEffectFlags(weapon)&bf2oe_lens_effect::All;
    // MK47 post effects belong to its currently confirmed main optic.
    if((effects&bf2oe_lens_effect::PostProcessing)&&WeaponProfileIndex(weapon)==WeaponProfileIdMk47&&
       Mk47LensSight((u32)player,(u32)actor,(u32)weapon)!=1)
        effects&=~bf2oe_lens_effect::PostProcessing;
    // N-01: refresh per-actor slot state after the existing effect/MK47 work.
    // Only PostProcessing is withheld for a slot toggled off; Magnification and
    // every other bit stay untouched, and the default-on path is unchanged.
    ThermalSlotsRefresh();
    const u32 toggleSlot=ThermalSlotForWeapon(actor,weapon);
    if(toggleSlot&&!ThermalSlotEnabled(toggleSlot))effects&=~bf2oe_lens_effect::PostProcessing;
    if(LensLocalActor()!=actor||LocalInfantryAccess::currentLocalPlayer()!=player||inspect_weapon(actor)!=weapon)return 0;
    return bf2oe_lens_effect::WeaponSettingsTag|effects;
}

#include "../../lens-mvp/source/weapon_zoom_preparation.hpp"
namespace LensWeaponPreparation {
static bf2oe_weapon_zoom::State state;
static volatile long lock=0;static u32 lastAttempt=0,attempted=0;
static bool enter(){return _InterlockedCompareExchange(&lock,1,0)==0;}
static void leave(){_InterlockedExchange(&lock,0);}
static void clear(){if(enter()){state.clear();leave();}}
static void refresh(void* player,void* actor,void* weapon,void* zoom){
    if(!enter())return;
    void* templ=field<void*>(zoom,0x20);
    bf2oe_weapon_zoom::Identity id{(u32)player,(u32)actor,(u32)weapon,(u32)zoom,(u32)templ};
    const u32 now=clock_ms();
    if(!bf2oe_weapon_zoom::same(state.owner,id))state.clear();
    if(attempted&&u32(now-lastAttempt)<250u){leave();return;}
    attempted=1;lastAttempt=now;
    const float hip=PlayerFovAccess::resolveNativeFov(player,0);
    if(!state.due(id,hip,now)){leave();return;}
    void* vt=field<void*>(player,0);
    if(!templ||!vt||field<void*>(vt,0x88)!=engine<void*>(0x4fa300)){state.clear();leave();return;}
    const u32 begin=field<u32>(templ,0x18),end=field<u32>(templ,0x1c);
    if(!begin||end<=begin||end-begin>256u||((end-begin)&3u)){state.clear();leave();return;}
    float values[64];const u32 n=(end-begin)>>2;
    for(u32 i=0;i<n;++i)values[i]=field<float>((void*)begin,i*4u);
    void* checkedWeapon=0;void* checkedZoom=0;
    if(!LensSelectedContext(actor,player,checkedWeapon,checkedZoom,false)||checkedWeapon!=weapon||checkedZoom!=zoom||
       field<void*>(zoom,0x20)!=templ||field<u32>(templ,0x18)!=begin||field<u32>(templ,0x1c)!=end){state.clear();leave();return;}
    state.publish(id,hip,values,n,now);leave();
}
static void observe(const bf2oe_fov_probe::Sample& sample,float scale){
    if(!enter())return;
    const bf2oe_weapon_zoom::Identity id{sample.player,sample.actor,sample.weapon,sample.zoom,state.owner.templ};
    state.observe(id,sample.nativeDefault,scale,sample.level,sample.nativeTarget,sample.ads!=0);leave();
}
static int query(int request,u32 index){
    if(!enter())return 0;
    if(request==20){const u32 revision=state.epoch(clock_ms());leave();return int(revision);}
    const auto entry=state.entry(index,clock_ms());leave();
    if(request==13)return int(entry.status);
    if(request==11)return (entry.status&0x20000u)?int(bf2oe_weapon_zoom::bits(entry.raw)):0;
    if(request==12&&(entry.status&0x18000u)==0x18000u){
        float factor=0,gain=0;
        if(LensFovPolicy::factor(entry.scale,factor)&&LensFovPolicy::magnification(entry.nativeDefault,entry.target,factor,gain))
            return int(bf2oe_weapon_zoom::bits(gain));
    }
    return 0;
}
}

extern "C" int __cdecl BF2OELensFovProbeRead(bf2oe_fov_probe::Sample* sample) {
    if(!sample||sample->size!=sizeof(*sample)||!BF2OELensComponentFlags())return 0;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    // Retain the same freshly proved selected firearm through its native FOV
    // exit tail. This is context identity, never ADS proof at committed level0.
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,false))return 0;
    const u32 level=field<u32>(zoom,0xc);
    const bool ads=level!=0;
    const float hip=PlayerFovAccess::resolveNativeFov(player,0),target=field<float>(player,0xc0),
        current=field<float>(player,0xc4),rate=field<float>(player,0xc8);
    if(LensLocalActor()!=actor||LocalInfantryAccess::currentLocalPlayer()!=player||
       inspect_weapon(actor)!=weapon||!field<u8>(weapon,0x1cc)||field<void*>(weapon,0x18c)!=zoom||
       field<u32>(zoom,0xc)!=level)return 0;
    u32* words=(u32*)sample;for(u32 i=0;i<sizeof(*sample)/4;++i)words[i]=0;
    sample->size=sizeof(*sample);sample->ads=ads?1:0;sample->player=(u32)player;sample->actor=(u32)actor;
    sample->weapon=(u32)weapon;sample->zoom=(u32)zoom;sample->level=level;
    sample->nativeDefault=hip;sample->nativeTarget=target;sample->nativeCurrent=current;sample->nativeRate=rate;
    // Optional camera diagnostics must not veto a current owner and committed
    // zoom level. Leave every trace and pairing field zero if the trace is busy.
    if(!LensFovProbe::enter())return 1;
    sample->cameraCallSerial=LensFovProbe::trace.cameraSerial;sample->cameraPlayer=LensFovProbe::trace.cameraPlayer;
    sample->cameraCurrent=LensFovProbe::trace.current;
    sample->cameraMatched=sample->cameraPlayer==(u32)player&&sample->cameraCurrent==current?1:0;
    sample->setterSerial=LensFovProbe::trace.setterSerial;sample->setterCaller=LensFovProbe::trace.setterCaller;
    sample->setterTarget=LensFovProbe::trace.target;sample->setterDuration=LensFovProbe::trace.duration;
    // Registered native setter sources only; this is pointer/source agreement,
    // not a render-frame, optical magnification or retained-owner receipt.
    const bool caller=sample->setterCaller==(u32)engine<void*>(0x606c9d)||
        sample->setterCaller==(u32)engine<void*>(0x606b42)||sample->setterCaller==(u32)engine<void*>(0x606ba2);
    sample->setterMatched=caller&&LensFovProbe::trace.setterPlayer==(u32)player?1:0;
    // The receiver trace is a separate pre-call observation, never a shared
    // render-frame claim. A busy snapshot leaves its complete tuple zero.
    if(LensCameraReceiverProbe::enter()) {
        sample->receiverSerial=LensCameraReceiverProbe::trace.serial;
        sample->receiver=LensCameraReceiverProbe::trace.receiver;
        sample->receiverVptr=LensCameraReceiverProbe::trace.vptr;
        sample->receiverSlot18=LensCameraReceiverProbe::trace.slot18;
        sample->receiverRawBits=LensCameraReceiverProbe::trace.rawBits;
        sample->receiverThread=LensCameraReceiverProbe::trace.thread;
        LensCameraReceiverProbe::leave();
    }
    LensFovProbe::leave();
    if(LensFovCoupling::enter()) {
        sample->compensationApplied=LensFovCoupling::state.applied&&
            LensFovCoupling::state.appliedGetter==sample->cameraCallSerial&&
            LensFovCoupling::state.appliedInterval==LensFovCoupling::state.interval&&
            LensFovCoupling::state.appliedPresent==(u32)LensFovCoupling::presentEpoch&&
            (u32)LensFovCoupling::presentEpoch!=0xffffffffu&&
            LensFovCoupling::state.appliedAttempt==(u32)LensFovCoupling::cameraAttempt ? 1u : 0u;
        LensFovCoupling::leave();
    }
    return 1;
}

// Fresh current-context serial bridge; no retained pointer is dereferenced.
static bool LensEpisodeIdentity(u32 expectedPlayer,u32 expectedActor,u32 expectedWeapon,u32 expectedZoom,LensFovEpisode::Identity& id){
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,false)||(u32)player!=expectedPlayer||(u32)actor!=expectedActor||
       (u32)weapon!=expectedWeapon||(u32)zoom!=expectedZoom)return false;
    const u32 as=field<u32>(actor,0x10),ws=field<u32>(weapon,0x10),level=field<u32>(zoom,0xc),templ=field<u32>(zoom,0x20);
    if(!templ)return false; // Serial zero is not an established invalid value.
    void* checkedWeapon=0;void* checkedZoom=0;
    if(!LensSelectedContext(actor,player,checkedWeapon,checkedZoom,false)||checkedWeapon!=weapon||checkedZoom!=zoom||
       field<u32>(actor,0x10)!=as||field<u32>(weapon,0x10)!=ws||field<u32>(zoom,0xc)!=level||field<u32>(zoom,0x20)!=templ)return false;
    id={expectedPlayer,expectedActor,expectedWeapon,expectedZoom,as,ws,templ,level};return true;
}
static int AdsTransitionWaitFor(int,u32 player,u32 actor,u32 weapon);
static bool LensSideAimActive(void* actor,void* weapon,void* zoom);
#include "action_core/LensFovCouplingRuntime.h"

// Names resolve only within the live animation factory.
static bool aim_mode_name(void* node,const char* expected) {
    u32 n=0;while(expected[n])++n;
    if(field<u32>(node,0x20)!=n)return false;
    u32 cap=field<u32>(node,0x24);if(cap<n||cap>4096)return false;
    const char* text=cap>=16?field<const char*>(node,0x10):(char*)node+0x10;
    if(!text)return false;
    for(u32 i=0;i<n;i++)if(text[i]!=expected[i])return false;
    return true;
}
static void* aim_mode_named_object(void* table,const char* expected) {
    if(!table)return 0;
    void* sentinel=field<void*>(table,4);if(!sentinel)return 0;
    void* todo[64];u32 count=1,visited=0;todo[0]=field<void*>(sentinel,4);
    while(count&&visited++<512) {
        void* node=todo[--count];if(!node||node==sentinel)continue;
        if(aim_mode_name(node,expected))return field<void*>(node,0x28);
        if(count>61)return 0;
        todo[count++]=field<void*>(node,0);todo[count++]=field<void*>(node,8);
    }
    return 0;
}
#include "action_core/PlaybackInstanceList.h"
// N-01: read the current weapon's live ADS transition before the renderer starts
// the full-screen thermal fallback. This read-only query caches no duration,
// instance or clock; every missing, stale or malformed fact fails open to the
// previous immediate-render behavior (0 = allow, 1 = still transitioning).
static int AdsTransitionWaitFor(int,u32 player,u32 actor,u32 weapon) {
    if(!player||!actor||!weapon)return 0;
    void* playerNow=LocalInfantryAccess::currentLocalPlayer();
    void* actorNow=LensLocalActor();
    if(playerNow!=(void*)player||actorNow!=(void*)actor)return 0;
    void* held=nullptr;void* zoom=nullptr;
    // Owner, selected firearm and committed native ADS level, as R188 defines them.
    if(!LensSelectedContext(actorNow,playerNow,held,zoom,true)||(u32)held!=weapon)return 0;
    void* component=field<void*>(held,0x1a4);
    if(!component||field<void*>(component,0)!=engine<void*>(0x8f6ca0))return 0;
    void* context=field<void*>(component,4);
    if(!context)return 0;
    void* factory=field<void*>(context,0x48);
    void* triggers=factory?field<void*>(factory,4):nullptr;
    if(!triggers)return 0;
    void* root=aim_mode_named_object(triggers,"root");
    if(!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4u)return 0;
    // Only the live root and its direct message-16 children are ADS entries.
    // Same-mask stance triggers elsewhere in the graph are never considered.
    const u32 begin=field<u32>(root,0x18),end=field<u32>(root,0x1c);
    if((begin||end)&&((((begin|end)&3u)!=0)||end<begin||(!begin&&end)))return 0;
    const u32 childCount=(end-begin)>>2;
    if(childCount>8u)return 0;
    void* modes[8]={};u32 modeCount=0;
    for(u32 i=0;i<childCount;i++){
        void* child=((void**)begin)[i];
        if(!child)return 0;
        if(field<void*>(child,0)==engine<void*>(0x941610)&&field<u32>(child,0x30)==16u)
            modes[modeCount++]=child;
    }
    const PlaybackInstanceList::Header list=PlaybackInstanceList::Read(context);
    if(!list.count)return 0;
    if(!list.head||list.count>256u)return 0;
    void* node=field<void*>(list.head,0);
    bool waiting=false;
    for(u32 i=0;i<list.count;i++){
        if(!node||node==list.head)return 0;
        void* instance=field<void*>(node,8);
        node=field<void*>(node,0);
        if(!instance)return 0;
        void* trigger=field<void*>(instance,0xc);
        bool aim=trigger==root;
        for(u32 m=0;!aim&&m<modeCount;m++)if(trigger==modes[m])aim=true;
        if(!aim)continue;
        void* bundle=field<void*>(instance,8);
        if(!bundle||field<u8>(bundle,0x2b))continue; // only forward, non-looping entries
        const float length=field<float>(bundle,0x1c);
        const float elapsed=field<float>(instance,0x10);
        const float rate=field<float>(instance,0x38);
        // NaN fails the comparisons; reverse/negative entries do not gate entry.
        if(!(length>0.0f&&length<=60.0f)||!(elapsed>=0.0f)||!(rate>=0.0f))continue;
        if(elapsed<length)waiting=true;
    }
    if(node!=list.head||!waiting)return 0;
    // Re-prove owner, ADS and the exact animation graph after list traversal.
    if(LocalInfantryAccess::currentLocalPlayer()!=playerNow||LensLocalActor()!=actorNow||
       inspect_weapon(actorNow)!=held||!field<u8>(held,0x1cc)||field<u32>(zoom,0xc)==0||
       field<void*>(held,0x18c)!=zoom||field<void*>(held,0x1a4)!=component||
       field<void*>(component,0)!=engine<void*>(0x8f6ca0)||field<void*>(component,4)!=context||
       field<void*>(context,0x48)!=factory||field<void*>(factory,4)!=triggers)return 0;
    return 1;
}
#include "action_core/WeaponProfileBinding.h"
static bool aim_mode_capability(void* weapon,AimModeContract& out);
static bool RootPlayedMember(void*,void*,void*,void*&);
static bool mcx_template(void*);
static bool McxM3CurrentKeyHudOwned(void*);
static bool mcx_weapon_key_allowed(void* actor,void* weapon,void* packet){
 if(!actor||!weapon||!packet||!mcx_template(weapon)||!LocalInfantryAccess::aliveAndControlled(actor)||!field<u8>(weapon,0x1cc))return false;
 AimModeContract c;return aim_mode_capability(weapon,c)&&(field<u32>(packet,0x100)&(1u<<16));
}
#include "action_core/AimModeHud.h"

struct AimModeSwitchState {
    void *actor,*weapon,*context,*trigger,*root,*enterNormal,*enterSide,*transition;
    u32 rootBundleSlot,transitionBegin,transitionEnd,down,checked,transitionArmed,profileGeneration;void* profileFactory;
    AimModeContract authored;
};
static AimModeSwitchState aim_mode_switch_state;
static bool AuthoredAimCached(void* weapon,void* context){
    const auto& s=aim_mode_switch_state;
    if(!weapon||!context||!s.checked||s.weapon!=weapon||s.context!=context||
       s.profileGeneration!=AmmoProfile::authoredSideRevision||!s.actor||s.actor!=local_actor()||
       !ActionOwnerLive(aim_switch_owner,s.actor,weapon)||!field<u8>(weapon,0x1cc)||inspect_weapon(s.actor)!=weapon)return false;
    void* component=field<void*>(weapon,0x1a4);
    return component&&field<void*>(component,0)==engine<void*>(0x8f6ca0)&&field<void*>(component,4)==context&&
           s.profileFactory==field<void*>(context,0x48);
}
static bool AuthoredAimCurrent(void* weapon,void* context){
    return aim_mode_switch_state.authored.context&&AuthoredAimCached(weapon,context);
}
enum class AimModeAdmission { Pending,Unsupported,Supported };
__declspec(noinline) static AimModeAdmission aim_mode_admission(void* weapon,AimModeContract& out){
    if(WeaponProfileIndex(weapon)>=0)
        return aim_mode_contract(weapon,out)&&WeaponProfileAimEnabled(weapon,out.context)?
            AimModeAdmission::Supported:AimModeAdmission::Unsupported;
    void* actor=local_actor();
    // The same graph may become usable once this equipment deploys or input control returns.
    if(!actor||!weapon||inspect_weapon(actor)!=weapon||!LocalInfantryAccess::aliveAndControlled(actor)||
       !field<u8>(weapon,0x1cc))return AimModeAdmission::Pending;
    void* component=field<void*>(weapon,0x1a4);
    void* context=component&&field<void*>(component,0)==engine<void*>(0x8f6ca0)?field<void*>(component,4):0;
    if(!context||!field<void*>(context,0x48))return AimModeAdmission::Pending;
    if(AuthoredAimCached(weapon,context)){
        out=aim_mode_switch_state.authored;
        return out.context?AimModeAdmission::Supported:AimModeAdmission::Unsupported;
    }
    u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);
    const auto* profile=name?AmmoProfile::LookupAuthoredSide(name,length):0;
    return profile&&AuthoredAimGraph(context,*profile,out)?AimModeAdmission::Supported:AimModeAdmission::Unsupported;
}
static bool aim_mode_capability(void* weapon,AimModeContract& out){
    return aim_mode_admission(weapon,out)==AimModeAdmission::Supported;
}
#include "action_core/AimModeDeferred.h"
#include "action_core/AimModeMemory.h"
static bool McxM3PresentationSide(void*,bool);
static bool McxM3HudSide(void*,bool);
#include "action_core/UnifiedAimFov.h"
#include "action_core/AimModeCrosshair.h"
static void aim_mode_reset_state() {
    aim_mode_cancel_deferred();
    aim_mode_switch_state.context=aim_mode_switch_state.trigger=aim_mode_switch_state.root=0;
    aim_mode_switch_state.enterNormal=aim_mode_switch_state.enterSide=aim_mode_switch_state.transition=0;
    aim_mode_switch_state.rootBundleSlot=aim_mode_switch_state.transitionBegin=aim_mode_switch_state.transitionEnd=0;
    aim_mode_switch_state.checked=0;aim_mode_switch_state.transitionArmed=0;
    aim_mode_switch_state.authored={};
}
static void aim_mode_sync_entry() {
    if(!aim_mode_switch_state.context||!aim_mode_switch_state.rootBundleSlot)return;
    bool side=(field<u32>(aim_mode_switch_state.context,8)&16)!=0;
    *(void**)aim_mode_switch_state.rootBundleSlot=side?aim_mode_switch_state.enterSide:aim_mode_switch_state.enterNormal;
}
static void aim_mode_disable_transition() {
    if(aim_mode_switch_state.trigger&&aim_mode_switch_state.transitionBegin)
        *((u32*)((u8*)aim_mode_switch_state.trigger+0xc))=aim_mode_switch_state.transitionBegin;
    aim_mode_switch_state.transitionArmed=0;
}
static bool mcx_binding_enabled(void* map){
 if(!infantry_map(map))return false;
 void* a=local_actor();void* w=a?inspect_weapon(a):0;AimModeContract c;
 return a&&LocalInfantryAccess::aliveAndControlled(a)&&mcx_template(w)&&field<u8>(w,0x1cc)&&aim_mode_capability(w,c);
}
static bool EquipmentReloadBlockedFor(void*,void*);
static void StopLocalActionSound(void*& active);
static void StartLocalActionSound(const WeaponProfile::SoundReference& reference,void*& active);
#include "action_core/McxM3.h"
#include "action_core/DefaultSideInput.h"
#include "action_core/WeaponMultiZoom.h"
#include "action_core/PlayerSpringAmplitude.h"

// FB-04: full-screen thermal is a main-ADS fallback. Generic SIDE is a
// presentation lease at native level 1 (the native context bit stays main),
// while authored/MCX/MK47 side aim keeps the same ZoomComp and switches the
// context bit. Suppress the fallback during either side view, including the
// return tail; the T slot memory itself is not touched. This is read-only and
// mode-agnostic so hybrid aim keeps its native side-aim behavior.
static bool LensSideAimActive(void* actor,void* weapon,void* zoom){
    if(!actor||!weapon||!zoom||field<u32>(zoom,0xc)==0)return false;
    // FB-03 high-main -> temporary level-1 entry: the setter runs one packet
    // before motion.side is latched, so suppress the fallback through the
    // side-entry transition as well (does not depend on nativeOnly/Live).
    if(zoom==field<void*>(weapon,0x18c)&&DefaultSideEntryPending(actor,weapon))return true;
    if(!default_side.presentationOnly&&default_side.valid&&
       default_side.actor==actor&&default_side.weapon==weapon&&
       DefaultSideLive()&&!default_side.nativeOnly&&
       field<u32>(zoom,0xc)==1&&
       (default_side.motion.side||default_side.motion.lowering>0.0f))
        return true;
    void* component=field<void*>(weapon,0x1a4);
    if(!component||field<void*>(component,0)!=engine<void*>(0x8f6ca0))return false;
    void* context=field<void*>(component,4);
    if(!context)return false;
    const bool side=(field<u32>(context,8)&16u)!=0;
    return side||McxM3PresentationSide(context,side);
}
#include "action_core/SlideSidePresentation.h"
#include "action_core/SideZoomLod.h"
#include "action_core/SideMovementGait.h"
#include "action_core/AuthoredOpticInput.h"
static void AimModeSwitchInput(void* ring,void* packet,void* actor) {
    McxM3Prepare(actor);AimModeMemoryPrepare(actor);
    bool down=packet&&(field<u32>(packet,0x100)&(1u<<14))&&field<float>(packet,14*4)>0.5f;
    const bool meleeHeld=shortcut_down(&melee_source);
    const bool freshSideMelee=DefaultSideFreshMelee(meleeHeld,ring&&packet&&!field<u32>(ring,0x38));
    void* weapon=actor?inspect_weapon(actor):0;
    void* comp=weapon?field<void*>(weapon,0x1a4):0;
    void* liveContext=comp?field<void*>(comp,4):0;
    int profileIndex=WeaponProfileIndex(weapon);
    u32 profileGeneration=profileIndex>=0?WeaponProfiles[profileIndex].generation:AmmoProfile::authoredSideRevision;
    void* profileFactory=liveContext?field<void*>(liveContext,0x48):0;
    if(aim_mode_switch_state.profileGeneration!=profileGeneration||aim_mode_switch_state.profileFactory!=profileFactory||aim_mode_switch_state.actor!=actor||aim_mode_switch_state.weapon!=weapon||aim_mode_switch_state.context!=liveContext||!ActionOwnerLive(aim_switch_owner,actor,weapon)) {
        bool abandonedIntent=aim_mode_deferred.pending!=0;
        aim_mode_switch_state.actor=actor;aim_mode_switch_state.weapon=weapon;aim_mode_switch_state.down=0;
        aim_mode_reset_state();aim_mode_switch_state.context=liveContext;aim_mode_switch_state.profileGeneration=profileGeneration;aim_mode_switch_state.profileFactory=profileFactory;
        ActionOwnerCapture(aim_switch_owner,actor,weapon);
        // A held press must not carry a deferred request into a new owner/context.
        if(abandonedIntent)aim_mode_switch_state.down=down;
    }
    if(!ring||!packet||!actor||field<u32>(ring,0x38)) {
        if(!DefaultSideCanonical())DefaultSideReset();else DefaultSideStamp();
        aim_mode_cancel_deferred();McxM3CancelGestures(meleeHeld,shortcut_down(&weapon_mode_source));AuthoredOpticCancelGesture(meleeHeld);
        if(aim_mode_switch_state.checked&&aim_mode_switch_state.context==liveContext) {
            if(aim_mode_switch_state.rootBundleSlot&&aim_mode_switch_state.enterNormal)
                *(void**)aim_mode_switch_state.rootBundleSlot=aim_mode_switch_state.enterNormal;
            if(aim_mode_switch_state.trigger&&aim_mode_switch_state.transitionBegin)
                *((u32*)((u8*)aim_mode_switch_state.trigger+0xc))=aim_mode_switch_state.transitionEnd;
        }
        aim_mode_switch_state.checked=0;aim_mode_switch_state.transitionArmed=0;
        aim_mode_switch_state.authored={};
        aim_mode_switch_state.down=down;return;
    }
    if(!aim_mode_switch_state.checked) {
        AimModeContract contract;
        const auto admission=aim_mode_admission(weapon,contract);
        if(admission==AimModeAdmission::Supported) {
            aim_mode_switch_state.context=contract.context;
            aim_mode_switch_state.trigger=contract.modeTrigger;
            aim_mode_switch_state.root=contract.rootTrigger;
            aim_mode_switch_state.enterNormal=contract.enterNormal;
            aim_mode_switch_state.enterSide=contract.enterSide;
            aim_mode_switch_state.transition=contract.transition;
            aim_mode_switch_state.rootBundleSlot=contract.rootBundleSlot;
            aim_mode_switch_state.transitionBegin=contract.transitionBegin;
            aim_mode_switch_state.transitionEnd=contract.transitionEnd;
            if(contract.authored.nativeTransition)aim_mode_switch_state.authored=contract;
            aim_mode_sync_entry();
            aim_mode_disable_transition();
        }
        aim_mode_switch_state.checked=admission!=AimModeAdmission::Pending;
    }
    const bool authoredOptic=AuthoredOpticBind(actor,weapon,liveContext,meleeHeld);
    if(McxM3Input(packet,actor,weapon,liveContext,meleeHeld))return;
    bool edge=down&&!aim_mode_switch_state.down;aim_mode_switch_state.down=down;
    if(authoredOptic)edge=AuthoredOpticMeleeEdge(actor,weapon,packet,meleeHeld,edge);
    if(DefaultSideInput(ring,packet,actor,weapon,down,edge,freshSideMelee)){aim_mode_cancel_deferred();return;}
    const bool authored=AuthoredAimCurrent(weapon,liveContext);
    if((!authored&&!WeaponProfileAimEnabled(weapon,liveContext))||!aim_mode_switch_state.trigger||!aim_mode_switch_state.context) {aim_mode_cancel_deferred();return;}
    if(aim_mode_switch_state.transitionArmed)aim_mode_disable_transition();
    aim_mode_sync_entry();
    void* zoom=weapon?field<void*>(weapon,0x18c):0;
    if(!zoom||field<u32>(zoom,0xc)==0) {aim_mode_cancel_deferred();return;}
    // Match HUD admission; competing explicit weapon selections remain native.
    if(!aim_mode_input_allowed(actor,weapon,packet)) {aim_mode_cancel_deferred();return;}
    if(down)*((float*)packet+14)=0.0f;
    if(!aim_mode_deferred_ready(packet,edge))return;
    SlideSideObserveAction(liveContext);
    if(aim_mode_switch_state.transitionEnd) {
        *((u32*)((u8*)aim_mode_switch_state.trigger+0xc))=aim_mode_switch_state.transitionEnd;
        aim_mode_switch_state.transitionArmed=1;
    }
    typedef void (__thiscall* Mask)(void*,u32);
    void* context=aim_mode_switch_state.context;
    const bool wasSide=(field<u32>(context,8)&16)!=0;
    if(wasSide)
        method<Mask>(context,0x34)(context,16);
    else
        method<Mask>(context,0x2c)(context,16);
    const bool refreshHud=(authored||profileIndex==WeaponProfileIdMk47)&&
        wasSide!=((field<u32>(context,8)&16)!=0);
    aim_mode_sync_entry();
    AimModeFovHandover();
    if(refreshHud)AimModeNotifyGuiIndex();
}

static bool inspect_safe(void* actor,void* w,void* packet) {
    if(!w || !field<u8>(w,0x1cc) || quick_movement_active(actor))return false;
    void* ammo=field<void*>(w,0x194);
    if(!ammo || field<void*>(ammo,0)!=engine<void*>(0x8f5420) || field<u32>(ammo,0x3c)>=2)return false;
    void* zoom=field<void*>(w,0x18c);
    if(zoom && field<u32>(zoom,0xc))return false;
    void* comp=field<void*>(w,0x1a4);void* context=comp?field<void*>(comp,4):0;
    if(!context || field<u8>(context,0x59) || field<u8>(context,0x5a) || field<u8>(context,0x5b) || playing_reload(context))return false;
    if(engine<BusyMethod>(0x5e0510)(w,0,false) || method<BoolMethod>((u8*)actor+0x154,0xf8)((u8*)actor+0x154))return false;
    const u32 actions[]={8,9,12,13,31,37};
    for(u32 i=0;i<sizeof(actions)/sizeof(actions[0]);i++) {
        float v=field<float>(packet,actions[i]*4);if(v>0.01f || v< -0.01f)return false;
    }
    return !other_selection(packet,0);
}
static bool EquipmentReloadBlockedFor(void* actor,void* weapon);
static InspectRoute InspectRouteFor(void* weapon,void* context);
static void InspectClearRequest() {
    inspect_ticket.ready=false;
    ActionOwnerClear(inspect_ticket_owner);
}
static bool InspectRequestLive() {
    if(!inspect_ticket.ready)return false;
    if(RuntimeConfig.inspectMode&&clock_ms()-inspect_ticket.queuedAt<=inspect_request_ms&&
       ActionOwnerLive(inspect_ticket_owner,inspect_ticket.actor,inspect_ticket.weapon))return true;
    InspectClearRequest();
    return false;
}
static bool InspectQueue(void* actor,void* weapon,void* context,u32 now,InspectRoute route) {
    if(!context||route==InspectNoRoute||
       !ActionOwnerCapture(inspect_ticket_owner,actor,weapon))return false;
    if(inspect_ticket_owner.context!=context){InspectClearRequest();return false;}
    inspect_ticket={actor,weapon,context,now,true,route==InspectAnimation,route};
    return true;
}
static bool ReloadKeyPreparingInspect(void* actor,void* weapon,void* context);
struct InspectPlayback { void *actor,*weapon,*context,*instance,*bundle,*child,*idle; };
static InspectPlayback inspect_playback;
static void* inspect_sound;
static void* ReloadSoundBackendModule();
static void* NativeSoundExplicit(void* owner,const char* name);

static void* LocalActionSoundTable() {
    auto* module=static_cast<u8*>(ReloadSoundBackendModule());
    if(!module)return 0;
    void* table=module+0x3b128;
    return field<void*>(table,0x20)==module+0x171e0&&
           field<void*>(table,0x34)==module+0x160d0&&
           field<void*>(table,0x04)==module+0x16b30?table:0;
}
static void StopLocalActionSound(void*& active) {
    void* sound=active;
    active=0;
    if(!sound)return;
    void* table=LocalActionSoundTable();
    if(!table||field<void*>(sound,0)!=table)return;
    method<VoidMethod>(sound,0x34)(sound);
    method<VoidMethod>(sound,0x04)(sound);
}
static void StartLocalActionSound(const WeaponProfile::SoundReference& reference,void*& active) {
    StopLocalActionSound(active);
    if(reference.mode!=WeaponProfile::Explicit||!reference.name[0])return;
    void* table=LocalActionSoundTable();
    if(!table)return;
    // The stock UI path at 0x63bbc6 creates standalone Sound instances.
    // These local action cues do not borrow a weapon provider.
    void* sound=NativeSoundExplicit(0,reference.name);
    if(!sound)return;
    if(field<void*>(sound,0)!=table){
        method<VoidMethod>(sound,0x04)(sound);
        return;
    }
    void* definition=field<void*>(sound,0xc);
    if(definition&&field<void*>(definition,0)==static_cast<u8*>(table)+0x78&&field<u32>(definition,8)==1) {
        const u32 samples=field<u32>(definition,0x7c);
        // The chosen template has only one sample; start index 0 without
        // asking the native random-sample path to choose again.
        typedef bool (__thiscall* PlaySample)(void*,int,int);
        if(samples&&field<u32>(definition,0x80)-samples==4&&method<PlaySample>(sound,0x20)(sound,0,1)) {
            active=sound;
            return;
        }
    }
    method<VoidMethod>(sound,0x04)(sound);
}
static void InspectStopSound(){StopLocalActionSound(inspect_sound);}
static void InspectStartSound(const WeaponProfile::SoundReference& reference){StartLocalActionSound(reference,inspect_sound);}
static void InspectClearPlayback() {
    InspectStopSound();
    inspect_playback.instance=0;
    ActionOwnerClear(inspect_playback_owner);
}
static bool ActionCoreInspectTracked(void* actor,void* weapon,void* context) {
    return ActionOwnerLive(inspect_playback_owner,actor,weapon)&&inspect_playback.instance && inspect_playback.actor==actor && inspect_playback.weapon==weapon && inspect_playback.context==context;
}
static void InspectEndConfiguredPlayback(void* context) {
    // Only a proven, event-free instance from our explicit dispatch can be
    // hidden early. Native cancellation/retirement still owns the live list.
    if(inspect_playback.idle)return;
    void* instance=inspect_playback.instance;void* bundle=inspect_playback.bundle;void* trigger=0;
    if(!RootPlayedMember(context,bundle,instance,trigger)||trigger!=inspect_playback.child)return;
    const float duration=field<float>(bundle,0x1c);
    if(!(duration>0.0f&&duration<=60.0f))return;
    *((float*)((u8*)instance+0x24))=0.0f;
    *((float*)((u8*)instance+0x10))=duration;
}
// Validate membership before dereferencing a retained playback identity.
static bool InspectPlaying(void* context) {
    if(inspect_playback.instance&&!ActionOwnerLive(inspect_playback_owner,inspect_playback.actor,inspect_playback.weapon)) {
        InspectClearPlayback();
        return false;
    }
    if(!inspect_playback.instance || inspect_playback.context!=context)return false;
    void* actor=local_actor();void* w=inspect_weapon(actor);
    void* comp=w?field<void*>(w,0x1a4):0;
    if(!RuntimeConfig.inspectMode || actor!=inspect_playback.actor || w!=inspect_playback.weapon ||
       !comp || field<void*>(comp,4)!=context || !processed_packet || processed_block ||
       !inspect_safe(actor,w,processed_packet) || field<float>(processed_packet,32*4)>0.5f) {
        if(actor==inspect_playback.actor&&w==inspect_playback.weapon&&comp&&field<void*>(comp,4)==context)
            InspectEndConfiguredPlayback(context);
        InspectClearPlayback();
        return false;
    }
    void* head=field<void*>(context,0x60);
    if(head && field<u32>(context,0x64)<=256) {
        void* node=field<void*>(head,0);
        for(u32 n=0;node && node!=head && n<256;n++,node=field<void*>(node,0)) {
            void* inst=field<void*>(node,8);
            if(inst!=inspect_playback.instance)continue;
            if(field<void*>(inst,8)!=inspect_playback.bundle || field<void*>(inst,0xc)!=inspect_playback.child)break;
            void* bundle=field<void*>(inst,8);
            float t=field<float>(inst,0x10),length=field<float>(bundle,0x1c);
            if(!field<u8>(bundle,0x29) && !field<u8>(bundle,0x2b) && t>=0 && t<length &&
               (t==0 || field<float>(inst,0x28)>0))return true;
            break;
        }
    }
    InspectClearPlayback();
    return false;
}
static void InspectMaintainPlayback() {
    if(inspect_playback.instance)InspectPlaying(inspect_playback.context);
}
static bool InspectKeepStill(void* context) {
    if(InspectPlaying(context))return true;
    if(!RuntimeConfig.inspectMode||!processed_packet||processed_block)return false;
    void* actor=local_actor();void* weapon=inspect_weapon(actor);
    bool requested=InspectRequestLive()&&inspect_ticket.actor==actor&&inspect_ticket.weapon==weapon&&inspect_ticket.context==context;
    return (requested||ReloadKeyPreparingInspect(actor,weapon,context))&&inspect_safe(actor,weapon,processed_packet);
}
static bool TrackInspect(void* actor,void* w,void* context,void* child,void* idle) {
    InspectClearPlayback();
    // The native trigger can finish without creating an instance, or change
    // the selected equipment before returning. Keep a reference only for play
    // observed under the same request and animation context.
    if(local_actor()!=actor||inspect_weapon(actor)!=w||inspect_ticket_owner.context!=context||
       !ActionOwnerLive(inspect_ticket_owner,actor,w))return false;
    void* head=field<void*>(context,0x60);
    if(!head || field<u32>(context,0x64)>256)return false;
    void* node=field<void*>(head,0);
    for(u32 n=0;node && node!=head && n<256;n++,node=field<void*>(node,0)) {
        void* inst=field<void*>(node,8);
        if(!inst || field<void*>(inst,0xc)!=child)continue;
        void* bundle=field<void*>(inst,8);
        if(!bundle || field<u8>(bundle,0x29) || field<u8>(bundle,0x2b) || field<float>(inst,0x10)<0 ||
           !(field<float>(inst,0x10)<field<float>(bundle,0x1c)))continue;
        if(!ActionOwnerCapture(inspect_playback_owner,actor,w))return false;
        if(inspect_playback_owner.context!=context){ActionOwnerClear(inspect_playback_owner);return false;}
        inspect_playback={actor,w,context,inst,bundle,child,idle};
        return true;
    }
    return false;
}
// Return the animation owner for the two native idle layouts we support.
static void* inspect_idle_child(void* trigger) {
    u32 begin=field<u32>(trigger,0x18),end=field<u32>(trigger,0x1c);
    u32 b=field<u32>(trigger,8),e=field<u32>(trigger,0xc);
    if(begin==end && b && e>b && e-b<=256 && !((e-b)&3))return trigger;
    if(!begin || end-begin!=4 || b!=e)return 0;
    void* child=*(void**)begin;
    if(!child || field<void*>(child,0)!=engine<void*>(0x9415c0) || field<u32>(child,0x18)!=field<u32>(child,0x1c))return 0;
    b=field<u32>(child,8);e=field<u32>(child,0xc);
    return b && e>b && e-b<=256 && !((e-b)&3)?child:0;
}
struct InspectCandidate {
    void* bundle;
    float rate;
    WeaponProfile::SoundReference sound;
    WeaponProfile::ActionFades fades;
};
struct InspectPool {
    void *trigger,*factory;
    InspectCandidate candidates[WeaponProfile::InspectCount];
    u32 count,generation;
    int profileIndex;
};
struct InspectNativePath {void* trigger;void* child;bool idle;};
static bool FindInspectNativePath(void* context,InspectNativePath& path);
static void* DirectInspectBundle(void* factory,const char* source,u32 slot,const char* name);
static bool InspectSameSound(const WeaponProfile::SoundReference& first,const WeaponProfile::SoundReference& second) {
    const bool explicitSound=first.mode==WeaponProfile::Explicit;
    return explicitSound==(second.mode==WeaponProfile::Explicit)&&
           (!explicitSound||WeaponProfile::Equal(first.name,second.name));
}
static bool InspectConfiguredBundle(void* bundle) {
    if(!bundle||field<u32>(bundle,8)!=1||field<u32>(bundle,0x14))return false;
    for(u32 flag=0x28;flag<=0x2e;flag++)if(field<u8>(bundle,flag))return false;
    const float length=field<float>(bundle,0x1c);
    if(!(length>0.0f&&length<=60.0f))return false;
    void* head=field<void*>(bundle,4);void* record=head?field<void*>(head,0):0;
    return record&&record!=head&&field<void*>(head,4)==record&&field<void*>(record,0)==head&&
           field<float>(record,8)==0.0f&&WeaponFireAsset(field<void*>(record,0xc));
}
static void* InspectConfiguredFactory(void* weapon,void* context) {
    void* actor=local_actor();
    if(!actor||!weapon||!context||!LocalInfantryAccess::aliveAndControlled(actor)||inspect_weapon(actor)!=weapon)return 0;
    void* comp=field<void*>(weapon,0x1a4);
    if(!comp||field<void*>(comp,0)!=engine<void*>(0x8f6ca0)||field<void*>(comp,4)!=context)return 0;
    void* factory=field<void*>(context,0x48);
    return factory&&field<void*>(factory,0)==engine<void*>(0x940c74)?factory:0;
}
static bool InspectConfiguredRevisionLive(const InspectPool& pool,void* weapon,void* context) {
    if(pool.profileIndex>=0)
        return WeaponProfiles[pool.profileIndex].generation==pool.generation&&WeaponProfileBinding(weapon,context)==pool.profileIndex;
    return AmmoProfile::authoredInspectRevision==pool.generation;
}
static u32 InspectConfiguredCandidates(void* weapon,void* context,InspectPool& pool) {
    void* factory=InspectConfiguredFactory(weapon,context);
    if(!factory)return 0;
    WeaponProfile::AuthoredInspect profile;
    const char* source=0;
    const int index=WeaponProfileIndex(weapon);
    pool.profileIndex=index;
    if(index>=0) {
        const auto& record=WeaponProfiles[index];
        pool.generation=record.generation;
        if(!WeaponProfile::ReadAuthoredInspect(record.profile,profile)||
           !InspectConfiguredRevisionLive(pool,weapon,context))return 0;
        source=WeaponProfileRegistrations[index].profile;
    }else {
        u32 length=0;
        const char* name=WeaponProfileTemplateName(weapon,length);
        const auto match=name?AmmoProfile::FindWeapon(name,length):AmmoProfile::Match{};
        if(!match.source||match.source->authoredInspect.Empty())return 0;
        source=match.source->source;
        profile=match.source->authoredInspect;
        pool.generation=AmmoProfile::authoredInspectRevision;
    }
    pool.factory=factory;
    void* bundles=field<void*>(factory,8);
    if(!bundles)return 0;
    pool.count=0;
    for(u32 slot=0;slot<WeaponProfile::InspectCount;slot++) {
        const char* name=profile.names[slot];
        if(!name[0])continue;
        void* bundle=WeaponProfile::InspectBafName(name)?DirectInspectBundle(factory,source,slot,name):
                                                        aim_mode_named_object(bundles,name);
        if(!InspectConfiguredBundle(bundle))continue;
        const float rate=profile.length[slot]>0?field<float>(bundle,0x1c)/profile.length[slot]:1.0f;
        if(!(rate>0&&rate<=3.402823466e38f))continue;
        const auto& sound=profile.sounds[slot];
        const auto& fades=profile.fades[slot];
        bool duplicate=false;
        for(u32 i=0;i<pool.count;i++) {
            const auto& previous=pool.candidates[i];
            if(previous.bundle==bundle&&previous.rate==rate&&InspectSameSound(previous.sound,sound)&&
               WeaponProfile::SameActionFades(previous.fades,fades)){duplicate=true;break;}
        }
        if(!duplicate)pool.candidates[pool.count++]={bundle,rate,sound,fades};
    }
    return pool.count;
}
static u32 InspectConfiguredPool(void* weapon,void* context,InspectPool& pool) {
    if(!context||field<u8>(context,0x58))return 0;
    void* factory=field<void*>(context,0x48);void* root=field<void*>(context,0x50);
    if(!factory||!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4||(field<u32>(context,8)&4))return 0;
    if(!field<void*>(factory,4))return 0;
    u32 begin=field<u32>(root,0x18),end=field<u32>(root,0x1c);
    if(!begin||end<=begin||end-begin!=8||((begin|end)&3))return 0;
    void* hip=((void**)begin)[1];
    if(!hip||field<void*>(hip,0)!=engine<void*>(0x941c60)||field<u32>(hip,0x24)>9000)return 0;
    if(!InspectConfiguredCandidates(weapon,context,pool))return 0;
    pool.trigger=hip;
    const auto list=PlaybackInstanceList::Read(context);
    if(!list.head||list.count>128)return 0;
    void* node=field<void*>(list.head,0);
    for(u32 i=0;i<list.count;i++) {
        if(!node||node==list.head)return 0;
        void* instance=field<void*>(node,8);if(!instance)return 0;
        void* bundle=field<void*>(instance,8);
        // Native Play can reuse by bundle. Leave any existing idle instance
        // alone and choose only among candidates that can start fresh.
        for(u32 j=0;j<pool.count;) {
            if(pool.candidates[j].bundle==bundle)pool.candidates[j]=pool.candidates[--pool.count];
            else ++j;
        }
        node=field<void*>(node,0);
    }
    return node==list.head?pool.count:0;
}
static bool InspectNativeBundlesValid(void* child) {
    if(!child)return false;
    const u32 begin=field<u32>(child,8),end=field<u32>(child,0xc);
    if(!begin||end<=begin||end-begin>256||((end-begin)&3))return false;
    for(u32 at=begin;at<end;at+=4) {
        void* bundle=*(void**)at;
        if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||
           !(field<float>(bundle,0x1c)>0&&field<float>(bundle,0x1c)<=60))return false;
    }
    return true;
}
static bool InspectNativeIdleAvailable(void* context) {
    InspectNativePath path={};
    if(!FindInspectNativePath(context,path)||!path.idle)return false;
    const auto list=PlaybackInstanceList::Read(context);
    if(!list.head||list.count>128)return false;
    void* node=field<void*>(list.head,0);
    for(u32 i=0;i<list.count;i++) {
        if(!node||node==list.head)return false;
        void* instance=field<void*>(node,8);if(!instance)return false;
        if(field<void*>(instance,0xc)==path.child) {
            void* bundle=field<void*>(instance,8);
            if(bundle&&field<float>(instance,0x10)<field<float>(bundle,0x1c)&&
               field<float>(instance,0x28)>0)return false;
        }
        node=field<void*>(node,0);
    }
    return node==list.head;
}
static bool InspectConfiguredDispatch(void* context) {
    if(!InspectRequestLive()||!inspect_ticket.tryConfigured||context!=inspect_ticket.context||!InspectKeepStill(context))return false;
    if(InspectPlaying(context)){InspectClearRequest();return true;}
    InspectPool pool={};
    void* actor=inspect_ticket.actor;void* weapon=inspect_ticket.weapon;
    if(!InspectConfiguredPool(weapon,context,pool))return false;
    InspectClearPlayback();
    if(!ActionOwnerCapture(inspect_playback_owner,actor,weapon))return false;
    const u32 index=WeaponVariantIndex(pool.count+(InspectNativeIdleAvailable(context)?1u:0u));
    if(inspect_playback_owner.context!=context||!ActionOwnerLive(inspect_playback_owner,actor,weapon)||
       InspectConfiguredFactory(weapon,context)!=pool.factory||!InspectConfiguredRevisionLive(pool,weapon,context)) {
        ActionOwnerClear(inspect_playback_owner);
        return false;
    }
    inspect_ticket.tryConfigured=false;
    if(index==pool.count) {
        // Keep this request ready for the native idle route. Its trigger
        // still chooses its own bundle and dispatches its original events.
        ActionOwnerClear(inspect_playback_owner);
        return false;
    }
    const InspectCandidate& candidate=pool.candidates[index];
    void* bundle=candidate.bundle;
    const auto before=PlaybackInstanceList::Read(context);
    inspect_ticket.ready=false;
    typedef void* (__thiscall* Play)(void*,void*,void*,u32,float,float);
    // The native HIP branch supplies the layer priority. Never use the
    // 9000-plus range which clears every active animation in the context.
    void* instance=engine<Play>(0x7f7a20)(context,pool.trigger,bundle,field<u32>(pool.trigger,0x24),-1.0f,candidate.rate);
    const bool current=ActionOwnerLive(inspect_playback_owner,actor,weapon)&&
                       local_actor()==actor&&InspectConfiguredFactory(weapon,context)==pool.factory;
    void* trigger=0;
    if(current&&RootPlayedMember(context,bundle,instance,trigger)&&trigger==pool.trigger) {
        inspect_playback={actor,weapon,context,instance,bundle,trigger,0};
        if(!inspect_ticket.ready)InspectClearRequest();
        if(InspectConfiguredRevisionLive(pool,weapon,context)){
            WeaponActionSetFades(instance,bundle,trigger,candidate.fades);
            InspectStartSound(candidate.sound);
        }
        else {
            InspectEndConfiguredPlayback(context);
            InspectClearPlayback();
        }
        return true;
    }
    ActionOwnerClear(inspect_playback_owner);
    // A non-null but unverified result may already have played. Only a
    // demonstrated rejection can hand this request back to the native idle path.
    if(!instance&&current&&InspectConfiguredRevisionLive(pool,weapon,context)&&!inspect_ticket.ready&&RuntimeConfig.inspectMode&&
       clock_ms()-inspect_ticket.queuedAt<=inspect_request_ms&&ActionOwnerLive(inspect_ticket_owner,actor,weapon)&&
       processed_packet&&!processed_block&&inspect_safe(actor,weapon,processed_packet)) {
        const auto after=PlaybackInstanceList::Read(context);
        if(after.head==before.head&&after.count==before.count) {
            InspectPool remaining={};
            if(InspectConfiguredPool(weapon,context,remaining)){
                for(u32 i=0;i<remaining.count;i++)if(remaining.candidates[i].bundle==bundle){
                    inspect_ticket.ready=true;
                    return false;
                }
            }
        }
    }
    if(!inspect_ticket.ready)InspectClearRequest();
    return true;
}
static bool inspect_dispatch(void* trigger,void* child,void* context) {
    if(!ActionOwnerLive(inspect_ticket_owner,inspect_ticket.actor,inspect_ticket.weapon))return false;
    void* actor=local_actor();void* w=inspect_weapon(actor);void* comp=w?field<void*>(w,0x1a4):0;
    if(actor!=inspect_ticket.actor || w!=inspect_ticket.weapon || !comp || field<void*>(comp,4)!=context ||
       !processed_packet || processed_block || !inspect_safe(actor,w,processed_packet))return false;
    void* head=field<void*>(context,0x60);
    if(!head || field<u32>(context,0x64)>256)return false;
    void* node=field<void*>(head,0);
    for(u32 n=0;node && node!=head && n<256;n++,node=field<void*>(node,0)) {
        void* inst=field<void*>(node,8);if(!inst || field<void*>(inst,0xc)!=child)continue;
        void* bundle=field<void*>(inst,8);
        if(bundle && field<float>(inst,0x10)<field<float>(bundle,0x1c) && field<float>(inst,0x28)>0)return false;
    }
    typedef bool (__thiscall* Play)(void*,void*);
    bool result=engine<Play>(0x7feec0)(trigger,context);
    const bool tracked=result&&TrackInspect(actor,w,context,child,trigger);
    // Native fire-mode inspection has a separate DefaultSoundComp cue.
    // Dispatch only after a playback instance was actually created; never
    // send a weapon fire-mode event or mutate its mode/ammunition state.
    if(tracked &&
       field<void*>(trigger,0)==engine<void*>(0x941408) &&
       field<u32>(trigger,0x30)==8) {
        void* sound=field<void*>(w,0x190);
        if(sound && field<void*>(sound,0)==engine<void*>(0x8f5f30) && field<void*>(sound,-4)==w)
            engine<EventMethod>(0x608790)(sound,0);
    }
    return result;
}
static bool FindInspectNativePath(void* context,InspectNativePath& path) {
    if(!context)return false;
    // Follow the active root, not the registry: otherwise zoom and hip-fire
    // message-8 triggers are ambiguous. SwitchMessage uses context+8 exactly.
    void* root=field<void*>(context,0x50);if(!root)return false;
    void* todo[128];void* seen[256];u32 count=1,visited=0;todo[0]=root;void* fallback=0;void* fallbackChild=0;bool fallbackAllowed=true;
    while(count && visited<256) {
        void* tr=todo[--count];if(!tr)continue;
        bool duplicate=false;for(u32 j=0;j<visited;j++)if(seen[j]==tr){duplicate=true;break;}
        if(duplicate)continue;seen[visited++]=tr;
        void* vt=field<void*>(tr,0);u32 b=field<u32>(tr,0x18),e=field<u32>(tr,0x1c);
        if(vt==engine<void*>(0x941cb0)) {
            if(void* child=inspect_idle_child(tr)){
                if(InspectNativeBundlesValid(child)){path={tr,child,true};return true;}
                continue;
            }
            // Standard empty RandomTrigger means no idle animation exists.
            if(b!=e) {
                if(!b || e-b!=4){fallbackAllowed=false;continue;}
                void* child=*(void**)b;
                if(!child || field<void*>(child,0)!=engine<void*>(0x9415c0) ||
                   field<u32>(child,8)!=field<u32>(child,0xc) || field<u32>(child,0x18)!=field<u32>(child,0x1c))fallbackAllowed=false;
            }
            continue;
        }
        if(vt==engine<void*>(0x941408) && field<u32>(tr,0x30)==8) {
            // BC2 SCAR-H: MessageTrigger -> RandomTrigger -> inspect bundle.
            // Track the actual child instance, while dispatching its message owner.
            void* child=inspect_idle_child(tr);
            if(InspectNativeBundlesValid(child)){if(fallback && fallback!=tr)fallbackAllowed=false;fallback=tr;fallbackChild=child;}
        }
        if(b==e)continue;
        if(!b || e<b || e-b>256 || ((e-b)&3))return false;
        if(vt==engine<void*>(0x941610)) {
            u32 index=!(field<u32>(context,8)&field<u32>(tr,0x30)) && e-b>=8?1:0;
            if(count>=128)return false;todo[count++]=((void**)b)[index];
        } else {
            for(u32 at=b;at<e;at+=4){if(count>=128)return false;todo[count++]=*(void**)at;}
        }
    }
    if(count || !fallbackAllowed || !fallback)return false;
    path={fallback,fallbackChild,false};return true;
}
static InspectRoute InspectRouteFor(void* weapon,void* context) {
    if(inspect_playback.instance&&inspect_playback.context==context&&inspect_playback.weapon==weapon&&
       ActionOwnerLive(inspect_playback_owner,inspect_playback.actor,weapon)) {
        void* trigger=0;
        if(RootPlayedMember(context,inspect_playback.bundle,inspect_playback.instance,trigger)&&trigger==inspect_playback.child&&
           field<float>(inspect_playback.instance,0x10)<field<float>(inspect_playback.bundle,0x1c))return InspectAnimation;
    }
    InspectPool pool={};InspectNativePath native={};
    // Route a press by available resources, even if the actual playback is
    // temporarily unsafe or one of its Bundle instances has not retired yet.
    if(InspectConfiguredCandidates(weapon,context,pool))return InspectAnimation;
    if(!FindInspectNativePath(context,native))return InspectNoRoute;
    return native.idle?InspectAnimation:InspectFireModeAnimation;
}
static void InspectFallback(void* context) {
    if(!InspectRequestLive()||context!=inspect_ticket.context||!InspectKeepStill(context))return;
    if(InspectConfiguredDispatch(context))return;
    if(inspect_ticket.route!=InspectFireModeAnimation)return;
    InspectNativePath native={};
    if(!FindInspectNativePath(context,native)||native.idle)return; // native IdleTrigger will consume it
    inspect_ticket.ready=false;
    inspect_dispatch(native.trigger,native.child,context); // animation only; no fire-mode message/input
    if(!inspect_ticket.ready)InspectClearRequest();
}
extern "C" bool __fastcall InspectIdle(void* trigger,void*,void* context) {
    typedef bool (__thiscall* Play)(void*,void*);
    if(InspectPlaying(context) && (!inspect_playback.idle||trigger==inspect_playback.idle))return true;
    if(InspectRequestLive()&&inspect_ticket.route==InspectAnimation&&context==inspect_ticket.context&&field<void*>(trigger,0)==engine<void*>(0x941cb0)) {
        if(InspectConfiguredDispatch(context))return true;
        void* child=inspect_idle_child(trigger);
        if(InspectNativeBundlesValid(child)){
            inspect_ticket.ready=false;
            const bool played=inspect_dispatch(trigger,child,context);
            if(!inspect_ticket.ready)InspectClearRequest();
            return played;
        }
        // Empty idle does not consume the request before the fallback can run.
    }
    return engine<Play>(0x7ff0c0)(trigger,context);
}

#include "action_core/AdsReloadBinding.h"
#include "action_core/ModernReload.h"
#include "action_core/WeaponProfileFireModes.h"
#include "action_core/SprintFireWeapon.h"
#include "action_core/JumpFireWeapon.h"
#include "far_bot_collision_lod.hpp"
#include "action_core/ReloadPostureFacts.h"
#include "action_core/AdsReferenceRead.h"
static void LensPreparationInput(void* ring,void* packet){
    static void* lastRing=0;static void* lastPacket=0;static u32 lastSerial=0,lastBlock=0;
    if(!ring||!packet){lastRing=lastPacket=0;return;}
    const u32 serial=field<u32>(ring,0x28),block=field<u32>(ring,0x38);
    if(lastRing==ring&&lastPacket==packet&&lastSerial==serial&&lastBlock==block)return;
    lastRing=ring;lastPacket=packet;lastSerial=serial;lastBlock=block;
    AdsReferenceRead::tick(clock_ms());
    // Copy the template vector only on the native input/simulation thread.
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,false)){LensWeaponPreparation::clear();if(LensFovCoupling::enter()){const u32 m=LensFovCoupling::episode.mode;LensFovCoupling::episode.reset();LensFovCoupling::episode.mode=m;LensFovCoupling::learningReceipt=0;LensFovCoupling::leave();}return;}
    LensFovEpisode::Identity episodeId{};
    const bool identityOkay=LensEpisodeIdentity((u32)player,(u32)actor,(u32)weapon,(u32)zoom,episodeId);
    if(LensFovCoupling::enter()){
        if(identityOkay)LensFovCoupling::episode.input(episodeId,episodeId.level!=0);
        else {const u32 m=LensFovCoupling::episode.mode;LensFovCoupling::episode.reset();LensFovCoupling::episode.mode=m;LensFovCoupling::learningReceipt=0;}
        LensFovCoupling::leave();
    }
    LensWeaponPreparation::refresh(player,actor,weapon,zoom);
}
static int LensReferenceQuery(int request){
    AdsReferenceRead::Snapshot snapshot;const u32 now=clock_ms();AdsReferenceRead::copy(snapshot,now);
    switch(request){case 14:return int(0x56000000u|(snapshot.reason&15u)|(snapshot.known?16u:0u)|((snapshot.known?u32(now-snapshot.observedAt):0u)<<5));case 15:return int(snapshot.reason);
      case 16:return snapshot.known?int(u32(now-snapshot.observedAt)):0;case 17:return int(snapshot.animation);
      case 18:return int(snapshot.attempts);case 19:return int(snapshot.successes);case 21:return int(snapshot.revision);default:return 0;}
}
#include "action_core/FireAimGate.h"
#include "action_core/EquipmentLifecycle.h"
#include "action_core/HandheldLaserLifetime.h"
static bool EquipmentReloadBlockedFor(void* actor,void* weapon){
    EquipmentPhase& phase=equipment_lifecycle.holster;
    return RuntimeConfig.equipmentLifecycle&&equipment_lifecycle.actor==actor&&
        phase.weapon==weapon&&EquipmentPhaseLive(phase)&&
        NativeIdentityLive(equipment_lifecycle.targetOwner,equipment_lifecycle.target);
}

#include "action_core/ReloadSound.h"



#include "action_core/AdsFovTiming.h"
#include "action_core/NativeErrorWrapperReserve.h"
#include "action_core/ZoomTrace.h"

// Emitted-code fixture entry only; never installed into a BF2 hook slot.
extern "C" void __cdecl MeleeP1Drive(void* ring,void* packet,u32 held){
    void* actor=local_actor();melee_source.actor=actor;melee_source.primary=held;melee_source.secondary=0;
    if(packet&&quick_movement_active(actor))*((float*)packet+14)=0.0f;
    refresh_movement_guards(ring,packet,actor);
    MeleeInput(ring,packet);ReturnInput(ring,packet);
}
// Emitted-code policy seams only; not installed in any BF2 hook slot.
extern "C" u32 __cdecl SlideP1ContactPolicy(u32 lastGround,u32 now,u32 grounded){
    return SlideP1::contactContinuityAt(lastGround,now,grounded!=0)?1u:0u;
}
extern "C" u32 __cdecl SlideP1WallPolicy(u32 grounded,u32 gradeBits,u32 yBits){
    union F{u32 u;float f;}g,y;g.u=gradeBits;y.u=yBits;
    return SlideP1::wallSampleEligible(grounded!=0,g.f,y.f)?1u:0u;
}
extern "C" u32 __cdecl HealthRegenCapPolicy(u32 modeValue,u32 hpBits,u32 maxBits){
    union F{u32 u;float f;}hp,maxHp,result;hp.u=hpBits;maxHp.u=maxBits;
    result.f=HealthRules::cap_for_mode(modeValue,hp.f,maxHp.f);return result.u;
}

#include "action_core/RadialFollowObserver.h"
#include "action_core/RadialGestureP1.h"
static bool GestureOwnsPresentation(){return gesture_borrow.active||GestureHasStarted()||VaultPresentation::owns(clock_ms());}
#include "action_core/VaultRuntime.h"
#include "action_core/SwimRuntime.h"
#include "action_core/SwimCommandGate.h"
#include "action_core/SwimAudioMix.h"

extern "C" void* __cdecl memcpy(void*,const void*,unsigned int);
#pragma function(memcpy)
extern "C" void* __cdecl memcpy(void* dst,const void* src,unsigned int n){volatile unsigned char* d=(volatile unsigned char*)dst;const unsigned char* s=(const unsigned char*)src;for(unsigned int i=0;i<n;++i)d[i]=s[i];return dst;}
extern "C" __declspec(dllexport) unsigned int CustomKitP349ReceiveNext=0;
#include "custom_kit_p349/CustomKitP349Module.hpp"
static void* DirectInspectBundle(void* factory,const char* source,u32 slot,const char* name){
    return CustomKitP349::DirectInspectLoad(factory,source,slot,name);
}

#include "action_core/MotionDiagnostic.h"
#include "action_core/NativeTransitionRuntime.h"

#include "action_core/DynamicCrosshair.h"
