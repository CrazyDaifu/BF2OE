#pragma once
// Isolated P1: native hit/cooldown remain authoritative; one pending tap only.
// Included after the original quick-melee state declarations.
static const u32 MeleeP1TapMs=180, MeleeP1BufferMs=1500, MeleeP1LinkMs=120;
static u32 melee_ready_at,melee_ready_wait,melee_keep_knife;
static void* melee_p1_ring;
static bool MeleeP1Alive(void* actor);
struct MeleeP1Telemetry {
    u32 magic,version,bytes,frames,phase,presses,queued,expired;
    u32 issued,chained,keptKnife,cancelled,returns;
    u32 actor,weapon,origin,fireState,buffered,lastIssue,lastReason;
};
extern "C" MeleeP1Telemetry MeleeChainP1Debug={0x31434d51,1,sizeof(MeleeP1Telemetry)};
static void MeleeP1Cancel(void* actor,u32 reason) {
    melee_pending=0;melee_strike.actor=0;melee_return_actor=0;
    clear_melee_buffer();melee_ready_wait=melee_keep_knife=0;
    if(return_action.actor==actor&&return_action.targetSlot==1)clear_return_action();
    if(return_guard.actor==actor&&return_guard.targetSlot==1)clear_return_guard();
    if(quick_equip.actor==actor&&quick_equip.actionSlot==1)clear_quick_equip();
    if(quick_attack.actor==actor&&quick_attack.slot==1)clear_quick_attack();
    ++MeleeChainP1Debug.cancelled;MeleeChainP1Debug.lastReason=reason;
}
static void MeleeP1Observe(void* actor) {
    ++MeleeChainP1Debug.frames;MeleeChainP1Debug.actor=(u32)actor;
    MeleeChainP1Debug.weapon=(u32)melee_target;MeleeChainP1Debug.origin=(u32)melee_origin;
    MeleeChainP1Debug.buffered=melee_buffered;
    MeleeChainP1Debug.phase=melee_pending?melee_pending:melee_strike.actor?3:melee_return_actor?4:0;
}
