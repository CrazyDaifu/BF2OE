#pragma once
#include "ai_session_lifetime.hpp"
#if defined(_WIN32)
#include <windows.h>

namespace bf2oe_ai_session {
// x86 adapter TEXT for the native main-image host. APIs are injected/resolved
// by the integrator; no LoadLibrary, CRT startup call, or permanent residency.
// Construction/use must be rejected unless complete() is true.
struct Win32Operations {
    decltype(&::AcquireSRWLockExclusive) acquireLock;
    decltype(&::ReleaseSRWLockExclusive) releaseLock;
    decltype(&::GetModuleHandleExW) getModuleHandleEx;
    decltype(&::FreeLibrary) freeLibrary;
    decltype(&::GetLastError) getLastError;
    bool complete() const noexcept {
        return acquireLock && releaseLock && getModuleHandleEx && freeLibrary && getLastError;
    }
};
class Win32Platform {
    Win32Operations ops_;
    SRWLOCK gate_ = SRWLOCK_INIT;
public:
    static_assert(sizeof(void*) == 4, "AIL2 Win32 adapter is for the verified x86 target only");
    explicit Win32Platform(Win32Operations ops) noexcept : ops_(ops) {}
    Win32Platform(const Win32Platform&) = delete;
    Win32Platform& operator=(const Win32Platform&) = delete;
    void lock() noexcept { ops_.acquireLock(&gate_); }
    void unlock() noexcept { ops_.releaseLock(&gate_); }
    RetainResult retain_from_address(Word address) noexcept {
        HMODULE retained = nullptr;
        const BOOL ok = ops_.getModuleHandleEx(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(address)), &retained);
        // FROM_ADDRESS alone increments a normal, releasable loader reference.
        // No PIN and no UNCHANGED_REFCOUNT. Module identity is checked by core.
        const Word error = ok ? 0 : ops_.getLastError();
        return RetainResult{static_cast<Word>(reinterpret_cast<ULONG_PTR>(retained)), error, ok != FALSE};
    }
    ReleaseResult release_module(Word module) noexcept {
        const BOOL ok = ops_.freeLibrary(reinterpret_cast<HMODULE>(static_cast<ULONG_PTR>(module)));
        return ReleaseResult{ok ? 0 : ops_.getLastError(), ok != FALSE};
    }
};
} // namespace bf2oe_ai_session
#endif
