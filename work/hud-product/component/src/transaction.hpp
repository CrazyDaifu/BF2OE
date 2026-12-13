#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
namespace hudtx {
constexpr DWORD kVersion=3, kMaxPatches=8, kMaxRanges=16;
enum class Op : LONG { Install=1, Remove=2 };
enum class State : LONG { Idle, Prepared, Installed, Busy, Error, Poisoned };
struct Patch { BYTE* address; DWORD length; BYTE original[8], replacement[8]; };
struct Range { DWORD begin,end; };
struct Plan { DWORD count; Patch patches[kMaxPatches]; DWORD rangeCount; Range ranges[kMaxRanges]; };
struct Counters { volatile LONG* activeHooks; volatile LONG* cacheLive; volatile LONG* authority; volatile LONG* activeExports; };
// All handles below are TARGET handles. Loader must DuplicateHandle, never use directly.
struct Status {
 DWORD size,version; volatile LONG state,error,epoch,completedEpoch,installed;
 DWORD workerId; HANDLE ready,go,done,cancel,ack;
 Counters counters; Plan plan;
};
// Call outside DllMain. DLL intentionally remains pinned until process exit.
DWORD Initialize(Counters counters);
DWORD Prepare(Op operation,const Plan* installPlan);
const Status* GetStatus();
}
