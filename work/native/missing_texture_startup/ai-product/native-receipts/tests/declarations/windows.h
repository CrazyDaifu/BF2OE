#pragma once
// Declaration-only Linux compile fixture: not a Windows SDK or execution shim.
#include <stdint.h>
typedef uint32_t DWORD;
typedef int BOOL;
typedef uintptr_t ULONG_PTR;
typedef void* HMODULE;
typedef const wchar_t* LPCWSTR;
typedef const char* LPCSTR;
#define __cdecl __attribute__((cdecl))
#define __thiscall __attribute__((thiscall))
#define __fastcall __attribute__((fastcall))
#define __declspec(x) __attribute__((x))
#define WINAPI __attribute__((stdcall))
typedef intptr_t (WINAPI* FARPROC)();
#define ERROR_SUCCESS 0
#define ERROR_MOD_NOT_FOUND 126
#define ERROR_INVALID_DLL 1154
#define ERROR_INVALID_STATE 5023
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
extern "C" BOOL WINAPI FreeLibrary(HMODULE);
extern "C" BOOL WINAPI GetModuleHandleExW(DWORD,LPCWSTR,HMODULE*);
extern "C" DWORD WINAPI GetLastError();
extern "C" void WINAPI SetLastError(DWORD);
typedef uint32_t ULONG;
typedef int32_t LONG;
typedef unsigned char BYTE;
typedef wchar_t WCHAR;
typedef void* HANDLE;
typedef struct _SRWLOCK { void* Ptr; } SRWLOCK;
#define SRWLOCK_INIT {0}
#define FALSE 0
#define TRUE 1
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define WAIT_TIMEOUT 258
#define WAIT_OBJECT_0 0
#define SYNCHRONIZE 0x100000
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#define ERROR_PIPE_CONNECTED 535
#define GENERIC_WRITE 0x40000000
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define PIPE_ACCESS_DUPLEX 3
#define FILE_FLAG_FIRST_PIPE_INSTANCE 0x80000
#define PIPE_TYPE_MESSAGE 4
#define PIPE_READMODE_MESSAGE 2
#define PIPE_REJECT_REMOTE_CLIENTS 8
#define CREATE_NO_WINDOW 0x8000000
#define align(n) aligned(n)
typedef struct _FILETIME { DWORD dwLowDateTime,dwHighDateTime; } FILETIME;
typedef struct _STARTUPINFOW { DWORD cb; } STARTUPINFOW; // only member accessed in contract test
struct PROCESS_INFORMATION { HANDLE hProcess,hThread; DWORD dwProcessId,dwThreadId; };
struct SECURITY_ATTRIBUTES;
struct OVERLAPPED;
struct MEMORY_BASIC_INFORMATION;
typedef DWORD (WINAPI* LPTHREAD_START_ROUTINE)(void*);
extern "C" {
void WINAPI AcquireSRWLockExclusive(SRWLOCK*);
void WINAPI ReleaseSRWLockExclusive(SRWLOCK*);
HANDLE WINAPI OpenProcess(DWORD,BOOL,DWORD);
DWORD WINAPI GetProcessId(HANDLE);
BOOL WINAPI GetProcessTimes(HANDLE,FILETIME*,FILETIME*,FILETIME*,FILETIME*);
HANDLE WINAPI GetCurrentProcess();
DWORD WINAPI GetCurrentProcessId();
DWORD WINAPI WaitForSingleObject(HANDLE,DWORD);
BOOL WINAPI CloseHandle(HANDLE);
HANDLE WINAPI CreateNamedPipeW(LPCWSTR,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,SECURITY_ATTRIBUTES*);
BOOL WINAPI ConnectNamedPipe(HANDLE,OVERLAPPED*);
BOOL WINAPI DisconnectNamedPipe(HANDLE);
BOOL WINAPI GetNamedPipeClientProcessId(HANDLE,ULONG*);
BOOL WINAPI GetNamedPipeServerProcessId(HANDLE,ULONG*);
HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,SECURITY_ATTRIBUTES*,DWORD,DWORD,HANDLE);
BOOL WINAPI ReadFile(HANDLE,void*,DWORD,DWORD*,OVERLAPPED*);
BOOL WINAPI WriteFile(HANDLE,const void*,DWORD,DWORD*,OVERLAPPED*);
HANDLE WINAPI CreateThread(SECURITY_ATTRIBUTES*,__SIZE_TYPE__,LPTHREAD_START_ROUTINE,void*,DWORD,DWORD*);
HANDLE WINAPI CreateEventW(SECURITY_ATTRIBUTES*,BOOL,BOOL,LPCWSTR);
BOOL WINAPI SetEvent(HANDLE);
BOOL WINAPI CreateProcessW(LPCWSTR,WCHAR*,SECURITY_ATTRIBUTES*,SECURITY_ATTRIBUTES*,BOOL,DWORD,void*,LPCWSTR,STARTUPINFOW*,PROCESS_INFORMATION*);
void WINAPI OutputDebugStringA(LPCSTR);
void* WINAPI VirtualAlloc(void*,__SIZE_TYPE__,DWORD,DWORD);
BOOL WINAPI VirtualFree(void*,__SIZE_TYPE__,DWORD);
__SIZE_TYPE__ WINAPI VirtualQuery(const void*,MEMORY_BASIC_INFORMATION*,__SIZE_TYPE__);
BOOL WINAPI VirtualProtect(void*,__SIZE_TYPE__,DWORD,DWORD*);
BOOL WINAPI FlushInstructionCache(HANDLE,const void*,__SIZE_TYPE__);
}
extern "C" BOOL WINAPI FlushFileBuffers(HANDLE);
typedef uint64_t ULONGLONG;
#define GENERIC_READ 0x80000000
#define ERROR_PIPE_BUSY 231
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_SEM_TIMEOUT 121
extern "C" DWORD WINAPI GetEnvironmentVariableA(LPCSTR,char*,DWORD);
extern "C" DWORD WINAPI GetEnvironmentVariableW(LPCWSTR,WCHAR*,DWORD);
extern "C" ULONGLONG WINAPI GetTickCount64();
extern "C" BOOL WINAPI WaitNamedPipeW(LPCWSTR,DWORD);
extern "C" void WINAPI Sleep(DWORD);
