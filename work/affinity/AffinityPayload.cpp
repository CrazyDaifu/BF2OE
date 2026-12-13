// EXE-only isolated R1: bind only the dynamically selected AI service call.
// The bridge replaces FSTP qword [esp] + CALL [edx+14], not CF470.
// No process/thread CPU Set assignments. Original target is invoked once.

typedef unsigned int u32;
typedef unsigned char u8;
typedef void* HMODULE;
typedef void* HANDLE;
extern "C" int _fltused = 0;

extern "C" unsigned long __readfsdword(unsigned long);
#pragma intrinsic(__readfsdword)

extern "C" long _InterlockedIncrement(volatile long* value);
extern "C" long _InterlockedCompareExchange(volatile long* destination,
                                             long exchange,
                                             long comparand);
extern "C" long _InterlockedExchange(volatile long* destination, long value);
#pragma intrinsic(_InterlockedIncrement)
#pragma intrinsic(_InterlockedCompareExchange)
#pragma intrinsic(_InterlockedExchange)

typedef HMODULE (__stdcall *GetModuleHandleAFn)(const char* name);
typedef void* (__stdcall *GetProcAddressFn)(HMODULE module, const char* name);
typedef HANDLE (__stdcall *GetCurrentThreadFn)();
typedef u32 (__stdcall *SetThreadAffinityMaskFn)(HANDLE thread, u32 mask);
typedef u32 (__stdcall *GetCurrentProcessorNumberFn)();
typedef HANDLE (__stdcall *GetCurrentProcessFn)();
typedef int (__stdcall *GetProcessAffinityMaskFn)(HANDLE process, u32* processMask, u32* systemMask);
typedef u8 (__thiscall *OriginalUpdateFn)(void* self, double delta);
typedef int (__stdcall *CpuGetGroupsFn)(HANDLE,unsigned short*,unsigned short*);

struct AffinityTrace {
    u32 magic;
    volatile u32 attempts;
    volatile u32 affinitySuccesses;
    volatile u32 affinityFailures;
    volatile u32 resolverFailures;
    u32 targetMask;
    volatile u32 firstPreviousMask;
    volatile u32 firstCpuBefore;
    volatile u32 firstCpuBound;
    volatile u32 firstCpuAfterCall;
    volatile u32 sampleState;
    volatile u32 completed;
    volatile u32 cpuBoundMismatches;
    volatile u32 cpuAfterCallMismatches;
    volatile u32 cpuBoundQueryFailures;
    volatile u32 cpuAfterCallQueryFailures;
};

extern "C" volatile AffinityTrace AffinityTraceData = {
    0x30504941, 0, 0, 0, 0, 0x2, 0,
    0xffffffff, 0xffffffff, 0xffffffff, 0, 0, 0, 0, 0, 0
};
typedef char AffinityTraceMustBe64Bytes[sizeof(AffinityTrace) == 64 ? 1 : -1];

static volatile u32 cachedSetThreadAffinityMask;
static volatile u32 cachedGetCurrentProcessorNumber;

static u32 image_base() {
    return *(u32*)(__readfsdword(0x30) + 8);
}

static u32 resolve_kernel32_export(const char* name) {
#ifdef AI_SCOPED_TEST
    extern u32 AiTestResolve(const char*);
    return AiTestResolve(name);
#else
    const u32 base = image_base();
    // These IAT RVAs are verified against the exact source image hash by the
    // builder. The payload intentionally adds no DLL imports.
    GetModuleHandleAFn getModule = *(GetModuleHandleAFn*)(base + 0x47f148);
    GetProcAddressFn getProc = *(GetProcAddressFn*)(base + 0x47f14c);
    if (!getModule || !getProc) return 0;
    HMODULE kernel32 = getModule("kernel32.dll");
    if (!kernel32) return 0;
    return (u32)getProc(kernel32, name);
#endif
}

#include "GroupPolicy.h"
extern "C" GroupTrace AffinityGroupTraceData={0x31505247,0,0xffff,0xffff};
#include "AffinityRestore.h"
extern "C" RecoveryTrace AffinityRecoveryTraceData={0x32524341,0,0,0};
struct CpuAvoidTrace {u32 magic;volatile long once;volatile u32 status;u32 targetId;u32 excludedCount;u32 proposedCount;u32 readbackCount;u32 version;};
// Compatibility diagnostic shape only. Status 10 = intentionally disabled.
extern "C" CpuAvoidTrace CpuAvoidTraceData={0x31535043,2,10,0,0,0,0,1};
struct ScopedPolicyTrace {u32 magic;volatile u32 firstCallee;volatile u32 externalRestrictionSkips;volatile u32 alreadyBoundSkips;};
extern "C" ScopedPolicyTrace ScopedPolicyTraceData={0x31534341,0,0,0};

static SetThreadAffinityMaskFn resolve_affinity_api() {
    u32 cached = cachedSetThreadAffinityMask;
    if (cached) return (SetThreadAffinityMaskFn)cached;
    u32 resolved = resolve_kernel32_export("SetThreadAffinityMask");
    if (!resolved) return 0;
    long prior = _InterlockedCompareExchange(
        (volatile long*)&cachedSetThreadAffinityMask, (long)resolved, 0);
    return (SetThreadAffinityMaskFn)(prior ? (u32)prior : resolved);
}

static GetCurrentProcessorNumberFn resolve_cpu_api() {
    u32 cached = cachedGetCurrentProcessorNumber;
    if (cached) return (GetCurrentProcessorNumberFn)cached;
    u32 resolved = resolve_kernel32_export("GetCurrentProcessorNumber");
    if (!resolved) return 0;
    long prior = _InterlockedCompareExchange(
        (volatile long*)&cachedGetCurrentProcessorNumber, (long)resolved, 0);
    return (GetCurrentProcessorNumberFn)(prior ? (u32)prior : resolved);
}

extern "C" u8 __fastcall AiScopedWrapper(void* self, u32 callee, double delta) {
    _InterlockedIncrement((volatile long*)&AffinityTraceData.attempts);
#ifdef AI_SCOPED_TEST
    extern HANDLE __stdcall AiTestGetCurrentThread();
    GetCurrentThreadFn getCurrentThread=AiTestGetCurrentThread;
#else
    const u32 base = image_base();
    GetCurrentThreadFn getCurrentThread =
        *(GetCurrentThreadFn*)(base + 0x47f180);
#endif
    OriginalUpdateFn original = (OriginalUpdateFn)callee;
    _InterlockedCompareExchange((volatile long*)&ScopedPolicyTraceData.firstCallee,(long)callee,0);
    if(AffinityRecoveryTraceData.disabled){const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;}
    if (!getCurrentThread || !original) {
        _InterlockedIncrement((volatile long*)&AffinityTraceData.resolverFailures);
        const u8 result = original ? original(self, delta) : 0;
        _InterlockedIncrement((volatile long*)&AffinityTraceData.completed);
        return result;
    }

    SetThreadAffinityMaskFn setAffinity = resolve_affinity_api();
    if (!setAffinity) {
        _InterlockedIncrement((volatile long*)&AffinityTraceData.resolverFailures);
        const u8 result = original(self, delta);
        _InterlockedIncrement((volatile long*)&AffinityTraceData.completed);
        return result;
    }
    HANDLE thread = getCurrentThread();
    if (!thread) {
        _InterlockedIncrement((volatile long*)&AffinityTraceData.resolverFailures);
        const u8 result = original(self, delta);
        _InterlockedIncrement((volatile long*)&AffinityTraceData.completed);
        return result;
    }

    static GetProcessorExFn getProcessorEx=0;
    if(!getProcessorEx)getProcessorEx=(GetProcessorExFn)resolve_kernel32_export("GetCurrentProcessorNumberEx");
    if(!getProcessorEx){AffinityGroupTraceData.status=4;AffinityRecoveryTraceData.disabled=1;const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;}
    ProcessorNumber before;getProcessorEx(&before);
    static GetThreadGroupFn getThreadGroup=0;
    if(!getThreadGroup)getThreadGroup=(GetThreadGroupFn)resolve_kernel32_export("GetThreadGroupAffinity");
    ThreadGroupAffinity threadGroup={0,0xffff,{0,0,0}};
    if(!getThreadGroup||!getThreadGroup(thread,&threadGroup)){AffinityGroupTraceData.status=4;AffinityRecoveryTraceData.disabled=1;const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;}
    // Do not override a pre-existing hard affinity that excludes the target.
    if(!(threadGroup.mask&AffinityTraceData.targetMask)){
        _InterlockedIncrement((volatile long*)&ScopedPolicyTraceData.externalRestrictionSkips);
        const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;
    }
    if(AffinityGroupTraceData.status==0){
        CpuGetGroupsFn groups=(CpuGetGroupsFn)resolve_kernel32_export("GetProcessGroupAffinity");
        if(!GroupAllowed(groups,(HANDLE)-1,before,AffinityGroupTraceData,threadGroup.group))AffinityRecoveryTraceData.disabled=1;
    }
    if(before.group!=0||threadGroup.group!=0){AffinityGroupTraceData.threadGroup=threadGroup.group;AffinityGroupTraceData.status=3;AffinityRecoveryTraceData.disabled=1;}
    if(AffinityRecoveryTraceData.disabled){const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;}
    if(threadGroup.mask==AffinityTraceData.targetMask){
        _InterlockedIncrement((volatile long*)&ScopedPolicyTraceData.alreadyBoundSkips);
        const u8 result=original(self,delta);_InterlockedIncrement((volatile long*)&AffinityTraceData.completed);return result;
    }

    GetCurrentProcessorNumberFn getCpu = resolve_cpu_api();
    const u32 cpuBefore = getCpu ? getCpu() : 0xffffffff;
    const u32 previousMask = setAffinity(thread, AffinityTraceData.targetMask);
    if (!previousMask) {
        _InterlockedIncrement((volatile long*)&AffinityTraceData.affinityFailures);
        const u8 result = original(self, delta);
        _InterlockedIncrement((volatile long*)&AffinityTraceData.completed);
        return result;
    }
    _InterlockedIncrement((volatile long*)&AffinityTraceData.affinitySuccesses);

    const u32 cpuBound = getCpu ? getCpu() : 0xffffffff;
    if (!getCpu)
        _InterlockedIncrement((volatile long*)&AffinityTraceData.cpuBoundQueryFailures);
    else if (cpuBound != 1)
        _InterlockedIncrement((volatile long*)&AffinityTraceData.cpuBoundMismatches);

    const bool capture = _InterlockedCompareExchange(
        (volatile long*)&AffinityTraceData.sampleState, 1, 0) == 0;
    if (capture) {
        AffinityTraceData.firstPreviousMask = previousMask;
        AffinityTraceData.firstCpuBefore = cpuBefore;
        AffinityTraceData.firstCpuBound = cpuBound;
    }

    const u8 result = original(self, delta);
    const u32 cpuAfterCall = getCpu ? getCpu() : 0xffffffff;
    if (!getCpu)
        _InterlockedIncrement((volatile long*)&AffinityTraceData.cpuAfterCallQueryFailures);
    else if (cpuAfterCall != 1)
        _InterlockedIncrement((volatile long*)&AffinityTraceData.cpuAfterCallMismatches);
    if (capture) {
        AffinityTraceData.firstCpuAfterCall = cpuAfterCall;
        _InterlockedExchange((volatile long*)&AffinityTraceData.sampleState, 2);
    }
    static GetProcessAffinityMaskFn getMasks=0;
    if(!getMasks)getMasks=(GetProcessAffinityMaskFn)resolve_kernel32_export("GetProcessAffinityMask");
    const bool restored=RestoreAffinity(setAffinity,getMasks,(HANDLE)-1,thread,previousMask,AffinityRecoveryTraceData);
    if (!restored) {
        _InterlockedIncrement((volatile long*)&AffinityTraceData.affinityFailures);
    }
    _InterlockedIncrement((volatile long*)&AffinityTraceData.completed);
    return result;
}

// At entry, CALL added a return address above the existing eight-byte argument
// reservation. Materialize the original ST0 into that reservation, capture the
// current virtual target in EDX, and tail-transfer to fastcall (ECX=self, EDX=target).
// Its RET 8 removes the original argument and returns to the patched NOP.
extern "C" __declspec(naked) void __cdecl AffinityWrapper() {
    __asm {
        fstp qword ptr [esp+4]
        mov edx,dword ptr [edx+14h]
        jmp AiScopedWrapper
    }
}

extern "C" void PayloadEntry() {}
