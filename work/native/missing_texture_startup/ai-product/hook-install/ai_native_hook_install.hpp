#pragma once
#include "ai_hook_transaction.hpp"
#include "native_hooks_x86.hpp"
#if defined(_WIN32)
#include <windows.h>

namespace bf2oe_ai_transition {
using bf2oe_ai_hook_install::Report;
using bf2oe_ai_hook_install::Word;
// Stamped into the FINAL copied/linked main image by stamp_final_build.py, after
// native integration. Never fill these fields by reading the running process.
struct FinalBuildIdentity {
    Word magic,version,bytes,imageBase,imageBytes,timeDateStamp,entryRva;
    // CheckSum changes when Host Apply changes options; policy 0 excludes it.
    Word checksumPolicy,sectionCount,headerBytes,optionalHeaderBytes,recordRva;
    unsigned char buildTag[32];
};
struct FinalBuildRecord { unsigned char marker[16]; FinalBuildIdentity identity; };
static_assert(sizeof(FinalBuildIdentity)==80 && sizeof(FinalBuildRecord)==96,"final image metadata ABI");
struct InstallOperations {
    decltype(&::VirtualAlloc) allocate;
    decltype(&::VirtualFree) free;
    decltype(&::VirtualProtect) protect;
    decltype(&::VirtualQuery) query;
    decltype(&::FlushInstructionCache) flush;
    decltype(&::GetCurrentProcess) process;
    decltype(&::GetLastError) error;
    bool complete() const noexcept { return allocate&&free&&protect&&query&&flush&&process&&error; }
};
struct CleanupHookBinding {
    Word target;
    void* context;
    // Configure original thiscall trampoline; must not publish native execution.
    bool (__cdecl* configure)(void*,Word trampoline);
    // Invoked only after a verified clean rollback, before original WinMain.
    void (__cdecl* reset)(void*);
};
bool read_final_build_identity(FinalBuildIdentity& out) noexcept;
Report install_native_hooks(const InstallOperations& operations,
    const FinalBuildIdentity& identity,const NativeCallbacks& callbacks,
    const CleanupHookBinding& cleanup,Word imageBase) noexcept;
} // namespace bf2oe_ai_transition
extern "C" volatile bf2oe_ai_transition::FinalBuildRecord BF2OEAiHookFinalBuild;
#endif
