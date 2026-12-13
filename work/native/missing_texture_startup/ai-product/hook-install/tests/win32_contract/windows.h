#pragma once
// Declaration-only x86 contract shim, NOT a Windows SDK or execution environment.
#include <stdint.h>
#include <stddef.h>
#define WINAPI __attribute__((stdcall))
#define __cdecl __attribute__((cdecl))
#define __fastcall __attribute__((fastcall))
#define __thiscall __attribute__((thiscall))
typedef int32_t LONG;typedef uint32_t DWORD;typedef int BOOL;typedef uint16_t WORD;
typedef uintptr_t ULONG_PTR;typedef void* HANDLE;
#define FALSE 0
#define PAGE_NOACCESS 0x01
#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
#define PAGE_WRITECOPY 0x08
#define PAGE_EXECUTE 0x10
#define PAGE_EXECUTE_READ 0x20
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_EXECUTE_WRITECOPY 0x80
#define PAGE_GUARD 0x100
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define ERROR_GEN_FAILURE 31
#define ERROR_INVALID_DATA 13
#define ERROR_INVALID_ADDRESS 487
#define IMAGE_DOS_SIGNATURE 0x5a4d
#define IMAGE_NT_SIGNATURE 0x00004550
#define IMAGE_FILE_MACHINE_I386 0x014c
#define IMAGE_NT_OPTIONAL_HDR32_MAGIC 0x10b
struct MEMORY_BASIC_INFORMATION {void* BaseAddress;void* AllocationBase;DWORD AllocationProtect;size_t RegionSize;DWORD State;DWORD Protect;DWORD Type;};
struct IMAGE_DOS_HEADER {WORD e_magic;unsigned char reserved[58];int32_t e_lfanew;};
struct IMAGE_FILE_HEADER {WORD Machine,NumberOfSections;DWORD TimeDateStamp,PointerToSymbolTable,NumberOfSymbols;WORD SizeOfOptionalHeader,Characteristics;};
struct IMAGE_OPTIONAL_HEADER32 {
 WORD Magic;unsigned char linker[2];DWORD SizeOfCode,SizeOfInitializedData,SizeOfUninitializedData,AddressOfEntryPoint,BaseOfCode,BaseOfData,ImageBase;
 DWORD SectionAlignment,FileAlignment;unsigned char versions[12];DWORD Win32VersionValue,SizeOfImage,SizeOfHeaders,CheckSum;unsigned char rest[156];
};
struct IMAGE_NT_HEADERS32 {DWORD Signature;IMAGE_FILE_HEADER FileHeader;IMAGE_OPTIONAL_HEADER32 OptionalHeader;};
static_assert(sizeof(IMAGE_OPTIONAL_HEADER32)==224,"shim opt layout");
extern "C" void* WINAPI VirtualAlloc(void*,size_t,DWORD,DWORD);
extern "C" BOOL WINAPI VirtualFree(void*,size_t,DWORD);
extern "C" BOOL WINAPI VirtualProtect(void*,size_t,DWORD,DWORD*);
extern "C" size_t WINAPI VirtualQuery(const void*,MEMORY_BASIC_INFORMATION*,size_t);
extern "C" BOOL WINAPI FlushInstructionCache(HANDLE,const void*,size_t);
extern "C" HANDLE WINAPI GetCurrentProcess();
extern "C" DWORD WINAPI GetLastError();
