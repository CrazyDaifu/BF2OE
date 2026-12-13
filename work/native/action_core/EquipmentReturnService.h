#pragma once
// Native acceptance, explicit selection cancellation and single local owner unchanged.
extern "C" void __cdecl ReturnInput(void* ring,void* packet) {
    if(!return_action.actor) return;
    void* actor=packet?local_actor():0;
    void* target=0;
    if(!actor || actor!=return_action.actor || !ring || field<u32>(ring,0x38) ||
       other_selection(packet,return_action.targetSlot+13) ||
       clock_ms()-return_action.started>(return_action.launched?30000u:5000u) ||
       !return_action_live(actor,target)) {clear_return_action();return;}
    if(return_action.targetSlot==1 && (melee_strike.actor==actor || (melee_actor==actor&&(melee_pending||melee_buffered||melee_repeat_press))))return;
    if(!return_action.launched) return;
    if(target) {
        // Wait through launch, cooldown and native busy state; do not interrupt the strike.
        if(quick_rhythm_enabled(return_action.targetSlot) && quick_attack_playing(target,return_action.targetSlot))return;
        if(field<u32>(return_action.fire,0x120)!=0 || (field<u8>(target,0x1cc) && engine<BusyMethod>(0x5e0510)(target,0,false))) return;
    }
    // An exhausted grenade can disappear after launch. Never dereference its old pointer.
    void* origin=return_action.origin;
    if(return_origin_live(return_action.owner,actor,return_action.originSlot)) {
        clear_return_guard();
        return_guard.owner=return_action.owner;
        return_action.owner={};
        return_guard.actor=actor;return_guard.origin=origin;return_guard.originSlot=return_action.originSlot;
        return_guard.targetSlot=return_action.targetSlot;return_guard.started=clock_ms();
        if(return_action.targetSlot==1) {
            ++MeleeChainP1Debug.returns;
            melee_return_actor=actor;melee_return_origin=origin;
            melee_return_slot=return_action.originSlot;melee_return_started=clock_ms();
        }
        begin_quick_equip(actor,origin,return_action.originSlot,true,return_action.targetSlot);
        u32 action=return_action.originSlot+13;
        *((u32*)((u8*)packet+0x100))|=1u<<action;
        *((float*)packet+action)=1.0f;
    }
    clear_return_action();
}

