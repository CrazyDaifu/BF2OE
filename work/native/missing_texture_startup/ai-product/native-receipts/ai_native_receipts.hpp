#pragma once
#include <windows.h>
#include "ai_session_abi.hpp"

// Main-image-only observers for the verified stock owner path. No DLL pin,
// imported APIs, constructor or new thread. configure runs before publication.
namespace bf2oe_ai_receipts {
using bf2oe_ai_session::Word;
typedef unsigned char (__thiscall* OriginalAiCleanup)(void* owner);
struct NativeReceiptCallbacks {
    Word bytes, version;
    void* context;
    Word (__cdecl* bound_module)(void*); // locked observation, not admission
    Word (__cdecl* init_result)(void*, Word module, Word succeeded);
    // Must close admission under the SAME coordinator engine-owner gate. It
    // invalidates the candidate BEFORE the native AI object destructor runs.
    // ModuleBound/InitSucceeded without a session is permitted only with no
    // debt; an active session requires exact released STOP proof. Never wait
    // here: unknown upstream teardown is a hard integration fault.
    Word (__cdecl* before_cleanup)(void*, Word module);
    // Called only after the native FreeLibrary and proven loader absence.
    Word (__cdecl* module_absent)(void*, Word module);
    void (__cdecl* fault)(void*, Word stage, Word module, Word error);
};
struct NativeReceiptOperations {
    decltype(&::FreeLibrary) freeLibrary;
    decltype(&::GetModuleHandleExW) moduleFromAddress;
    decltype(&::GetLastError) lastError;
    decltype(&::SetLastError) setError;
};
enum FaultStage : Word {
    InitIdentity = 1, InitReceipt = 2, CleanupAdmission = 3,
    NativeReleaseFailed = 4, NativeStillLoaded = 5,
    NativeAbsenceUnproven = 6, NativeAbsenceReceipt = 7,
    BadCleanupTrampoline = 8, UnexpectedNativeReleaseCaller = 9,
    UnexpectedNativeExportCaller = 10, DeinitIdentity = 11
};
bool configure_native_receipts(const NativeReceiptCallbacks& callbacks,
    const NativeReceiptOperations& operations, Word imageBase) noexcept;
bool native_receipts_ready() noexcept;
bool configure_native_receipts_cleanup(OriginalAiCleanup trampoline) noexcept;
// Only installer clean rollback before any native entry is possible.
void reset_native_receipts_cleanup_before_publish() noexcept;
// Observe the ORIGINAL GetProcAddress return; the route's identity verifier
// continues calling its saved real API and therefore still sees real RVAs.
FARPROC observe_procedure(HMODULE module, LPCSTR name, FARPROC actual,
                         const void* caller) noexcept;
BOOL observe_free_library(HMODULE module, const void* caller) noexcept;
}

extern "C" unsigned char __fastcall BF2OE_AiNativeCleanupShim(void* owner, void* unusedEdx);
