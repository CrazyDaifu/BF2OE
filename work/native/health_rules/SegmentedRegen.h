#pragma once
#include "../action_core/NativeIdentityCell.h"
// BF2 1.50 four-segment passive health regeneration.
// P1 gameplay-accepted semantics; formal runtime reads delay/fill from CV76.
namespace HealthRules {
static const u32 kExternalHealGraceMs=400;
static const float kEpsilon=0.0005f;

struct RegenState {
    void* armor;
    float cap;
    float lastHp;
    float lastMaxHp;
    u32 lastDamageTick;
    u32 lastExternalHealTick;
    u32 lastState;
    u32 active;
    u32 damageSerial;
};
static RegenState g_states[256]={};

struct HealthRegenDebug {
    u32 magic,version;
    volatile u32 tracked,damageCommits,effectiveExternalHeals,passiveWrites,destroys;
};
}
extern "C" volatile HealthRules::HealthRegenDebug HealthRegenDebugData={0x31524748,1,0,0,0,0,0};

namespace HealthRules {
static u32 mode(){u32 m=RuntimeConfig.healthRegenMode;return m<=2?m:0;}
static bool enabled(){return mode()!=0;}
static bool is_soldier(void* armor){
    if(!armor)return false;
    void* owner=field<void*>(armor,0x0c);if(!owner)return false;
    void* templ=field<void*>(owner,0x14);if(!templ)return false;
    void* vt=field<void*>(templ,0);if(!vt||!field<void*>(vt,0x10))return false;
    typedef u32 (__thiscall* TypeFn)(void*);
    return method<TypeFn>(templ,0x10)(templ)==*engine<u32*>(0x91c240);
}
static float current_hp(void* armor){return field<float>(armor,0x10);}
static float max_hp(void* armor){
    void* templ=armor?field<void*>(armor,8):0;
    return templ?field<float>(templ,0xc4):0.0f;
}
static u32 armor_state(void* armor){
    typedef u32 (__thiscall* StateFn)(void*);
    return engine<StateFn>(0x685730)(armor);
}
static float clampf(float v,float lo,float hi){return v<lo?lo:(v>hi?hi:v);}
static float next_cap(float hp,float maxHp){
    if(maxHp<=0.0f||hp<=0.0f)return 0.0f;
    if(hp>=maxHp-kEpsilon)return maxHp;
    float q=maxHp*0.25f;
    if(q<=0.0f)return maxHp;
    if(hp<q-kEpsilon)return q;
    if(hp<2.0f*q-kEpsilon)return 2.0f*q;
    if(hp<3.0f*q-kEpsilon)return 3.0f*q;
    return maxHp;
}
static float cap_for_mode(u32 m,float hp,float maxHp){return m==2?maxHp:next_cap(hp,maxHp);}
static float regen_cap(float hp,float maxHp){return cap_for_mode(mode(),hp,maxHp);}
#include "LocalKillDelay.h"
static RegenState* find_state(void* armor,bool create){
    RegenState* empty=0;
    for(u32 i=0;i<256;i++){
        if(g_states[i].armor==armor)return &g_states[i];
        if(!g_states[i].armor&&!empty)empty=&g_states[i];
    }
    if(!create||!empty)return 0;
    empty->armor=armor;
    empty->cap=0.0f;
    empty->lastHp=current_hp(armor);
    empty->lastMaxHp=max_hp(armor);
    empty->lastDamageTick=0;
    empty->lastExternalHealTick=0;
    empty->lastState=armor_state(armor);
    empty->active=0;
    empty->damageSerial=0;
    ++HealthRegenDebugData.tracked;
    return empty;
}
static void clear_state(void* armor){
    for(u32 i=0;i<256;i++){
        RegenState* s=&g_states[i];if(s->armor!=armor)continue;
        s->damageSerial=0;revoke_local_delay(armor);
        volatile u8* p=(volatile u8*)s;
        for(u32 n=0;n<sizeof(RegenState);n++)p[n]=0;
        if(HealthRegenDebugData.tracked)--HealthRegenDebugData.tracked;
        return;
    }
}
static void reset_life_state(RegenState* s,u32 state,float hp,float maxHp){
    if(!s)return;
    s->cap=0.0f;s->lastHp=hp;s->lastMaxHp=maxHp;
    s->lastDamageTick=0;s->lastExternalHealTick=0;
    s->lastState=state;s->active=0;
    s->damageSerial=0;revoke_local_delay(s->armor);
}
static void note_damage(RegenState* s,void* armor,float oldHp,float newHp,u32 stateAfter){
    if(!s)return;
    float maxHp=max_hp(armor);
    s->damageSerial=0;revoke_local_delay(armor);
    s->lastHp=newHp;s->lastMaxHp=maxHp;s->lastState=stateAfter;
    s->lastExternalHealTick=0;
    if(stateAfter!=0||newHp<=0.0f||maxHp<=0.0f){
        s->cap=0.0f;s->lastDamageTick=clock_ms();s->active=0;return;
    }
    if(newHp<oldHp-kEpsilon){
        s->cap=regen_cap(newHp,maxHp);
        s->lastDamageTick=clock_ms();s->active=1;
        s->damageSerial=next_damage_serial();
        ++HealthRegenDebugData.damageCommits;
        refresh_local_delay(s,armor);
    }
}
static void note_external_heal(RegenState* s,void* armor,float oldHp,float newHp,u32 stateAfter){
    if(!s)return;
    float maxHp=max_hp(armor);
    if(stateAfter!=0||s->lastState!=0||oldHp<=0.0f){s->damageSerial=0;revoke_local_delay(armor);}
    s->lastHp=newHp;s->lastMaxHp=maxHp;s->lastState=stateAfter;
    if(stateAfter!=0||newHp<=oldHp+kEpsilon||newHp<=0.0f||maxHp<=0.0f)return;
    // Vanilla healing may promote an existing damage transaction, never create one.
    if(!s->active)return;
    float promoted=regen_cap(newHp,maxHp);
    if(promoted>s->cap)s->cap=promoted;
    s->lastExternalHealTick=clock_ms();
    if(newHp>=maxHp-kEpsilon){s->active=0;revoke_local_delay(armor);}
    ++HealthRegenDebugData.effectiveExternalHeals;
}
static void passive_service(RegenState* s,void* armor,float dt){
    if(!s||!s->active)return;
    u32 state=armor_state(armor);
    float hp=current_hp(armor),maxHp=max_hp(armor);
    if(state!=0||hp<=0.0f||maxHp<=0.0f){reset_life_state(s,state,hp,maxHp);return;}
    if(s->lastState!=0){reset_life_state(s,state,hp,maxHp);return;}
    if(maxHp!=s->lastMaxHp){s->lastMaxHp=maxHp;s->cap=regen_cap(hp,maxHp);s->lastHp=hp;}
    if(hp>=maxHp-kEpsilon){s->active=0;s->cap=maxHp;s->lastHp=hp;revoke_local_delay(armor);return;}
    if(s->cap<=hp+kEpsilon){s->lastHp=hp;return;}
    u32 now=clock_ms();
    u32 serial=s->damageSerial,epoch=g_delayEpoch;
    bool skip=local_delay_active(s,armor);
    // The optional live-owner getters may reenter damage/destruction. Never
    // use this outer call's old HP/dt after that transaction was invalidated.
    if(s->armor!=armor||s->damageSerial!=serial||g_delayEpoch!=epoch)return;
    if(!skip&&(u32)(now-s->lastDamageTick)<RuntimeConfig.healthRegenDelayMs){s->lastHp=hp;return;}
    if(s->lastExternalHealTick&&(u32)(now-s->lastExternalHealTick)<kExternalHealGraceMs){s->lastHp=hp;return;}
    if(dt<=0.0f){s->lastHp=hp;return;}
    if(dt>0.25f)dt=0.25f;
    u32 fillMs=RuntimeConfig.healthRegenSegmentMs;if(!fillMs)return;
    float q=maxHp*0.25f;
    float add=q*(dt*1000.0f/(float)fillMs);
    if(add<=0.0f){s->lastHp=hp;return;}
    float target=clampf(hp+add,0.0f,maxHp);
    if(target>s->cap)target=s->cap;
    if(target>hp+kEpsilon){
        typedef void (__thiscall* SetFn)(void*,float);
        engine<SetFn>(0x688c70)(armor,target);
        ++HealthRegenDebugData.passiveWrites;
        hp=current_hp(armor);
    }
    s->lastHp=hp;s->lastState=armor_state(armor);
}
} // namespace HealthRules

extern "C" void __fastcall HealthRegenUpdate(void* armor,void*,float dt){
    typedef void (__thiscall* F)(void*,float);
    engine<F>(0x688550)(armor,dt);
    if(!HealthRules::enabled()||!HealthRules::is_soldier(armor))return;
    HealthRules::RegenState* s=HealthRules::find_state(armor,true);if(!s)return;
    u32 state=HealthRules::armor_state(armor);
    float hp=HealthRules::current_hp(armor),maxHp=HealthRules::max_hp(armor);
    if(state!=0||s->lastState!=0){HealthRules::reset_life_state(s,state,hp,maxHp);return;}
    HealthRules::passive_service(s,armor,dt);
}
extern "C" void __fastcall HealthRegenDamage(void* armor,void*,float amount,void* context){
    bool soldier=HealthRules::enabled()&&HealthRules::is_soldier(armor);
    float oldHp=soldier?HealthRules::current_hp(armor):0.0f;
    bool observe=armor&&AirborneP0::active();
    float p0Before=observe?HealthRules::current_hp(armor):0.0f;
    typedef void (__thiscall* F)(void*,float,void*);
    engine<F>(0x689750)(armor,amount,context);
    if(observe)AirborneP0::damagePost(armor,amount,p0Before,HealthRules::current_hp(armor));
    if(!soldier)return;
    float newHp=HealthRules::current_hp(armor);u32 stateAfter=HealthRules::armor_state(armor);
    HealthRules::RegenState* s=HealthRules::find_state(armor,true);
    if(newHp<oldHp-HealthRules::kEpsilon)HealthRules::note_damage(s,armor,oldHp,newHp,stateAfter);
}
extern "C" void __fastcall HealthRegenHeal(void* armor,void*,float amount){
    bool soldier=HealthRules::enabled()&&HealthRules::is_soldier(armor);
    float oldHp=soldier?HealthRules::current_hp(armor):0.0f;
    typedef void (__thiscall* F)(void*,float);
    engine<F>(0x688ee0)(armor,amount);
    if(!soldier)return;
    float newHp=HealthRules::current_hp(armor);u32 stateAfter=HealthRules::armor_state(armor);
    HealthRules::RegenState* s=HealthRules::find_state(armor,true);
    if(newHp>oldHp+HealthRules::kEpsilon)HealthRules::note_external_heal(s,armor,oldHp,newHp,stateAfter);
}
extern "C" void* __fastcall HealthRegenDestroy(void* armor,void*,u32 flags){
    HealthRules::clear_state(armor);
    ++HealthRegenDebugData.destroys;
    typedef void* (__thiscall* F)(void*,u32);
    return engine<F>(0x689910)(armor,flags);
}

// Called only at the native local enemy kill-credit branch; no HP write here.
extern "C" void __cdecl HealthRegenLocalEnemyKill(void* localPlayer){
    if(!HealthRules::kill_delay_enabled()||!localPlayer)return;
    if(HealthRules::g_localDelay.player!=localPlayer)return;
    HealthRules::RegenState* s=HealthRules::g_localDelay.state;
    void* armor=HealthRules::g_localDelay.armor;
    if(HealthRules::validate_local_delay(s,armor,localPlayer))
        HealthRules::g_localDelay.skipSerial=s->damageSerial;
}
