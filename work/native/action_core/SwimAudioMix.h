#pragma once

extern "C" int __cdecl BF2OESwimAudioFilterMix(float worldAmount,void* death,
                                             float deathAmount,void* breath);

namespace SwimAudioMix {
constexpr float EnterDepth = .03f;
constexpr float LeaveDepth = -.02f;
constexpr float FullDepth = .24f;
constexpr float EntryMs = 160.f;
constexpr float RecoveryMs = 280.f;
constexpr u32 MaximumGapMs = 250;
constexpr u32 DeathOwnerAgeMs = 180;
constexpr u32 DeathVoiceMs = 1000; // The stock injury sample is at most .653 s, followed by the short wet tail.
constexpr u32 BreathVoiceMs = 4200; // The stock 2D SprintBreath clip is 4.098 seconds.
constexpr u32 DamageReceiptMs = 180;

struct State {
    u32 session, at;
    float amount;
    bool submerged;
};
static State state{};
struct Listener {
    void *player, *actor, *terrain;
    u32 actorId, at;
    float depth;
};
struct DeathVoice {
    void *voice, *player, *actor, *terrain;
    u32 actorId, at;
    float amount;
};
static Listener listener{};
static DeathVoice death{};
static bool injuryMuted=false;
struct DrowningVoice {
    void *actor,*player,*world,*voice;
    u32 actorId,session,damageAt,playedAt;
    float firstHp,lastHp,maxHp;
    bool played;
};
static DrowningVoice drowning{};

static float advance(const bf2oe_swim_scene::Sample& sample, bool valid, u32 now) {
    const float depth = sample.eyeDepthMetres;
    if (!valid || !sample.session || !(depth >= -1000.f && depth <= 1000.f)) {
        state = {};
        return 0.f;
    }
    const u32 elapsed = now - state.at;
    if (state.session != sample.session || elapsed > MaximumGapMs) {
        state = {sample.session, now, 0.f, false};
        return 0.f;
    }
    state.at = now;
    state.submerged = sample.inWater && sample.diveActive &&
        (state.submerged ? depth > LeaveDepth : depth >= EnterDepth);
    const float normalized = depth / FullDepth;
    const float target = state.submerged && normalized > 0.f ?
        (normalized < 1.f ? normalized : 1.f) : 0.f;
    const float remaining = target - state.amount;
    if (remaining > 0.f) {
        const float step = float(elapsed) / EntryMs;
        state.amount = step >= remaining ? target : state.amount + step;
    } else if (remaining < 0.f) {
        const float step = float(elapsed) / RecoveryMs;
        state.amount = step >= -remaining ? target : state.amount - step;
    }
    return state.amount;
}

using Update = void (__thiscall*)(void*, int);
using SetProperty = void (__thiscall*)(void*, const char*, float);
using GetProperty = float (__thiscall*)(void*, const char*);
static const char obstruction[] = "listener-3d-obstruction";

static void* terrain() { return *engine<void**>(0xa07e28); }

static void* namedVoice(const char* label) {
    void* facade = *engine<void**>(0xa23dc0);
    if (!facade || field<void*>(facade, 0) != engine<void*>(0x93c028)) return nullptr;
    using TextCreate = void (__thiscall*)(void*, const char*);
    using TextDestroy = void (__thiscall*)(void*);
    using SoundId = int (__thiscall*)(void*, const void*);
    using SoundFromId = void* (__thiscall*)(void*, int);
    u32 name[7];
    (*engine<TextCreate*>(0x87f46c))(name, label);
    const int id = method<SoundId>(facade, 0x38)(facade, name);
    (*engine<TextDestroy*>(0x87f228))(name);
    return method<SoundFromId>(facade, 0x3c)(facade, id);
}

static bool wetVoice(const bf2oe_swim_scene::Sample& sample,bool valid){
    return valid&&sample.inWater&&sample.diveActive&&sample.eyeDepthMetres>0.f;
}

static bool currentWetVoice(){
    if(!SwimRuntime::enabled())return false;
    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    const bool valid=BF2OESwimSceneRead(&sample)==1;
    return wetVoice(sample,valid);
}

static void stopVoice(void* voice){
    if(!voice)return;
    using Stop=void (__thiscall*)(void*);
    method<Stop>(voice,0x30)(voice);
}

static void observeMutedVoices(bool mute){
    if(mute&&!injuryMuted){
        void* injury=namedVoice("S_Injury");
        if(injury!=death.voice)stopVoice(injury);
        void* actor=local_actor();
        void* soldierSound=actor?field<void*>(actor,0x2ec):nullptr;
        if(soldierSound&&field<void*>(soldierSound,0)==engine<void*>(0x93c8e8)&&
            field<void*>(soldierSound,4)==actor)stopVoice(field<void*>(soldierSound,0x1c));
    }
    injuryMuted=mute;
}

static bool nearHp(float a,float b){return a>=b-.005f&&a<=b+.005f;}

static bool drowningOwner(void* actor,void* player){
    return actor&&actor==drowning.actor&&player==drowning.player&&terrain()==drowning.world&&
           field<u32>(actor,0x10)==drowning.actorId;
}

static void* breathingVoice(bool valid,u32 session,u32 now){
    if(!drowning.played)return nullptr;
    if(!valid||session!=drowning.session||!drowningOwner(local_actor(),LocalInfantryAccess::currentLocalPlayer())){
        drowning={};
        return nullptr;
    }
    return now-drowning.playedAt<BreathVoiceMs?drowning.voice:nullptr;
}

static bool __cdecl suppressDrowningInjury(void* hud,float currentRatio){
    if(currentWetVoice())return true;
    if(!drowning.played||!drowning.voice||!hud||!SwimRuntime::enabled()||
        clock_ms()-drowning.damageAt>DamageReceiptMs||
        !drowningOwner(local_actor(),LocalInfantryAccess::currentLocalPlayer()))return false;
    const float previousHp=field<float>(hud,0x1a8)*drowning.maxHp;
    const float currentHp=currentRatio*drowning.maxHp;
    // The original HUD updates this baseline every step. A gap or a mixed
    // hit leaves a different HP interval and keeps the normal injury voice.
    return nearHp(currentHp,drowning.lastHp)&&previousHp>currentHp+.005f&&
        previousHp<=drowning.firstHp+.005f;
}

static bool __cdecl suppressSwimSprintBreath(){
    if(!SwimRuntime::enabled())return false;
    void* actor=local_actor();
    if(!actor)return false;
    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    if(BF2OESwimSceneRead(&sample)==1)
        return wetVoice(sample,true);
    // A sound update can miss a fresh eye observation. Keep the exact recent
    // damage receipt authoritative while the same native infantry is wet.
    if(!drowningOwner(actor,LocalInfantryAccess::currentLocalPlayer())||
        clock_ms()-drowning.damageAt>DamageReceiptMs)return false;
    void* response=field<void*>(actor,0x48);
    return response&&field<u8>(response,0xfb);
}

static void observeListener(const bf2oe_swim_scene::Sample& sample, bool valid, u32 now) {
    if (!valid) return;
    listener = {};
    if (!wetVoice(sample, valid)) return;
    void* actor = local_actor();
    void* player = LocalInfantryAccess::currentLocalPlayer();
    void* world = terrain();
    if (actor && player && world)
        listener = {player, actor, world, field<u32>(actor, 0x10), now, sample.eyeDepthMetres};
}

static bool __cdecl replaceDeath(void* soldierSound) {
    if (!SwimRuntime::enabled() || !soldierSound || field<void*>(soldierSound, 0) != engine<void*>(0x93c8e8)) return false;
    void* actor = field<void*>(soldierSound, 4);
    if (!actor || field<void*>(actor, 0x2ec) != soldierSound) return false;
    const u32 now = clock_ms();
    void* player=LocalInfantryAccess::currentLocalPlayer();
    const u32 id=field<u32>(actor,0x10);
    if(death.actor==actor&&death.actorId==id&&death.player==player&&
        death.terrain==terrain()&&now-death.at<DeathVoiceMs)return true;
    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    observeListener(sample, BF2OESwimSceneRead(&sample) == 1, now);
    if (listener.actor != actor || listener.actorId != id ||
        now - listener.at > DeathOwnerAgeMs || listener.player != player ||
        !listener.terrain || listener.terrain != terrain()) return false;
    void* response = field<void*>(actor, 0x48);
    if (!response || !field<u8>(response, 0xfb)) return false;
    void* voice=namedVoice("S_Injury");
    const float strength = MovementMath::clamp01(listener.depth / FullDepth);
    death = {voice, listener.player, actor, listener.terrain, listener.actorId, now,
             strength > .5f ? strength : .5f};
    if(drowning.played&&drowningOwner(actor,player)&&now-drowning.playedAt<BreathVoiceMs)
        stopVoice(drowning.voice);
    drowning={};
    listener = {};
    if(voice){
        stopVoice(voice);
        using Play=void (__thiscall*)(void*);
        method<Play>(voice,0x14)(voice);
    }
    return true;
}

static bool __cdecl suppressRevive(void* soldierSound){
    return soldierSound&&field<void*>(soldierSound,0)==engine<void*>(0x93c8e8)&&
        field<void*>(soldierSound,4)==local_actor()&&currentWetVoice();
}

static int __cdecl playbackRadio(void* messages,int team,int message,int voice,int filter,void* sender){
    using Play=int (__thiscall*)(void*,int,int,int,int);
    if(!sender||sender!=LocalInfantryAccess::currentLocalPlayer()||!SwimRuntime::enabled()||
        !(currentWetVoice()||(sender==death.player&&death.actor&&death.terrain==terrain()&&
                             clock_ms()-death.at<DeathVoiceMs)))
        return engine<Play>(0x4f76b0)(messages,team,message,voice,filter);
    // Retain the native random speech ID for the enclosing chat-text path.
    using SpeechId=int (__thiscall*)(void*,int,int);
    return u32(team)-1u<2u?engine<SpeechId>(0x4f7590)(messages,message,voice):-1;
}

static void validateDeath(void* player, u32 now) {
    if (!death.actor) return;
    if (!SwimRuntime::enabled() || now - death.at >= DeathVoiceMs || !player ||
        player != death.player || terrain() != death.terrain) {
        death = {};
        return;
    }
    if (!method<BoolMethod>(player, 0x68)(player)) return;
    void* actor = local_actor();
    if (!actor) return;
    void* armor = field<void*>(actor, 0x3c);
    using ArmorState = u32 (__thiscall*)(void*);
    if (actor != death.actor || field<u32>(actor, 0x10) != death.actorId ||
        (armor && method<ArmorState>(armor, 0x5c)(armor) == 0)) death = {};
}

static bool supported(void* sound, Update update) {
    // The EXE holds the facade at A23DC0 and the actual DLL engine at A23DC4.
    const auto* module = *engine<const u8**>(0xa23dc8);
    return module && sound == *engine<void**>(0xa23dc4) &&
        field<const u8*>(sound, 0) == module + 0x3a3d0 &&
        reinterpret_cast<const u8*>(update) == module + 0x78d0 &&
        reinterpret_cast<const u8*>(method<SetProperty>(sound, 0x80)) == module + 0x5b50 &&
        reinterpret_cast<const u8*>(method<GetProperty>(sound, 0x84)) == module + 0x5b60;
}
} // namespace SwimAudioMix

#include "SwimRadioPlayback.h"

extern "C" void __cdecl BF2OESwimDrowningVoice(void* actor,float beforeHp,float afterHp){
    using namespace SwimAudioMix;
    if(!SwimRuntime::enabled()||!actor||actor!=local_actor()||!(afterHp>0.f&&afterHp<beforeHp))return;
    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    if(BF2OESwimSceneRead(&sample)!=1||!sample.inWater||!sample.diveActive||!(sample.eyeDepthMetres>0.f))return;
    void* player=LocalInfantryAccess::currentLocalPlayer();
    void* world=terrain();
    void* armor=field<void*>(actor,0x3c);
    using MaxHP = float (__thiscall*)(void*);
    if(!player||!world||!armor)return;
    const float maxHp=method<MaxHP>(armor,0x84)(armor);
    if(!(maxHp>=beforeHp&&maxHp>0.f))return;
    const u32 now=clock_ms();
    if(!drowningOwner(actor,player)||drowning.session!=sample.session){
        drowning={};
        drowning.actor=actor;
        drowning.player=player;
        drowning.world=world;
        drowning.actorId=field<u32>(actor,0x10);
        drowning.session=sample.session;
        drowning.voice=namedVoice("S_SprintBreath");
    }
    if(!drowning.voice)return;
    if(!nearHp(beforeHp,drowning.lastHp)||now-drowning.damageAt>DamageReceiptMs||drowning.maxHp!=maxHp)
        drowning.firstHp=beforeHp;
    drowning.lastHp=afterHp;
    drowning.maxHp=maxHp;
    drowning.damageAt=now;
    if(!drowning.played||now-drowning.playedAt>=BreathVoiceMs){
        using Play = void (__thiscall*)(void*);
        method<Play>(drowning.voice,0x14)(drowning.voice);
        drowning.played=true;
        drowning.playedAt=now;
    }
}

static void __cdecl SwimAudioMixUpdate(void* sound, SwimAudioMix::Update update,
                                       int steps, const void* caller) {
    using namespace SwimAudioMix;
    if (caller != engine<const void*>(0x7deac2) || !supported(sound, update)) {
        SwimRadioPlayback::stopAlreadyPlaying(false);
        BF2OESwimAudioFilterMix(0.f,nullptr,0.f,nullptr);
        state = {};
        listener = {};
        death = {};
        drowning = {};
        injuryMuted=false;
        update(sound, steps);
        return;
    }

    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    const bool valid = SwimRuntime::enabled() && BF2OESwimSceneRead(&sample) == 1;
    const u32 now = clock_ms();
    const float amount = advance(sample, valid, now);
    observeListener(sample, valid, now);
    validateDeath(LocalInfantryAccess::currentLocalPlayer(), now);
    const bool underwater = wetVoice(sample,valid);
    SwimRadioPlayback::stopAlreadyPlaying(underwater);
    observeMutedVoices(underwater);
    void* breath=breathingVoice(valid,sample.session,now);
    const int filterRoute=BF2OESwimAudioFilterMix(amount,death.voice,death.amount,
                                                amount>0.f?breath:nullptr);
    if (amount > 0.f) {
        const auto get = method<GetProperty>(sound, 0x84);
        const auto set = method<SetProperty>(sound, 0x80);
        const float original = get(sound, obstruction);
        if (original >= 0.f && original < 1.f) {
            // Preserve map obstruction. The original backend applies this to
            // 3D voices as EAX obstruction or as non-EAX gain attenuation.
            const float water = amount * (filterRoute==1 ? .43f : .96f);
            set(sound, obstruction, original + (1.f - original) * water);
            update(sound, steps);
            set(sound, obstruction, original);
            return;
        }
    }
    update(sound, steps);
}

// HUD injury dispatch: ECX is the kit HUD component, ESI is the local HUD.
// Preserve the original HP publication and cooldown after either decision.
extern "C" __declspec(naked) void SwimDrowningInjuryVoiceHook(){
    __asm {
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
        mov eax,[ebp+8]
        push dword ptr [eax-4]
        push dword ptr [ebp+4]
        call SwimAudioMix::suppressDrowningInjury
        add esp,8
        test al,al
        jnz suppressed
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov eax,[ecx]
        call dword ptr [eax+5ch]
        ret
    suppressed:
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        ret
    }
}

// The stock stamina HUD also calls the panting method as long as its gauge
// stays at zero. Our shared swim gauge must use only the committed-hit path.
extern "C" __declspec(naked) void SwimDrowningSprintVoiceHook(){
    __asm {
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
        call SwimAudioMix::suppressSwimSprintBreath
        test al,al
        jnz suppressed
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        // At the original call both ECX and the stack argument are native.
        mov ecx,edi
        push dword ptr [esp+4]
        call dword ptr [edx+54h]
        ret 4
    suppressed:
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        ret 4
    }
}

// SoldierSound::die is about to play the existing Death ISound. The local
// submerged death uses its native injury sample and retains a wet tail.
extern "C" __declspec(naked) void SwimDeathVoiceHook() {
    __asm {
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
        push dword ptr [ebp+4]
        call SwimAudioMix::replaceDeath
        add esp,4
        test al,al
        jnz replaced
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov ecx,[esi+18h]
        mov eax,[ecx]
        call dword ptr [eax+14h]
        ret
    replaced:
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        ret
    }
}

extern "C" __declspec(naked) void SwimReviveVoiceHook(){
    __asm {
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
        push dword ptr [ebp+24]
        call SwimAudioMix::suppressRevive
        add esp,4
        test al,al
        jnz suppressed
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov ecx,[ecx+1ch]
        mov eax,[ecx]
        ret
    suppressed:
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        lea esp,[esp+4]
        ret
    }
}

extern "C" __declspec(naked) void SwimLocalRadioVoiceHook(){
    __asm {
        push esi
        push dword ptr [esp+20]
        push dword ptr [esp+20]
        push dword ptr [esp+20]
        push dword ptr [esp+20]
        push ecx
        call SwimAudioMix::playbackRadio
        add esp,24
        ret 16
    }
}

// 7DEBC8 replaces mov ecx,eax / call [edx+58h]. The native caller already
// pushed steps. Use the return address of the outer listener update as well.
extern "C" __declspec(naked) void SwimAudioMixHook() {
    __asm {
        mov ecx, [esp+4]
        push dword ptr [ebp+4]
        push ecx
        push dword ptr [edx+58h]
        push eax
        call SwimAudioMixUpdate
        add esp, 16
        ret 4
    }
}
