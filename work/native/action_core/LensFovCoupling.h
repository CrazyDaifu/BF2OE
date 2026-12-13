#pragma once
#include "LensFovPolicy.h"
#include "LensFovEpisode.h"
#include "../../../lens-mvp/source/fov_diagnostic_protocol.hpp"
namespace LensFovCoupling {
struct State {
    volatile u32 renderer,armed,player,actor,weapon,zoom,level;
    volatile u32 interval,applied,appliedInterval,appliedGetter,consumedGetter;
    volatile u32 appliedAttempt,armAttempt,armedThread,appliedPresent;
    volatile u32 appliedPolicy,appliedRatio,appliedThreshold,appliedCoefficient;
    volatile float scale,nativeRaw,outputRaw,magnification,effectiveRatio;
};
static State state={0};
static LensFovEpisode::State episode={};
static u32 learningReceipt=0,episodeCameraAttempt=0,episodeCameraAds=0;
static bf2oe_fov_diagnostic::Snapshot diagnostic{};
// Last verified actual-camera invocation, including the unarmed native window.
// Integer float payloads only; this is telemetry, never an authorization ticket.
struct CameraDiagnostic {u32 valid,ready,attempt,present,current,target,nativeDefault,scale,output;};
static CameraDiagnostic cameraDiagnostic={0};
// One actual R6 camera invocation may authorize uncoupled threshold admission.
// This is an observation, never an applied compensation or cross-ADS cache.
struct Observation {
    u32 valid,renderer,getter,player,actor,weapon,zoom,level,raw,thread,attempt,present;
    float scale;
};
static Observation observation={0};
// Read-only admission is separate from compensation authorization.
static Observation admission={0};
static volatile u32 latestActualCameraAttempt=0;
static volatile long busy;
static volatile long cameraAttempt,invalidAttempt;
static volatile long presentEpoch;
static void retirePresent() {
    __asm {
        mov ecx,offset presentEpoch
    again:
        mov eax,dword ptr[ecx]
        cmp eax,-1
        je done
        lea edx,[eax+1]
        lock cmpxchg dword ptr[ecx],edx
        jne again
    done:
    }
}
static u32 nextAttempt() {u32 result;
    __asm {
        mov ecx,offset cameraAttempt
    again:
        mov eax,dword ptr[ecx]
        cmp eax,-1
        je exhausted
        lea edx,[eax+1]
        lock cmpxchg dword ptr[ecx],edx
        jne again
        mov result,edx
        jmp done
    exhausted:
        mov result,0
    done:
    }
    return result;
}
static void invalid(u32 attempt) {
    __asm {
        mov edx,attempt
        mov ecx,offset invalidAttempt
    again:
        mov eax,dword ptr[ecx]
        cmp eax,edx
        jae done
        lock cmpxchg dword ptr[ecx],edx
        jne again
    done:
    }
}
static bool enter() {long prior;
    __asm {
        xor eax,eax
        mov edx,1
        mov ecx,offset busy
        lock cmpxchg dword ptr[ecx],edx
        mov prior,eax
    }
    return prior==0;
}
static void leave() {
    __asm {
        mov ecx,offset busy
        xor eax,eax
        xchg dword ptr[ecx],eax
    }
}
static void clear() {cameraDiagnostic.valid=cameraDiagnostic.ready=0;diagnostic.phase=bf2oe_fov_diagnostic::Idle;diagnostic.reason=bf2oe_fov_diagnostic::ExplicitClear;diagnostic.mappedPermille=0;state.armed=state.applied=0;state.player=state.actor=state.weapon=state.zoom=state.level=0;state.effectiveRatio=1.0f;observation.valid=0;}
}
extern "C" int __cdecl BF2OELensEffectControl(int,u32,u32,u32);
extern "C" u32 __cdecl BF2OELensCameraMap(void*,u32,u32,u32);
extern "C" void __cdecl BF2OELensFovRendererAttach(void*,u32);
