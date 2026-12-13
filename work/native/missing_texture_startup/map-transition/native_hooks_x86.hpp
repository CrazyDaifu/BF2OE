#pragma once
#include "ai_map_transition.hpp"

// BUILD TARGET: MSVC x86 /std:c++14 or newer, main EXE/host module ONLY.
// This is callable adapter source, not an installer or a verified live patch.
#if defined(_MSC_VER) && defined(_M_IX86)
namespace bf2oe_ai_transition {
struct NativeCallbacks {
    Word bytes, version;
    void* context;
    // Return Verdict and populate *out with the complete AIL2 StopToken.
    Word (__cdecl* request)(void*, Word reason, StopToken* out);
    Word (__cdecl* poll)(void*, const StopToken*, StopToken* echoed);
    void (__cdecl* allowed)(void*, const StopToken*, Word reason);
    void (__cdecl* load_succeeded)(void*, void* server);
    void (__cdecl* load_failed)(void*, void* server);
    // Called at outer 40CFF9 only after pointer/vtable/native-ready checks.
    // Must still compare the captured FULL generation/identities, no stop, no
    // debt, and ownership under the shared engine gate before AIL2 ready/start.
    void (__cdecl* safe_tick)(void*, void* app, void* server, void* game);
};
typedef unsigned char (__thiscall* OriginalServerLoad)(void* server, void* mapConfig);
// Call before installing hooks, on the sole engine owner thread. The installer
// MUST verify full stock SHA256 AND windows, build a relocated entry trampoline,
// then atomically install all agreed hooks. The stock full-file SHA256 is an
// offline reference-input/fixture check only; never require the live BF2 image
// to equal stock, because its current config and applied payload legitimately
// change it. Runtime admission uses the same-build metadata and the exact
// protected windows checked by configure_native_hooks, plus the installer's
// transactional ownership/rollback checks. This function is not an installer.
bool configure_native_hooks(const NativeCallbacks& callbacks, Word imageBase,
                            OriginalServerLoad originalLoad) noexcept;
}
extern "C" {
void BF2OE_Transition_PopShim();
void BF2OE_Transition_RotationShim();
void BF2OE_Transition_SafeTickShim();
unsigned char __fastcall BF2OE_Transition_LoadShim(void* server, void* unusedEdx, void* mapConfig);
}
#endif
