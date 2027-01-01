#pragma once
// N-03a runtime integration. Included after DefaultSide and the native ADS/
// reload helpers. Only the current local owner is touched; every missing
// identity, stale entry or malformed level fails open.

static bool WeaponMultiZoomCurrentSide(void* weapon) {
    if(!weapon)return false;
    if(default_side.weapon==weapon&&default_side.motion.side&&
       DefaultSideLive()&&DefaultSideGraphCurrent())return true;
    void* component=field<void*>(weapon,0x1a4);
    void* context=component?field<void*>(component,4):0;
    return context&&(field<u32>(context,8)&16u)!=0;
}

// Small per-live-weapon memory. Stock multi-level weapons are not required to
// own an AimModeMemory proxy, so N-03a keeps its own small identity table.
// It clears on actor/player/kit change or death, matching the respawn lifecycle.
struct WeaponMultiZoomMemoryEntry {
    void* weapon;u32 weaponId,mainLevel,sideLevel;bool used;
};
static WeaponMultiZoomMemoryEntry weapon_multi_zoom_memory[8];
static u32 weapon_multi_zoom_memoryNext=0;
static void* weapon_multi_zoom_actor=0;
static void* weapon_multi_zoom_player=0;
static void* weapon_multi_zoom_kit=0;

static void WeaponMultiZoomMemoryClear() {
    for(u32 i=0;i<8;++i)weapon_multi_zoom_memory[i]=WeaponMultiZoomMemoryEntry();
    weapon_multi_zoom_memoryNext=0;
    weapon_multi_zoom_actor=0;
    weapon_multi_zoom_player=0;
    weapon_multi_zoom_kit=0;
}

static bool WeaponMultiZoomMemorySync(void* actor,void* player) {
    if(!actor||!player||!LocalInfantryAccess::aliveAndControlled(actor)||
       LocalInfantryAccess::currentLocalPlayer()!=player||LensLocalActor()!=actor) {
        if(weapon_multi_zoom_actor||weapon_multi_zoom_player||weapon_multi_zoom_kit)
            WeaponMultiZoomMemoryClear();
        return false;
    }
    void* kit=field<void*>(actor,0x1f0);
    if(actor!=weapon_multi_zoom_actor||player!=weapon_multi_zoom_player||kit!=weapon_multi_zoom_kit) {
        WeaponMultiZoomMemoryClear();
        weapon_multi_zoom_actor=actor;
        weapon_multi_zoom_player=player;
        weapon_multi_zoom_kit=kit;
    }
    return true;
}

static WeaponMultiZoomMemoryEntry* WeaponMultiZoomMemoryFind(void* weapon,bool create) {
    if(!weapon)return 0;
    const u32 id=field<u32>(weapon,0x10);
    for(u32 i=0;i<8;++i) {
        WeaponMultiZoomMemoryEntry& entry=weapon_multi_zoom_memory[i];
        if(entry.used&&entry.weapon==weapon&&entry.weaponId==id)return &entry;
    }
    if(!create)return 0;
    u32 selected=8;
    for(u32 i=0;i<8;++i)if(!weapon_multi_zoom_memory[i].used){selected=i;break;}
    if(selected==8){selected=weapon_multi_zoom_memoryNext;weapon_multi_zoom_memoryNext=(selected+1)&7;}
    WeaponMultiZoomMemoryEntry& entry=weapon_multi_zoom_memory[selected];
    entry=WeaponMultiZoomMemoryEntry();
    entry.weapon=weapon;entry.weaponId=id;entry.used=true;
    return &entry;
}

static bool WeaponMultiZoomSetLevel(void* weapon,void* z,u32 target) {
    if(!weapon||!z||!target)return false;
    const u32 before=field<u32>(z,0xc);
    if(before==target)return false;
    engine<SetZoomMethod>(0x606c20)((u8*)z-0x10,target,false);
    const u32 after=field<u32>(z,0xc);
    if(after!=before) {
        void* animation=field<void*>(weapon,0x190);
        if(animation)method<VoidMethod>(animation,0x88)(animation);
    }
    return after==target;
}

// Used by reconcile for a mode-1 fresh entry: a remembered main level may be
// the direct hip->ADS target, so AdsFovTiming and lens coupling see 0->r.
static u32 WeaponMultiZoomEntryLevel(void* z,void* weapon) {
    if(!z||!weapon||!WeaponMultiZoomActive())return 1;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    void* held=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,held,zoom,false)||held!=weapon||zoom!=z)return 1;
    if(WeaponMultiZoomCurrentSide(weapon)||!WeaponMultiZoomMemorySync(actor,player))return 1;
    const u32 count=zoom_level_count(z);
    if(count<3)return 1;
    WeaponMultiZoomMemoryEntry* entry=WeaponMultiZoomMemoryFind(weapon,false);
    if(entry&&entry->mainLevel>0&&entry->mainLevel<count)return entry->mainLevel;
    return 1;
}

// Mode 0 (stock click-to-toggle): a physical right-click from hip enters ADS
// directly at the remembered main level when it has several ADS levels. This
// keeps one hip->ADS FOV transition (a native entry to level 1 followed by a
// post-update setter would produce two). Single-level/side/absent memory keeps
// the native event path. Admission mirrors reconcile's entry guards.
static bool WeaponMultiZoomHipEntry(void* z) {
    if(!z||!WeaponMultiZoomActive()||RuntimeConfig.aimMode!=0||field<u32>(z,0xc))return false;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,false)||zoom!=z)return false;
    if(WeaponMultiZoomCurrentSide(weapon)||!WeaponMultiZoomMemorySync(actor,player))return false;
    const u32 count=zoom_level_count(z);
    if(count<3)return false;
    WeaponMultiZoomMemoryEntry* entry=WeaponMultiZoomMemoryFind(weapon,false);
    if(!entry||entry->mainLevel<=1||entry->mainLevel>=count)return false;
    if(SlideBlocksZoom((u8*)z-0x10))return false;
    if(bolt_template(z)) {
        void* ac=field<void*>(weapon,0x1a4);void* context=ac?field<void*>(ac,4):0;
        if(field<u8>(z,0x1c)||field<u8>(z,0x15)||bolt_playing(ac))return false;
        if(context&&((field<u32>(context,8)&4u)||playing_message(context,4)))return false;
        void* ammo=field<void*>(weapon,0x194);
        if(ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5420)&&field<u32>(ammo,0x3c)==1)return false;
    }
    void* ammo=field<void*>(weapon,0x194);
    if(ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5420)&&field<u32>(ammo,0x3c)==2)return false;
    if(ReloadReentrySession(actor,weapon))return false;
    void* animation1p=field<void*>(weapon,0x1a4);
    void* context=animation1p?field<void*>(animation1p,4):0;
    if(context&&playing_reload(context))return false;
    if(!method<BoolMethod>(z,0xac)(z))return false;
    if(FireAimReconcileBusy(weapon,z))return false;
    void* wiface=(u8*)weapon+0x170;
    if(method<BoolMethod>(wiface,0x2c)(wiface))return false;
    if(!WeaponMultiZoomSetLevel(weapon,zoom,entry->mainLevel))return false;
    entry->mainLevel=field<u32>(z,0xc);
    return true;
}

static bool WeaponMultiZoomStepCurrent(int direction) {
    if(!WeaponMultiZoomActive())return false;
    // FB-03: never step the main level while a temporary side-aim main level
    // is saved (entry, side stay, or return-restore pending).
    if(DefaultSideTemporaryMainActive())return false;
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,true)||!zoom)return false;
    if(WeaponMultiZoomCurrentSide(weapon))return false;
    const u32 count=zoom_level_count(zoom),current=field<u32>(zoom,0xc);
    const u32 target=bf2oe_weapon_zoom::target_level(current,count,direction);
    if(!target||target==current)return false;
    if(!WeaponMultiZoomSetLevel(weapon,zoom,target))return false;
    if(WeaponMultiZoomMemorySync(actor,player))
        if(WeaponMultiZoomMemoryEntry* entry=WeaponMultiZoomMemoryFind(weapon,true))
            entry->mainLevel=field<u32>(zoom,0xc);
    return true;
}

struct WeaponMultiZoomPending { int direction;void* weapon;void* zoom; };
static WeaponMultiZoomPending weapon_multi_zoom_pending={0,0,0};
struct WeaponMultiZoomTrack {
    void* actor;void* weapon;void* zoom;u32 level,side;bool known;
};
static WeaponMultiZoomTrack weapon_multi_zoom_track={0,0,0,0,0,false};

// Observe native ADS entry/exit, side changes and queued wheel steps after each
// HoldUpdate. Another actor's zoom component is ignored without touching the
// local tracker. The tracker also covers entries N-03a does not own directly
// (reload reentry, bolt fallback): it promotes level 1 to the remembered main
// level once, which is the documented two-step fallback.
static void WeaponMultiZoomPostUpdate(void* z) {
    if(!z||!WeaponMultiZoomActive()) {
        weapon_multi_zoom_pending.direction=0;
        if(weapon_multi_zoom_track.known)WeaponMultiZoomMemoryClear();
        weapon_multi_zoom_track.known=false;
        return;
    }
    void* actor=LensLocalActor();void* player=LocalInfantryAccess::currentLocalPlayer();
    void* localWeapon=actor?inspect_weapon(actor):0;
    if(!actor||!localWeapon) {
        weapon_multi_zoom_pending.direction=0;
        weapon_multi_zoom_track.known=false;
        WeaponMultiZoomMemorySync(0,0);
        return;
    }
    if(field<void*>(localWeapon,0x18c)!=z)return; // another (non-local) zoom update
    void* weapon=0;void* zoom=0;
    if(!LensSelectedContext(actor,player,weapon,zoom,false)||zoom!=z) {
        weapon_multi_zoom_pending.direction=0;
        weapon_multi_zoom_track.known=false;
        WeaponMultiZoomMemorySync(actor,player);
        return;
    }
    if(!WeaponMultiZoomMemorySync(actor,player)) {
        weapon_multi_zoom_pending.direction=0;
        weapon_multi_zoom_track.known=false;
        return;
    }
    const bool blocked=SlideBlocksZoom((u8*)z-0x10)||VaultBlocksAim(z)||EquipmentAdsSwitchBlocks(z);
    if(weapon_multi_zoom_pending.direction) {
        const int direction=weapon_multi_zoom_pending.direction;
        const bool target=weapon_multi_zoom_pending.zoom==z&&weapon_multi_zoom_pending.weapon==weapon;
        weapon_multi_zoom_pending.direction=0;
        if(target&&!blocked)WeaponMultiZoomStepCurrent(direction);
    }
    const u32 count=zoom_level_count(zoom);
    const u32 level=field<u32>(zoom,0xc);
    const bool side=WeaponMultiZoomCurrentSide(weapon);
    WeaponMultiZoomMemoryEntry* entry=WeaponMultiZoomMemoryFind(weapon,true);
    u32 savedSideMain=0;
    const bool temporarySideMain=DefaultSideSavedMainLevel(weapon,savedSideMain)&&savedSideMain>0&&savedSideMain<count;
    auto& t=weapon_multi_zoom_track;
    const bool same=t.known&&t.actor==actor&&t.weapon==weapon&&t.zoom==zoom;
    if(!same) {
        t.actor=actor;t.weapon=weapon;t.zoom=zoom;t.level=level;t.side=side?1u:0u;t.known=true;
        const u32 preferredMain=temporarySideMain?savedSideMain:(entry?entry->mainLevel:0);
        if(!temporarySideMain&&level&&count>=3&&!side&&entry&&preferredMain>1&&preferredMain<count)
            WeaponMultiZoomSetLevel(weapon,zoom,preferredMain);
        t.level=field<u32>(zoom,0xc);
        if(entry&&!side&&t.level&&t.level<count)entry->mainLevel=t.level;
        if(temporarySideMain&&entry)entry->mainLevel=savedSideMain;
        return;
    }
    if((side?1u:0u)!=t.side) {
        if(entry&&t.level&&t.level<count) {
            if(t.side)entry->sideLevel=t.level;else entry->mainLevel=t.level;
        }
        t.side=side?1u:0u;
        if(temporarySideMain&&entry)entry->mainLevel=savedSideMain;
        t.level=level;
        return;
    }
    if(!t.level&&level) {
        if(side) {
            if(entry&&level<count)entry->sideLevel=level;
        } else if(entry&&count>=3) {
            const u32 remembered=temporarySideMain?savedSideMain:entry->mainLevel;
            if(!temporarySideMain&&remembered>1&&remembered<count)WeaponMultiZoomSetLevel(weapon,zoom,remembered);
            else if(level<count)entry->mainLevel=level;
        } else if(entry&&level<count) {
            entry->mainLevel=level;
        }
    } else if(t.level&&!level) {
        if(entry&&t.level<count) {
            if(t.side)entry->sideLevel=t.level;else entry->mainLevel=t.level;
        }
    } else if(level&&level!=t.level) {
        if(entry&&level<count) {
            if(side)entry->sideLevel=level;else entry->mainLevel=level;
        }
    }
    t.level=field<u32>(zoom,0xc);
    if(temporarySideMain&&entry)entry->mainLevel=savedSideMain;
}

// R188S3 FB-05 / R188S4: raw DInput wheel travel. 0x6d86c4 enqueues each mouse
// event after custom-kit's resident hook has already zeroed events it captured,
// so this wrapper at the first enqueue call sees exactly the travel the engine
// will consume. It only observes; the native enqueue always runs once with
// the original arguments. msvc x86: ECX=queue, [ESP+4]=event, ret 4.
// The conditional 0x6d86c4 -> WeaponMultiZoomWheelEvent patch must be installed
// by assemble.py/payload.def; without it the travel stays zero (no step).
static int  weapon_multi_zoom_wheel_travel=0;
static u32  weapon_multi_zoom_wheel_last_ms=0;
static bool weapon_multi_zoom_wheel_swallow[2]={false,false};
static bool weapon_multi_zoom_wheel_stepped=false;
static u32  weapon_multi_zoom_wheel_step_ms=0;
extern "C" void __fastcall WeaponMultiZoomWheelEvent(void* queue,void*,void* event) {
    typedef void (__thiscall* Enqueue)(void*,void*);
    const u32 type=event?field<u32>(event,0):0xffffffffu;
    const int delta=event?field<int>(event,4):0;
    engine<Enqueue>(0x6ae4c0)(queue,event);
    if(type!=8u)return;
    if(!delta) {
        // The event was captured/zeroed by another input owner (custom-kit).
        weapon_multi_zoom_wheel_travel=0;
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
        return;
    }
    if(!WeaponMultiZoomActive()||!WeaponMultiZoomKeyDown()) {
        weapon_multi_zoom_wheel_travel=0;
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
        return;
    }
    const u32 now=clock_ms();
    const bool discard=RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;
    const unsigned wait=bf2oe_weapon_zoom::wheel_step_wait_ms(RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);
    if(discard) {
        // R188S4: discard-excess mode steps once and then drops every wheel
        // event for the configured cooldown. Drop BEFORE refreshing either
        // timestamp: a continuous stream must not extend the cooldown, and its
        // first event after the cooldown starts a fresh accumulation.
        if(weapon_multi_zoom_wheel_stepped&&
           bf2oe_weapon_zoom::wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)) {
            weapon_multi_zoom_wheel_travel=0;
            return;
        }
        if(weapon_multi_zoom_wheel_stepped) {
            weapon_multi_zoom_wheel_stepped=false;
            weapon_multi_zoom_wheel_step_ms=0;
        }
        // The 300 ms window only clears sub-threshold residual travel in this
        // mode, so a gap starts a new gesture even if the HUD never ran.
        if(bf2oe_weapon_zoom::wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms))
            weapon_multi_zoom_wheel_travel=0;
    } else {
        // Carry-excess mode never waits: the remainder is kept across steps and
        // partial travel is not expired by the gesture window.
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
    }
    weapon_multi_zoom_wheel_last_ms=now;
    const unsigned threshold=bf2oe_weapon_zoom::wheel_threshold(RuntimeConfig.WeaponMultiZoomWheelThreshold);
    weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_travel_accumulate(
        weapon_multi_zoom_wheel_travel,delta,threshold,discard);
}

// ABI-compatible replacement for the six native c_PINextItem/c_PIPrevItem
// tests in the HUD action handler. Returning false suppresses only the HUD
// wheel consumption; the input packet is not rewritten. Holding V always
// eats the wheel. A step is queued only when the native action for that
// direction is active, the player is in main-sight ADS, and the accumulated
// DInput travel reaches the configured threshold. R188S4: discard-excess mode
// clears the travel and starts the fixed cooldown when the HUD actually
// registers the step; carry-excess mode keeps the remainder and never arms
// the cooldown, so the next HUD call may step again.
extern "C" bool __fastcall WeaponMultiZoomHudAction(void* packet,void*,u32 action) {
    typedef bool (__thiscall* Test)(void*,u32);
    const bool raw=engine<Test>(0x4dc880)(packet,action);
    const int direction=bf2oe_weapon_zoom::wheel_direction(action);
    if(!direction)return raw;
    const u32 index=direction>0?0u:1u;
    bool& swallow=weapon_multi_zoom_wheel_swallow[index];
    if(!WeaponMultiZoomActive()) {
        weapon_multi_zoom_wheel_swallow[0]=false;
        weapon_multi_zoom_wheel_swallow[1]=false;
        weapon_multi_zoom_wheel_travel=0;
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
        return raw;
    }
    if(!WeaponMultiZoomKeyDown()) {
        if(!raw)swallow=false;
        weapon_multi_zoom_wheel_travel=0;
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
        return swallow?false:raw;
    }
    if(raw)swallow=true; else swallow=false;
    if(!weapon_multi_zoom_wheel_travel&&!weapon_multi_zoom_wheel_stepped)return false;
    const u32 now=clock_ms();
    void* actor=LensLocalActor();
    void* weapon=actor?inspect_weapon(actor):0;
    void* zoom=weapon?field<void*>(weapon,0x18c):0;
    if(!zoom||!field<u32>(zoom,0xc)||WeaponMultiZoomCurrentSide(weapon)) {
        weapon_multi_zoom_wheel_travel=0;
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
        return false;
    }
    const bool discard=RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;
    const unsigned wait=bf2oe_weapon_zoom::wheel_step_wait_ms(RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);
    if(discard) {
        if(weapon_multi_zoom_wheel_stepped&&
           !bf2oe_weapon_zoom::wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)) {
            weapon_multi_zoom_wheel_stepped=false;
            weapon_multi_zoom_wheel_step_ms=0;
        }
        if(!weapon_multi_zoom_wheel_stepped&&
           bf2oe_weapon_zoom::wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms))
            weapon_multi_zoom_wheel_travel=0;
    } else {
        weapon_multi_zoom_wheel_stepped=false;
        weapon_multi_zoom_wheel_step_ms=0;
    }
    if(weapon_multi_zoom_wheel_stepped) {
        weapon_multi_zoom_wheel_travel=0;
        return false;
    }
    if(!weapon_multi_zoom_wheel_travel) return false;
    const unsigned threshold=bf2oe_weapon_zoom::wheel_threshold(RuntimeConfig.WeaponMultiZoomWheelThreshold);
    if(raw&&bf2oe_weapon_zoom::wheel_ready(weapon_multi_zoom_wheel_travel,threshold,direction)) {
        if(weapon_multi_zoom_pending.direction==0) {
            weapon_multi_zoom_pending.direction=direction;
            weapon_multi_zoom_pending.weapon=weapon;
            weapon_multi_zoom_pending.zoom=zoom;
            weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_step_consume(
                weapon_multi_zoom_wheel_travel,threshold,discard);
            if(discard) {
                weapon_multi_zoom_wheel_stepped=true;
                weapon_multi_zoom_wheel_step_ms=now;
            }
        }
    }
    return false;
}
