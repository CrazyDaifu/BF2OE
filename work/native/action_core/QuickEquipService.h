#pragma once
// One local quick-action ticket; borrowed delay restored by the existing owner.
struct QuickEquipTicket { void *actor,*weapon; u32 slot,actionSlot,started,delayUsed,animationUsed,returning,originalDelay,originalDeadline; };
static QuickEquipTicket quick_equip;
static void begin_quick_equip(void* actor,void* weapon,u32 slot,bool returning=false,u32 actionSlot=0) {
    ActionBareClear(quick_equip_owner);
    quick_equip.actor=0;
    u32 source=actionSlot?actionSlot:slot;
    if(!quick_rhythm_enabled(source) || !actor || !weapon) return;
    if(!ActionBareCapture(quick_equip_owner,actor,weapon))return;
    quick_equip.weapon=weapon;quick_equip.slot=slot;quick_equip.actionSlot=source;quick_equip.started=clock_ms();
    quick_equip.delayUsed=quick_equip.animationUsed=0;quick_equip.returning=returning;quick_equip.actor=actor;
}
static bool quick_equip_valid() {
    if(!ActionBareLive(quick_equip_owner,quick_equip.actor,quick_equip.weapon)){quick_equip.actor=0;ActionBareClear(quick_equip_owner);return false;}
    if(!quick_rhythm_enabled(quick_equip.actionSlot) || !quick_equip.actor || quick_equip.actor!=local_actor() || clock_ms()-quick_equip.started>5000) return false;
    typedef void* (__thiscall* Slot)(void*,u32);
    return engine<Slot>(0x5a9570)(quick_equip.actor,quick_equip.slot)==quick_equip.weapon;
}
extern "C" u32 __cdecl QuickEquipDelay(void* iface,void* objectTemplate,u32 now) {
    // Re-showing the next grenade creates a second deploy/use deadline after
    // actual release. Scale only this local quick action's own recovery delay.
    if(grenade_recovery_delay(iface))return scaled_delay(field<u32>(objectTemplate,0x250),quick_recover_rate(4));
    if(quick_equip_valid() && !quick_equip.delayUsed && (u8*)quick_equip.weapon+0x170==iface) {
        quick_equip.delayUsed=1;
        quick_equip.originalDelay=field<u32>(objectTemplate,0x250);
        quick_equip.originalDeadline=now+quick_equip.originalDelay;
        if(!quick_equip.returning && quick_equip.actionSlot==4 && !quick_draw_rate(4) &&
           grenade_for(quick_equip.actor)==quick_equip.weapon) {
            // A zero-draw shortcut must not stand idle through useDelay merely
            // because startup was already consumed by another native path.
            quick_equip.originalDelay=0;quick_equip.originalDeadline=now;
            return 0;
        }
        // Keep the real deadline until the matching visual transition is handled.
        // A missing/nonstandard animation path must not cause an invisible attack.
    }
    return field<u32>(objectTemplate,0x250);
}
extern "C" __declspec(naked) void QuickEquipDelayHook() {
    __asm {
        push ecx
        push edx
        push eax
        push eax
        push ecx
        push esi
        call QuickEquipDelay
        add esp,12
        add eax,[esp]
        lea esp,[esp+4]
        pop edx
        pop ecx
        ret
    }
}
static bool quick_context(void* context) {
    if(!quick_equip_valid() || quick_equip.animationUsed || !quick_equip.delayUsed) return false;
    typedef void* (__thiscall* Current)(void*,u32);
    void* control=(u8*)quick_equip.actor+0x154;
    if(method<Current>(control,0x74)(control,0)!=quick_equip.weapon || !field<u8>(quick_equip.weapon,0x1cc)) return false;
    // Inventory entries need not all be GenericFireArm in a custom mod.
    typedef void* (__thiscall* Query)(void*,u32);
    void* iface=method<Query>(quick_equip.weapon,0xc)(quick_equip.weapon,*engine<u32*>(0x91c3dc));
    if(iface!=(u8*)quick_equip.weapon+0x170) return false;
    void* animation=field<void*>(quick_equip.weapon,0x1a4);
    return animation && field<void*>(animation,4)==context;
}
static u32 scaled_delay(u32 delay,u32 rate) {
    return rate ? (delay/rate)*100+((delay%rate)*100+rate-1)/rate : 0;
}
static u32 equip_rate() {
    return quick_equip.returning?quick_return_rate(quick_equip.actionSlot):quick_draw_rate(quick_equip.actionSlot);
}
static void complete_quick_visual() {
    u32* deadline=(u32*)((u8*)quick_equip.weapon+0x1d0);
    if(*deadline==quick_equip.originalDeadline) {
        u32 delay=quick_equip.originalDelay;
        u32 shortened=scaled_delay(delay,equip_rate());
        *deadline=quick_equip.originalDeadline-delay+shortened;
    }
    quick_equip.animationUsed=1;
}
extern "C" void __cdecl QuickStartup(void* context) {
    // ThrownFireComp re-shows the weapon after throwing. In the observed native
    // path this resets startup, rather than creating a MessageTrigger instance.
    if(grenade_recovery_startup(context)) {
        // Re-showing the next grenade must not restart its startup pose when
        // this post-launch recovery is skipped. Same native flag as initial draw.
        if(!quick_recover_rate(4))*((u8*)context+0x59)=0;
        return;
    }
    if(equip_rate()!=0 || !quick_context(context)) return;
    if(field<u8>(context,0x59)) {
        *((u8*)context+0x59)=0;complete_quick_visual();
    }
}
extern "C" void __fastcall QuickStartupPlay(void* trigger,void*,void* context) {
    if(EquipmentStartup(context))return;
    typedef void (__thiscall* Trigger)(void*,void*);
    bool recovery=grenade_recovery_startup(context);
    bool match=recovery || (equip_rate()!=0 && quick_context(context));
    void* old[256];u32 count=0;
    void* head=match?field<void*>(context,0x60):0;
    if(match && head && field<u32>(context,0x64)<=256) {
        void* node=field<void*>(head,0);
        while(node && node!=head && count<256) {old[count++]=field<void*>(node,8);node=field<void*>(node,0);}
        if(node!=head)match=false;
    } else match=false;
    method<Trigger>(trigger,0x48)(trigger,context);
    if(!match || !(recovery?grenade_recovery_startup(context):quick_context(context)) || field<void*>(context,0x60)!=head || field<u32>(context,0x64)>256) return;
    u32 percent=recovery?quick_recover_rate(4):equip_rate();
    if(!percent && !recovery)return;
    if(recovery)begin_recovery_instances(context);
    void* node=field<void*>(head,0);bool changed=false;
    for(u32 n=0;node && node!=head && n<256;n++,node=field<void*>(node,0)) {
        void* instance=field<void*>(node,8);
        if(!instance)continue;
        bool existing=false;
        for(u32 i=0;i<count;i++)if(old[i]==instance){existing=true;break;}
        // Include nested startup children, but never a pre-existing fire/reload instance.
        if(existing)continue;
        if(recovery) {
            void* bundle=field<void*>(instance,8);
            if(!bundle || field<u8>(bundle,0x29) || field<u8>(bundle,0x2b))continue;
            float length=field<float>(bundle,0x1c);
            if(!(length>0 && length<=60))continue;
        }
        float rate=field<float>(instance,0x38);
        if(rate>0.0f && rate<=16.0f) {
            if(recovery)remember_recovery_instance(instance);
            else *((float*)((u8*)instance+0x38))=rate*((float)percent/100.0f);
            changed=true;
        }
    }
    if(changed && !recovery)complete_quick_visual();
}
extern "C" __declspec(naked) void QuickStartupPlayHook() {
    __asm {
        mov ecx,ebx
        jmp QuickStartupPlay
    }
}
extern "C" __declspec(naked) void QuickStartupHook() {
    __asm {
        pushfd
        pushad
        push esi
        call QuickStartup
        add esp,4
        popad
        popfd
        cmp byte ptr [esi+59h],0
        je no_startup
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+3f7436h]
        xchg eax,[esp]
        ret
    no_startup:
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+3f7474h]
        xchg eax,[esp]
        ret
    }
}

// Recovery starts only after the native projectile/strike routine returns.
// State 4 alone is too early for ThrownFireComp.
