#pragma once
#include "ai_map_transition.hpp"

// BUILD TARGET: MSVC x86 /std:c++14 or newer, main EXE/host module ONLY.
// Coupled to ai_native_hook_install.hpp; no live-install claim without its report.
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
    // Diagnostic-only host callback; not part of the AIL2 wire protocol.
    void (__cdecl* lifecycle_event)(void*, Word eventType);
};
typedef unsigned char (__thiscall* OriginalServerLoad)(void* server, void* mapConfig);
// Call before installing hooks, on the sole engine owner thread. The installer
// verifies final-build metadata AND critical windows at runtime. Full stock
// SHA256 validation is OFFLINE input qualification only (the product EXE is
// modified). The installer builds relocated entry trampolines and publishes all
// seams transactionally under pre-WinMain startup quiescence.
bool configure_native_hooks(const NativeCallbacks& callbacks, Word imageBase,
                            OriginalServerLoad originalLoad) noexcept;
// Installer-only: after confirmed clean rollback and BEFORE native execution.
void reset_native_hooks_before_publish() noexcept;
}
extern "C" {
void BF2OE_Transition_PopShim();
void BF2OE_Transition_RotationShim();
void BF2OE_Transition_SafeTickShim();
unsigned char __fastcall BF2OE_Transition_LoadShim(void* server, void* unusedEdx, void* mapConfig);
}
#endif
