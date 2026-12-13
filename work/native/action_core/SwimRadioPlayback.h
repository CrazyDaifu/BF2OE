#pragma once

namespace SwimRadioPlayback {
static void* stoppedMessages;
static const u8* stoppedModule;

static void stopAlreadyPlaying(bool underwater) {
    if (!underwater) {
        stoppedMessages = nullptr;
        stoppedModule = nullptr;
        return;
    }
    auto* logic = *engine<void**>(0x99ef80);
    const auto* module = *engine<const u8**>(0xa23dc8);
    if (!logic || field<void*>(logic, 0) != engine<void*>(0x8aa9e8) || !module) return;
    void* messages = engine<PtrMethod>(0x4bdbb0)(logic);
    if (!messages) return;
    const bool entering = stoppedMessages != messages || stoppedModule != module;
    stoppedMessages = messages;
    stoppedModule = module;
    // B420 VoiceMessages owns two radio voices, their filter loop and four
    // positional recipients. The help voice and external VoIP are separate.
    constexpr u32 slots[] = {0x20e0, 0x20e4, 0x20e8, 0x2110, 0x2114, 0x2118, 0x211c};
    for (u32 slot : slots) {
        auto* voice = field<void*>(messages, slot);
        if (!voice || field<const u8*>(voice, 0) != module + 0x3b128) continue;
        const auto stop = method<VoidMethod>(voice, 0x34);
        const auto playing = method<BoolMethod>(voice, 0x38);
        if (reinterpret_cast<const u8*>(stop) == module + 0x160d0 &&
            reinterpret_cast<const u8*>(playing) == module + 0x158e0 &&
            (entering || playing(voice))) stop(voice);
    }
}

static int __cdecl playSample(void* voice, int speech) {
    if (SwimAudioMix::currentWetVoice()) return 0;
    using Play = int (__thiscall*)(void*, int, int);
    return method<Play>(voice, 0x20)(voice, speech, 1);
}
} // namespace SwimRadioPlayback

// B420 4443AF: the radio dispatch may use the nearby Soldier voice before
// falling back to the shared radio channels. Keep its text receipt.
extern "C" int __fastcall SwimNearbyRadioVoiceHook(void* messages, void*, int team,
                                                   int message, int voice,
                                                   const void* position, void* soldier) {
    if (SwimAudioMix::currentWetVoice()) {
        using SpeechId = int (__thiscall*)(void*, int, int);
        return engine<SpeechId>(0x4f7590)(messages, message, voice);
    }
    using Play = int (__thiscall*)(void*, int, int, int, const void*, void*);
    return engine<Play>(0x4f7f90)(messages, team, message, voice, position, soldier);
}

// B420 4F76E8: select the native speech ID even if voice playback is blocked.
// A zero PlaySample result already skips the noise loop and returns that ID.
extern "C" __declspec(naked) void SwimRadioSampleHook() {
    __asm {
        push ebx
        push ecx
        call SwimRadioPlayback::playSample
        add esp,8
        ret
    }
}
