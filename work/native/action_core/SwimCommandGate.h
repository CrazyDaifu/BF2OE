#pragma once

namespace SwimCommandGate {
constexpr u32 RadioA = 1u << 1; // GameInput 33, squad radio.
constexpr u32 RadioB = 1u << 2; // GameInput 34, infantry radio.
constexpr u32 RadioInputs = RadioA | RadioB;

struct State {
    void* hud;
    void* actor;
    u32 id, epoch, held;
    bool cancelled;
};
static State state{};

static bool submerged() {
    bf2oe_swim_scene::Sample sample{sizeof(sample)};
    return BF2OESwimSceneRead(&sample) == 1 && sample.inWater &&
        sample.diveActive && sample.eyeDepthMetres > 0.f;
}

static bool bindHud(void* hud) {
    if (!hud || hud != *engine<void**>(0xa10890) ||
        field<void*>(hud, 0) != engine<void*>(0x926130)) return false;
    auto* actor = SwimRuntime::enabled() ? reinterpret_cast<void*>(ActionCoreFrame.facts.actor) : nullptr;
    if (!actor || !LocalInfantryAccess::aliveAndControlled(actor) ||
        field<void*>(actor, 0) != engine<void*>(0x8e80f8) ||
        field<void*>(actor, 0x28) || field<void*>(actor, 0x1f4)) {
        state = {};
        return false;
    }
    const u32 id = field<u32>(actor, 0x10);
    const u32 epoch = ActionCoreFrame.facts.actorEpoch;
    if (state.hud != hud || state.actor != actor || state.id != id || state.epoch != epoch)
        state = {hud, actor, id, epoch};
    return true;
}

static u32 radioOffset(int mode) {
    switch (mode) {
    case 3: return 0x110;
    case 4:
    case 6: return 0x108;
    case 5: return 0x10c;
    case 7: return 0x114;
    case 8: return 0x118;
    default: return 0;
    }
}

static bool ownRadio(void* hud, void* radio) {
    if (!radio || field<void*>(radio, 0) != engine<void*>(0x933b10)) return false;
    for (u32 offset = 0x108; offset <= 0x118; offset += 4)
        if (field<void*>(hud, offset) == radio) return true;
    return false;
}
} // namespace SwimCommandGate

// The native input filter still runs its release and HUD-reset paths.
extern "C" bool __fastcall SwimHudRadioFilterHook(void* hud, void*, void* input) {
    using namespace SwimCommandGate;
    using Filter = bool (__thiscall*)(void*, void*);
    const auto filter = engine<Filter>(0x758770);
    if (!input || !bindHud(hud)) return filter(hud, input);

    const u32 mapped = field<u32>(input, 0x12c) & RadioInputs;
    const float squad = field<float>(input, 33 * 4);
    const float infantry = field<float>(input, 34 * 4);
    const u32 pressed = mapped & ((squad > .5f ? RadioA : 0) | (infantry > .5f ? RadioB : 0));
    const bool underwater = submerged();
    if (underwater) {
        state.held |= pressed;
        const u32 offset = radioOffset(field<int>(hud, 0x250));
        if (offset) {
            state.cancelled = true;
            void* radio = field<void*>(hud, offset);
            if (radio && field<void*>(radio, 0) == engine<void*>(0x933b10)) {
                using Reset = void (__thiscall*)(void*, void*);
                engine<Reset>(0x750230)(hud, radio);
            }
        }
    }
    const u32 masked = underwater ? mapped : state.held & pressed;
    state.held &= ~(mapped & ~pressed);
    auto* axes = static_cast<float*>(input);
    if (masked & RadioA) axes[33] = 0.f;
    if (masked & RadioB) axes[34] = 0.f;
    return filter(hud, input);
}

extern "C" void __fastcall SwimHudRadioModeHook(void* hud, void*, int mode, bool savePrevious) {
    using namespace SwimCommandGate;
    using SetMode = void (__thiscall*)(void*, int, bool);
    if (radioOffset(mode) && bindHud(hud)) {
        if (state.held || submerged()) return;
        if (field<int>(hud, 0x250) != mode) state.cancelled = false;
    }
    engine<SetMode>(0x74fd50)(hud, mode, savePrevious);
}

extern "C" bool __fastcall SwimHudRadioSelectHook(void* radio, void*, const void* option) {
    using namespace SwimCommandGate;
    using Select = bool (__thiscall*)(void*, const void*);
    auto* hud = *engine<void**>(0xa10890);
    if (bindHud(hud) && ownRadio(hud, radio) && (state.cancelled || state.held || submerged())) return false;
    return engine<Select>(0x7a0de0)(radio, option);
}

extern "C" void __fastcall SwimCallSpecialistHook(void* game, void*, void* player, int request) {
    using Specialist = void (__thiscall*)(void*, void*, int);
    // Requests 46/47/48 come from the local medic/ammo/repair shortcuts.
    if (request >= 46 && request <= 48 && player && SwimRuntime::enabled() &&
        player == LocalInfantryAccess::currentLocalPlayer() && SwimCommandGate::submerged()) return;
    engine<Specialist>(0x441ec0)(game, player, request);
}
