#pragma once
// EXE:X544 / Q-A24 B420 STATIC window 453393: 8B10 51 8BC8.
// Replay MOV EDX,[EAX]; PUSH ECX; MOV ECX,EAX and resume at the unchanged
// 453398 CALL [EDX+18]. M7 can transform only that outgoing float after exact
// R6/local/ADS admission; GPR, native flags and FPU state remain preserved.
#include "LensFovCoupling.h"
namespace LensCameraReceiverProbe {
struct Trace {
    volatile u32 serial, receiver, vptr, slot18, rawBits, thread;
};
static Trace trace = {0};
static volatile long busy;
static bool enter() {
    long before;
    __asm {
        xor eax,eax
        mov edx,1
        mov ecx,offset busy
        lock cmpxchg dword ptr[ecx],edx
        mov before,eax
    }
    return before == 0;
}
static void leave() {
    __asm {
        mov ecx,offset busy
        xor eax,eax
        xchg dword ptr[ecx],eax
    }
}
}
extern "C" void __cdecl BF2OELensCameraReceiverObserve(
        void* receiver, u32 vptr, u32 slot18, u32 rawBits) {
    if (!BF2OELensMagnificationPrototypeEnabled() || !LensCameraReceiverProbe::enter()) return;
    auto& trace = LensCameraReceiverProbe::trace;
    if (trace.serial != 0xffffffffu) {
        typedef u32 (__stdcall* ThreadId)();
        const u32 thread = (*engine<ThreadId*>(0x87f104))(); // Existing B420 GetCurrentThreadId IAT.
        trace.receiver = (u32)receiver; trace.vptr = vptr;
        trace.slot18 = slot18; trace.rawBits = rawBits; trace.thread = thread;
        ++trace.serial; // Saturate, never wrap into a misleading fresh sequence.
    }
    LensCameraReceiverProbe::leave();
}
extern "C" __declspec(naked) void BF2OELensCameraReceiverHook() {
    __asm {
        // Original displaced instructions, including the actual outgoing stack word.
        mov edx,dword ptr[eax]
        push ecx
        mov ecx,eax
        pushfd
        pushad
        mov edi,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        // pushad frame: ECX+24, EDX+20; original outgoing argument is +36.
        push dword ptr[edi+36]
        mov eax,dword ptr[edi+20]
        push dword ptr[eax+18h]
        push eax
        push dword ptr[edi+24]
        call BF2OELensCameraReceiverObserve
        add esp,16
        push dword ptr[edi+36]
        mov eax,dword ptr[edi+20]
        push dword ptr[eax+18h]
        push eax
        push dword ptr[edi+24]
        call BF2OELensCameraMap
        add esp,16
        mov dword ptr[edi+36],eax
        fxrstor [esp]
        mov esp,edi
        popad
        popfd
        // ASLR-aware continuation without changing GPRs, flags or native ESP.
        push eax
        mov eax,fs:[30h]
        mov eax,dword ptr[eax+8]
        lea eax,[eax+53398h]
        xchg eax,dword ptr[esp]
        ret
    }
}
