#include "native_hooks_x86.hpp"
#if !defined(_MSC_VER) || !defined(_M_IX86)
#error This adapter requires the Microsoft x86 compiler; portable tests use ai_map_transition.hpp.
#endif
#include <intrin.h>

namespace bf2oe_ai_transition {
namespace {
struct NativeHost {
    NativeCallbacks callbacks{};
    Reply request_transition(Word reason) noexcept {
        Reply r{Failure, {}};
        if (callbacks.request) r.verdict = callbacks.request(callbacks.context, reason, &r.stop);
        return r;
    }
    Reply poll_transition(StopToken stop) noexcept {
        Reply r{Failure, {}};
        if (callbacks.poll) r.verdict = callbacks.poll(callbacks.context, &stop, &r.stop);
        return r;
    }
    void note_transition_allowed(StopToken stop, Word reason) noexcept {
        if (callbacks.allowed) callbacks.allowed(callbacks.context, &stop, reason);
    }
    void mark_load_succeeded(void* server) noexcept {
        if (callbacks.load_succeeded) callbacks.load_succeeded(callbacks.context, server);
    }
};
NativeHost host{};
Coordinator<NativeHost> coordinator(host);
MenuGate<Coordinator<NativeHost>> menu(coordinator);
OriginalServerLoad originalLoad = nullptr;
bool configured = false;
bool matches(const unsigned char* actual, const unsigned char* expected, unsigned n) noexcept {
    for (unsigned i = 0; i != n; ++i) if (actual[i] != expected[i]) return false;
    return true;
}
}
}

// Assembly-visible process-host storage; set only before installation.
extern "C" {
unsigned long BF2OE_Transition_RotationContinue = 0;
unsigned long BF2OE_Transition_RotationDefer = 0;
unsigned long BF2OE_Transition_RoundConfigPointer = 0;
unsigned long BF2OE_Transition_PostPumpOriginal = 0;
unsigned long BF2OE_Transition_ImageBase = 0;
}

namespace bf2oe_ai_transition {
bool configure_native_hooks(const NativeCallbacks& callbacks, Word imageBase,
                            OriginalServerLoad original) noexcept {
    if (configured || imageBase != 0x00400000u || !original || callbacks.bytes != sizeof(NativeCallbacks) ||
        callbacks.version != 1 || !callbacks.request || !callbacks.poll ||
        !callbacks.allowed || !callbacks.load_succeeded || !callbacks.load_failed ||
        !callbacks.safe_tick || !callbacks.lifecycle_event) return false;
    int cpu[4] = {};
    __cpuid(cpu, 1);
    if (!(cpu[3] & (1 << 24))) return false; // FXSAVE/FXRSTOR support
    const unsigned char popBytes[] = {0xff, 0x52, 0x28, 0x84, 0xc0};
    const unsigned char rotationBytes[] = {0xc7, 0x81, 0xe8, 0x02, 0x00, 0x00, 0x00, 0x3c, 0x1c, 0x46};
    const unsigned char loadBytes[] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0xac, 0x01, 0x00, 0x00};
    const unsigned char safeTickBytes[] = {0xe8, 0x12, 0x35, 0x03, 0x00};
    const unsigned char postPumpBytes[] = {0xa0, 0x81, 0x43, 0x9a, 0x00, 0xc3};
    const unsigned char* base = reinterpret_cast<const unsigned char*>(imageBase);
    if (!matches(base + 0x00bddb, popBytes, sizeof(popBytes)) ||
        !matches(base + 0x0dc66e, rotationBytes, sizeof(rotationBytes)) ||
        !matches(base + 0x0cea60, loadBytes, sizeof(loadBytes)) ||
        !matches(base + 0x00cff9, safeTickBytes, sizeof(safeTickBytes)) ||
        !matches(base + 0x040510, postPumpBytes, sizeof(postPumpBytes))) return false;
    host.callbacks = callbacks;
    originalLoad = original;
    BF2OE_Transition_RotationContinue = imageBase + 0x0dc678;
    BF2OE_Transition_RotationDefer = imageBase + 0x0dc6b0;
    BF2OE_Transition_RoundConfigPointer = imageBase + 0x5a4d98;
    BF2OE_Transition_PostPumpOriginal = imageBase + 0x040510;
    BF2OE_Transition_ImageBase = imageBase;
    configured = true;
    return true;
}
void reset_native_hooks_before_publish() noexcept {
    // Only the installer calls this, after all original instructions, protection
    // and cache lines are restored under the original startup quiescence.
    host.callbacks = NativeCallbacks{};
    originalLoad = nullptr;
    BF2OE_Transition_RotationContinue = 0;
    BF2OE_Transition_RotationDefer = 0;
    BF2OE_Transition_RoundConfigPointer = 0;
    BF2OE_Transition_PostPumpOriginal = 0;
    BF2OE_Transition_ImageBase = 0;
    configured = false;
}
}

extern "C" unsigned char __fastcall BF2OE_Transition_PopCore(
    void* queue, void* vtable, bf2oe_ai_transition::Event20* out) noexcept {
    using namespace bf2oe_ai_transition;
    const PumpResult before = menu.before_pop(queue, *out);
    if (before != NeedOriginalPop) return before == Deliver;
    typedef unsigned char (__thiscall* Pop)(void*, Event20*);
    Pop original = reinterpret_cast<Pop*>(vtable)[0x28 / sizeof(void*)];
    const bool popped = original(queue, out) != 0;
    if (popped) {
        const Word type = word_at(*out, 0);
        if (lifecycle_event(type) && host.callbacks.lifecycle_event)
            host.callbacks.lifecycle_event(host.callbacks.context, type);
    }
    return menu.after_pop(queue, *out, popped) == Deliver;
}

// Install a 5-byte CALL at stock RVA BDDB, replacing call[edx+28];test al,al.
// Original argument already sits at [esp+4]. Fastcall helper receives a COPY;
// helper ret4 removes the copy, shim ret4 removes original, just like the vcall.
// TEST must occur after helper epilogue and before ret4: original 40BDE0 JE
// consumes these exact flags. EBX/ESI/EDI/EBP remain callee-preserved.
extern "C" __declspec(naked) void BF2OE_Transition_PopShim() {
    __asm {
        push dword ptr [esp + 4]
        call BF2OE_Transition_PopCore
        test al, al
        ret 4
    }
}

extern "C" unsigned long __cdecl BF2OE_Transition_RotationCore(void* game) noexcept {
    using namespace bf2oe_ai_transition;
    const unsigned char* object = static_cast<const unsigned char*>(game);
    const unsigned char* config = *reinterpret_cast<const unsigned char* const*>(BF2OE_Transition_RoundConfigPointer);
    // Stock dereferences this same config at 4DC678. Null here cannot be treated
    // as a safe bypass: defer while retaining all original native state.
    if (!config) return 0;
    const Word index = *reinterpret_cast<const Word*>(object + 0x2f8);
    const Word limit = *reinterpret_cast<const Word*>(config + 0x11c);
    return allow_rotation(coordinator, index, limit) ? 1 : 0;
}

// Install JMP at RVA DC66E + five NOPs (10-byte full instruction overwrite).
// The local countdown FPU value has been popped, but caller x87/SSE state is
// preserved too. This thunk requires the host's validated FXSR-capable target.
extern "C" __declspec(naked) void BF2OE_Transition_RotationShim() {
    __asm {
        pushfd
        pushad
        mov ebx, esp
        sub esp, 528
        and esp, -16
        fxsave [esp]
        push dword ptr [ebx + 24]
        call BF2OE_Transition_RotationCore
        add esp, 4
        test eax, eax
        jz postpone
        fxrstor [esp]
        mov esp, ebx
        popad
        popfd
        mov dword ptr [ecx + 02e8h], 0461c3c00h
        jmp dword ptr [BF2OE_Transition_RotationContinue]
    postpone:
        fxrstor [esp]
        mov esp, ebx
        popad
        popfd
        jmp dword ptr [BF2OE_Transition_RotationDefer]
    }
}

// Detour stock RVA CEA60 using a separately relocated 9-byte entry trampoline.
// Fastcall consumes native thiscall ECX + one stack arg; EDX is unused.
extern "C" unsigned char __fastcall BF2OE_Transition_LoadShim(
    void* server, void*, void* mapConfig) {
    using namespace bf2oe_ai_transition;
    const unsigned char result = originalLoad(server, mapConfig);
    const Word state = *reinterpret_cast<const Word*>(static_cast<const unsigned char*>(server) + 0x100);
    after_server_load(host, server, result != 0, state);
    if (!result || state != 2) host.callbacks.load_failed(host.callbacks.context, server);
    // NOT MapReady: 4CABD0 can still fail and unload after this returns.
    return result;
}

extern "C" void __cdecl BF2OE_Transition_SafeTickCore(void* app) noexcept {
    using namespace bf2oe_ai_transition;
    if (menu.has_pending() || !app ||
        *(static_cast<const unsigned char*>(app) + 0x48) != 0) return;
    const Word base = BF2OE_Transition_ImageBase;
    const unsigned char* server = *reinterpret_cast<const unsigned char* const*>(base + 0x59e348);
    const unsigned char* game = *reinterpret_cast<const unsigned char* const*>(base + 0x59ef80);
    if (!server || !game || *reinterpret_cast<const Word*>(server) != base + 0x4a9e38 ||
        *reinterpret_cast<const Word*>(game) != base + 0x4aa9e8 ||
        *reinterpret_cast<const Word*>(server + 0x100) != 2 ||
        *(game + 0x38) == 0) return; // stock +38 is BYTE; +39 is unrelated
    host.callbacks.safe_tick(host.callbacks.context, app,
        const_cast<unsigned char*>(server), const_cast<unsigned char*>(game));
}

// Replace the whole 5-byte CALL at stock RVA CFF9. Its incoming ESI is App.
// Preserve all helper-clobbered state, then tail-call the original 440510. Its
// AL result/flags and return address are exactly those expected at 40CFFE.
extern "C" __declspec(naked) void BF2OE_Transition_SafeTickShim() {
    __asm {
        pushfd
        pushad
        mov ebx, esp
        sub esp, 528
        and esp, -16
        fxsave [esp]
        push dword ptr [ebx + 4]
        call BF2OE_Transition_SafeTickCore
        add esp, 4
        fxrstor [esp]
        mov esp, ebx
        popad
        popfd
        jmp dword ptr [BF2OE_Transition_PostPumpOriginal]
    }
}
