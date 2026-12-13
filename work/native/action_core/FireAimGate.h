// B420 5E3B87 only: retain the native event dispatcher and every other busy gate.
struct FireAimGateNative {u32 calls,bypassed,nativeBusy,returnedBusy,weapon,fire,event,action,ammoState,clock,localWeapon,flags;};
extern "C" FireAimGateNative FireAimGateSnapshot={0};
static bool FireAimCanPass(void* fire,void* w,u32 event,u32 action) {
    if(!have_input||!(raw_aim||aim_held)||
       event!=7||action!=31||!fire||!w||!field<u8>(w,0x1cc))return false;
    void* actor=local_actor();
    if(!actor||inspect_weapon(actor)!=w||field<void*>(w,0x184)!=fire)return false;
    void* a=reload_ammo(w);void* z=field<void*>(w,0x18c);
    if(!a||field<u32>(a,0x3c)>1||!z||field<void*>(z,-4)!=w)return false;
    void* temp=field<void*>(z,0x20);
    return temp&&field<u32>(temp,8)==31&&field<u32>(temp,0x1c)-field<u32>(temp,0x18)==8;
}
static bool __fastcall FireAimBusyPolicy(void* fire,void*,void* w,u32 event,u32 action) {
    typedef bool (__thiscall* Busy)(void*);
    bool busy=(*(Busy**)(fire))[0x6c/4](fire);
    bool bypass=busy&&FireAimCanPass(fire,w,event,action);
    void* actor=local_actor();void* a=reload_ammo(w);
    FireAimGateSnapshot.nativeBusy=busy;FireAimGateSnapshot.returnedBusy=busy&&!bypass;
    FireAimGateSnapshot.weapon=(u32)w;FireAimGateSnapshot.fire=(u32)fire;
    FireAimGateSnapshot.event=event;FireAimGateSnapshot.action=action;
    FireAimGateSnapshot.ammoState=a?field<u32>(a,0x3c):0xffffffff;
    FireAimGateSnapshot.clock=clock_ms();FireAimGateSnapshot.localWeapon=(u32)(actor?inspect_weapon(actor):0);
    FireAimGateSnapshot.flags=(RuntimeConfig.fireAdsEnabled?1:0)|(raw_aim?2:0)|(have_input?4:0);
    if(bypass)++FireAimGateSnapshot.bypassed;
    ++FireAimGateSnapshot.calls;
    return busy&&!bypass;
}
#ifndef FIRE_AIM_MOCK
extern "C" __declspec(naked) void FireAimBusyHook() {
    __asm {
        push ebx
        push dword ptr [ebp+8]
        push esi
        call FireAimBusyPolicy
        ret
    }
}
#endif

// Hybrid/Hold reconciliation has a separate GenericFireArm busy query from event7.
// Preserve every non-fire branch of original 5E0510; never bypass reload/equip.
static bool FireAimReconcileBusy(void* weapon,void* zoom){
 if(!engine<BusyMethod>(0x5e0510)(weapon,zoom,false))return false;
 void* fire=field<void*>(weapon,0x184);
 if(!FireAimCanPass(fire,weapon,7,31))return true;
 typedef u32 (__cdecl *Tick)();
 if(field<u32>(weapon,0x1d0)>engine<Tick>(0x4c4420)())return true;
 void* ammo=field<void*>(weapon,0x194);
 if(ammo&&ammo!=zoom&&method<BoolMethod>(ammo,0x6c)(ammo))return true;
 void* animation=field<void*>(weapon,0x1a4);
 if(animation&&animation!=zoom&&method<BoolMethod>(animation,0x6c)(animation))return true;
 return false;
}
