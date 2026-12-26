#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

namespace bf2oe_missing_texture_startup {
    bool rendererReadRange(void* module,const void* address,unsigned bytes);
}

namespace bf2oe_missing_texture {
// Borrowed function addresses, copied by value before installation. No imports,
// callbacks into a temporary object, DLL owner, ReShade SDK or CRT lifetime.
struct PlatformOps {
    DWORD size;
    decltype(&GetModuleFileNameW) GetModuleFileNameW;
    decltype(&GetCurrentProcessId) GetCurrentProcessId;
    decltype(&GetLastError) GetLastError;
    decltype(&GetCurrentProcess) GetCurrentProcess;
    decltype(&CreateFileW) CreateFileW;
    decltype(&WriteFile) WriteFile;
    decltype(&CloseHandle) CloseHandle;
    decltype(&LockFileEx) LockFileEx;
    decltype(&UnlockFileEx) UnlockFileEx;
    decltype(&SetFilePointerEx) SetFilePointerEx;
    decltype(&SetEndOfFile) SetEndOfFile;
    decltype(&AcquireSRWLockExclusive) AcquireSRWLockExclusive;
    decltype(&ReleaseSRWLockExclusive) ReleaseSRWLockExclusive;
    decltype(&GetProcessHeap) GetProcessHeap;
    decltype(&HeapAlloc) HeapAlloc;
    decltype(&HeapFree) HeapFree;
    decltype(&MultiByteToWideChar) MultiByteToWideChar;
    decltype(&CreateThread) CreateThread;
    decltype(&MessageBoxW) MessageBoxW;
    decltype(&OutputDebugStringA) OutputDebugStringA;
    decltype(&VirtualAlloc) VirtualAlloc;
    decltype(&VirtualFree) VirtualFree;
    decltype(&VirtualProtect) VirtualProtect;
    decltype(&FlushInstructionCache) FlushInstructionCache;
};
struct Stats {
    DWORD abi,size,installed,misses,selected,prepared,committed,
          rejectedContext,prepareFailures,lastHRESULT;
};
static_assert(sizeof(PlatformOps)==100,"PlatformOps is size plus twenty-four x86 function pointers");
static_assert(sizeof(Stats)==40,"Missing texture Stats ABI1 remains forty bytes");
}

// Ordinary caller only, after RendDX9 loading and before texture loader execution.
// mainModule is the permanent main EXE. platform must be fully resolved; copied
// once. null renderer does not consume the installation attempt. Other attempted
// failures are terminal. FALSE after publication does not release its thunk.
extern "C" BOOL __cdecl BF2OEMissingTextureInitialize(HMODULE rendererModule,
    const bf2oe_missing_texture::PlatformOps* platform,HMODULE mainModule);
// 0 waiting, 1 installing, 2 rejected, 3 active, 4 published/unconfirmed.
extern "C" DWORD __cdecl BF2OEMissingTextureInstallationState();
extern "C" BOOL __cdecl BF2OEMissingTextureGetStats(bf2oe_missing_texture::Stats* output,DWORD size);
