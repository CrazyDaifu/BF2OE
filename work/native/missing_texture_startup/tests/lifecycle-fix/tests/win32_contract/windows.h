#pragma once
// Declaration-only test shim. NOT a Windows SDK, emulator, loader or deployment
// header. Used ONLY with -m32/-ffreestanding to compile-check the injected adapter.
#include <stdint.h>
typedef unsigned long DWORD;
typedef int BOOL;
typedef uintptr_t ULONG_PTR;
typedef void* HMODULE;
typedef const wchar_t* LPCWSTR;
typedef struct _SRWLOCK { void* Ptr; } SRWLOCK;
#define SRWLOCK_INIT {0}
#define FALSE 0
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 0x00000004
#define WINAPI __attribute__((stdcall))
extern "C" void WINAPI AcquireSRWLockExclusive(SRWLOCK*);
extern "C" void WINAPI ReleaseSRWLockExclusive(SRWLOCK*);
extern "C" BOOL WINAPI GetModuleHandleExW(DWORD, LPCWSTR, HMODULE*);
extern "C" BOOL WINAPI FreeLibrary(HMODULE);
extern "C" DWORD WINAPI GetLastError();
