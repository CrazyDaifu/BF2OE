#pragma once
#include "NativeTransitionEnvelope.h"

extern "C" long __cdecl _InterlockedIncrement(long volatile*);
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
extern "C" long __cdecl _InterlockedExchange(long volatile*,long);
extern "C" void __cdecl _ReadWriteBarrier();
#pragma intrinsic(_InterlockedIncrement,_InterlockedCompareExchange,_InterlockedExchange,_ReadWriteBarrier)

// Independent read-only diagnostic block. It does not reinterpret MotionABI4.
// sequence brackets the last sample snapshot; counters are separate atomics.
struct NativeTransitionDebugData {
    unsigned int magic,version,bytes;
    volatile unsigned int mode,eligible,applied,bypass,invalid,reentry;
    volatile unsigned int context,instance,bundle,baseBits,effectiveBits,projectedBits,sequence;
};
static_assert(sizeof(NativeTransitionDebugData)==64,"native transition debug ABI");
extern "C" volatile NativeTransitionDebugData NativeTransitionDebug={0x3154444eu,1,64};

// Runtime policy for the first native-weight candidate. The caller must prove
// that this sampler invocation belongs to its currently admitted local 1P
// context. This header does not infer instance ownership from a thread or from
// a previous context, and it does not write the instance's +0x28 field.
namespace NativeTransitionRuntime {
enum Decision {Bypass=0,Applied=1,Invalid=2};
static bool OrdinarySquareConsistent(float base,float effective) {
    // The updater stores the base to float, but may square the still-live
    // extended-precision x87 value. Bound that original value by the double
    // midpoints to the adjacent positive floats; do not require bit equality
    // with a fresh square of the rounded float base.
    union FloatWord {float value;unsigned int bits;} previous,next;
    previous.value=base;next.value=base;
    --previous.bits;++next.bits;
    const double low=((double)previous.value+(double)base)*0.5;
    const double high=((double)base+(double)next.value)*0.5;
    const float minimum=(float)(low*low),maximum=(float)(high*high);
    return effective>=minimum&&effective<=maximum;
}
static float SelectWeight(float nativeBase, float nativeEffective,
                          bool enabled, bool localApplyScope,
                          unsigned int useSpeedAsTime,
                          unsigned int abruptPlayback,
                          unsigned int* decision=0) {
    if(decision)*decision=Bypass;
    if (!enabled || !localApplyScope || useSpeedAsTime || abruptPlayback)
        return nativeEffective;

    if(!(nativeBase>=0.0f&&nativeBase<=1.0f) ||
       !(nativeEffective>=0.0f&&nativeEffective<=1.0f)) {
        if(decision)*decision=Invalid;
        return nativeEffective;
    }

    // Keep exact native zero/full and unsupported effective values. Only the
    // ordinary fade's interior is eligible. The native caller continues to
    // own application-class gates, instance multipliers, event sample factors,
    // list lifetime, and timing. No authored fade duration is replaced.
    if (!(nativeEffective > 0.0f && nativeEffective < 1.0f) ||
        !(nativeBase > 0.0f && nativeBase < 1.0f))
        return nativeEffective;
    if(!OrdinarySquareConsistent(nativeBase,nativeEffective))return nativeEffective;

    float projected = nativeEffective;
    if(!NativeTransitionEnvelope::Project(nativeBase,projected)) {
        if(decision)*decision=Invalid;
        return nativeEffective;
    }
    if(decision)*decision=Applied;
    return projected;
}
static volatile long snapshotBusy=0;
static unsigned int FloatBits(float value) {
    union Bits {float value;unsigned int bits;} result;
    result.value=value;return result.bits;
}
static void RecordSample(unsigned int mode,void* context,void* instance,void* bundle,
                         float base,float effective,float projected,unsigned int decision) {
    NativeTransitionDebug.mode=mode;
    _InterlockedIncrement((volatile long*)&NativeTransitionDebug.eligible);
    volatile unsigned int* count=decision==Applied?&NativeTransitionDebug.applied:
                                 decision==Invalid?&NativeTransitionDebug.invalid:
                                                   &NativeTransitionDebug.bypass;
    _InterlockedIncrement((volatile long*)count);
    if(_InterlockedCompareExchange(&snapshotBusy,1,0))return;
    ++NativeTransitionDebug.sequence;_ReadWriteBarrier();
    NativeTransitionDebug.context=(unsigned int)context;
    NativeTransitionDebug.instance=(unsigned int)instance;
    NativeTransitionDebug.bundle=(unsigned int)bundle;
    NativeTransitionDebug.baseBits=FloatBits(base);
    NativeTransitionDebug.effectiveBits=FloatBits(effective);
    NativeTransitionDebug.projectedBits=FloatBits(projected);
    _ReadWriteBarrier();++NativeTransitionDebug.sequence;
    _InterlockedExchange(&snapshotBusy,0);
}
static void RecordReentry() {
    _InterlockedIncrement((volatile long*)&NativeTransitionDebug.reentry);
}
}
