#pragma once
#include "SightSwitchPolicy.h"
static bool McxEntryBundle(void*,void*);
static bool EquipmentReloadBlockedFor(void*,void*);
// v3.9.7 native-only candidate. The native SwitchMessageTrigger starts its
// bundle at priority 10000; AnimationContext::play (>9000) clears ALL instances.
// A zoom level != 0 is therefore not proof that ADS entry has finished.
// Keep one target-mode intent, WITHOUT changing bit16 or the root entry slot
// until the current entry/transition has naturally finished. No BAF edits,
// priority overrides, retained instance pointers or synthetic Fire are used.
struct AimModeDeferredState { u32 pending,target,started,limitMs,waitingFire; };
static AimModeDeferredState aim_mode_deferred;
static void aim_mode_cancel_deferred() { aim_mode_deferred.pending=0; }
// -1: unsupported/inconsistent list; 0: ready; 1: animation not settled.
static int aim_mode_entry_barrier(u32* configuredWaitMs=nullptr,SightSwitch::Layers* layers=nullptr) {
    AimModeSwitchState& s=aim_mode_switch_state;
    void* ctx=s.context;
    if(!ctx || !s.root || !s.trigger)return -1;
    u32 nowMask=field<u32>(ctx,8),oldMask=field<u32>(ctx,0xc);
    // Also cover the gap before the renderer creates the entry instance.
    bool waiting=!(nowMask&4) || ((nowMask^oldMask)&4)!=0;
    void* head=field<void*>(ctx,0x60);u32 count=field<u32>(ctx,0x64);
    if(!head || count>256)return -1;
    void* node=field<void*>(head,0);
    for(u32 i=0;i<count;i++) {
        if(!node || node==head)return -1;
        void* inst=field<void*>(node,8);node=field<void*>(node,0);
        if(!inst)return -1;
        void* tr=field<void*>(inst,0xc);void* b=field<void*>(inst,8);
        if(layers)layers->read(inst,tr,b);
        bool entry=tr==s.root && (b==s.enterNormal || b==s.enterSide || McxEntryBundle(ctx,b));
        bool transition=tr==s.trigger && (b==s.transition||b==s.authored.authored.nativeTransition);
        if(!entry && !transition)continue;
        if(!b || field<u8>(b,0x29) || field<u8>(b,0x2b))return -1;
        float len=field<float>(b,0x1c),t=field<float>(inst,0x10);
        float rate=field<float>(inst,0x38);
        const bool retimed=(WeaponActionFadeState(inst).mask&WeaponActionRetimed)!=0;
        const float rateLimit=retimed?WeaponActionPlaybackRateLimit:100.0f;
        // Comparisons reject NaN as well. Zero rate remains waiting (paused).
        if(!(len>0 && len<=30 && t>=-1 && t<=len+1 && rate>=-rateLimit && rate<=rateLimit))return -1;
        if(t>=0 && t<=len){
            waiting=true; // include initial zero-weight instances
            if(configuredWaitMs&&retimed&&rate){
                const float ms=len/(rate<0?-rate:rate)*1000;
                if(ms>0&&ms<=60001&&ms>*configuredWaitMs)*configuredWaitMs=(u32)(int)(ms+.999f);
            }
        }
    }
    if(node!=head)return -1;
    return waiting?1:0;
}
static bool aim_mode_deferred_conflict(void* packet,const SightSwitch::Layers* layers=nullptr,bool allowFire=false) {
    const u32 actions[]={8,9,12,13,32,37};
    for(u32 i=0;i<sizeof(actions)/sizeof(actions[0]);i++) {
        u32 a=actions[i],bits=field<u32>(packet,0x100+(a/32)*4);
        if(allowFire&&a==8)continue;
        if((bits&(1u<<(a%32))) && field<float>(packet,a*4)>0.5f)return true;
    }
    void* ctx=aim_mode_switch_state.context;
    if(field<u8>(ctx,0x59) || field<u8>(ctx,0x5a) || field<u8>(ctx,0x5b))return true;
    // Do not insert a delayed clear-all over a shot/reload already playing.
    return layers?layers->reload:playing_message(ctx,1)||playing_reload(ctx);
}
// Called only AFTER the HUD-compatible admission and action14 consumption.
// A second press toggles the requested target back (cancels), not a FIFO.
static bool aim_mode_deferred_ready(void* packet,bool edge) {
    AimModeDeferredState& d=aim_mode_deferred;
    u32 current=(field<u32>(aim_mode_switch_state.context,8)&16)?1:0;
    bool alreadyPending=d.pending!=0;
    if(edge) {
        if(d.pending)d.target^=1;
        else {d.pending=1;d.waitingFire=0;d.target=current^1;d.started=clock_ms();d.limitMs=2000;}
    }
    if(!d.pending)return false;
    if(d.target==current) {aim_mode_cancel_deferred();return false;}
    if(d.waitingFire){
        const auto& aim=aim_mode_switch_state;
        void* ammo=reload_ammo(aim.weapon);
        // An ammo transaction can begin before a visible message layer, or
        // own a segmented/random child. Never replay a previous shot's intent.
        if(!ammo||field<u32>(ammo,0x3c)>=2||EquipmentReloadBlockedFor(aim.actor,aim.weapon)){
            aim_mode_cancel_deferred();return false;
        }
    }
    u32 configuredWaitMs=0;
    SightSwitch::Layers layers={};
    int barrier=aim_mode_entry_barrier(&configuredWaitMs,&layers);
    // Keep the original stale-intent margin after a verified custom duration.
    if(configuredWaitMs+2000>d.limitMs)d.limitMs=configuredWaitMs+2000;
    if(barrier<0 || clock_ms()-d.started>d.limitMs) {
        aim_mode_cancel_deferred();return false;
    }
    // Only defer the dedicated switch. Never hold a fire packet, change
    // the zoom level or restart the action. Reuse the bounded intent slot.
    const bool waitFire=layers.shot&&!layers.reload;
    if((alreadyPending||barrier||waitFire)&&aim_mode_deferred_conflict(packet,&layers,waitFire||d.waitingFire)) {
        aim_mode_cancel_deferred();return false;
    }
    if(waitFire){
        if(!d.waitingFire)SightSwitch::observe(aim_mode_switch_state.context,16,0,
            SightSwitch::Decision::WaitFire,aim_mode_switch_state.trigger,aim_mode_switch_state.transition,layers.shot);
        d.waitingFire=1;return false;
    }
    if(barrier)return false;
    aim_mode_cancel_deferred();return true;
}
