#pragma once
#include <intrin.h>

// B420 checkSoldierVsMesh, one complete 5/3/1 sphere-probe batch. The host
// writes only enabled and armGeneration while enabled==0, then enables last.
// TSC elapsed includes scheduling and a small fixed bridge cost; never CPU time.
// Candidate-face counts are deliberately absent: contacts are output lengths.
struct CollisionBatchMetricsWide { u32 low,high; };
struct CollisionBatchMetricsBin {
    u32 eligible,samples;
    CollisionBatchMetricsWide ticksSum,ticksMin,ticksMax,contactSum;
    u32 zeroContacts,histogram[16],reserved;
};
struct CollisionBatchMetricsBlock {
    u32 magic,version,bytes,revision;
    u32 enabled,ownerTid,status,sampleMask;
    u32 lostActive,unmatchedEnd,migrated,backwards;
    u32 invalidContacts,armGeneration,reserved0,reserved1;
    CollisionBatchMetricsBin bins[4]; // actual probe counts: 1,3,5,other
};
static_assert(sizeof(CollisionBatchMetricsBin)==112,"collision metrics bin ABI");
static_assert(sizeof(CollisionBatchMetricsBlock)==512,"collision metrics ABI");
extern "C" volatile CollisionBatchMetricsBlock CollisionBatchMetrics={
    0x314d4243u,1u,512u,0u,0u,0u,0u,63u
};

// No engine/object/mesh/array dereferences: only this private state and the
// already-live caller stack descriptors are read. Non-owner threads never write.
static volatile u32 CollisionBatchMetricsActiveFrame;
namespace collision_batch_metrics {
static u32 activeTid,activeGeneration,activeBin,startLow,startHigh,startAux;
}
#include "collision_candidate_metrics.hpp"
namespace collision_batch_metrics {
static u32 randomState=0xa341316cu;
static void writeBegin() { ++CollisionBatchMetrics.revision;_ReadWriteBarrier(); }
static void writeEnd() { _ReadWriteBarrier();++CollisionBatchMetrics.revision; }
static void add(volatile CollisionBatchMetricsWide& value,u32 low,u32 high=0) {
    const u32 previous=value.low;
    value.low=previous+low;
    value.high=value.high+high+(value.low<previous?1u:0u);
}
static bool less(u32 low,u32 high,const volatile CollisionBatchMetricsWide& b) {
    return high<b.high||(high==b.high&&low<b.low);
}
static bool greater(u32 low,u32 high,const volatile CollisionBatchMetricsWide& b) {
    return high>b.high||(high==b.high&&low>b.low);
}
static u32 index(u32 count) { return count==1u?0u:count==3u?1u:count==5u?2u:3u; }
static u32 clockSupport() {
    int cpu[4];
    __cpuid(cpu,0);
    if(static_cast<u32>(cpu[0])<1u)return 2u;
    __cpuid(cpu,1);
    if((static_cast<u32>(cpu[3])&0x04000010u)!=0x04000010u)return 2u;
    __cpuid(cpu,static_cast<int>(0x80000000u));
    if(static_cast<u32>(cpu[0])<0x80000007u)return 2u;
    __cpuid(cpu,static_cast<int>(0x80000001u));
    if(!(static_cast<u32>(cpu[3])&0x08000000u))return 2u;
    __cpuid(cpu,static_cast<int>(0x80000007u));
    return (static_cast<u32>(cpu[3])&0x100u)?1u:2u;
}
static __declspec(noinline) void __fastcall begin(u32 frame,u32 count) {
    if(CollisionBatchMetrics.enabled!=1u)return;
    const u32 tid=__readfsdword(0x24);
    if(CollisionBatchMetrics.ownerTid!=tid) {
        if(CollisionBatchMetrics.ownerTid||
           static_cast<u32>(_InterlockedCompareExchange(
             reinterpret_cast<volatile long*>(&CollisionBatchMetrics.ownerTid),
             static_cast<long>(tid),0))!=0u)return;
    }
    writeBegin();
    if(!CollisionBatchMetrics.status)CollisionBatchMetrics.status=clockSupport();
    const u32 nested=CollisionBatchMetricsActiveFrame?1u:0u;
    if(nested) {
        ++CollisionBatchMetrics.lostActive;
        if(activeBin==2u&&activeGeneration==CollisionBatchMetrics.armGeneration)
            collision_candidate_metrics::lost(activeGeneration);
    }
    CollisionBatchMetricsActiveFrame=0;
    const u32 bin=index(count);
    ++CollisionBatchMetrics.bins[bin].eligible;
    u32 next=randomState;
    next^=next<<13;next^=next>>17;next^=next<<5;
    randomState=next;
    const bool sample=(next&63u)==0u&&CollisionBatchMetrics.status==1u;
    if(sample) {
        activeTid=tid;activeGeneration=CollisionBatchMetrics.armGeneration;activeBin=bin;
        if(bin==2u)collision_candidate_metrics::stage(nested);
        CollisionBatchMetricsActiveFrame=frame;
    }
    writeEnd();
    if(sample) {
        // Timestamp last: CPU discovery, random selection and publishing are
        // outside the span. Only integer stores and the return remain after it.
        __asm {
            rdtscp
            lfence
            mov startLow,eax
            mov startHigh,edx
            mov startAux,ecx
        }
    }
}
static __declspec(noinline) void finish(u32 frame,u32 low,u32 high,u32 aux) {
    if(CollisionBatchMetrics.enabled!=1u) {
        CollisionBatchMetricsActiveFrame=0;
        return;
    }
    writeBegin();
    CollisionBatchMetricsActiveFrame=0;
    if(activeGeneration!=CollisionBatchMetrics.armGeneration) {
        ++CollisionBatchMetrics.lostActive;writeEnd();return;
    }
    if(aux!=startAux) { if(activeBin==2u)collision_candidate_metrics::other(activeGeneration);++CollisionBatchMetrics.migrated;writeEnd();return; }
    if(high<startHigh||(high==startHigh&&low<startLow)) {
        if(activeBin==2u)collision_candidate_metrics::other(activeGeneration);++CollisionBatchMetrics.backwards;writeEnd();return;
    }
    const u32 deltaLow=low-startLow;
    const u32 deltaHigh=high-startHigh-(low<startLow?1u:0u);
    const u32 first=*reinterpret_cast<const u32*>(frame-0x78u);
    const u32 last=*reinterpret_cast<const u32*>(frame-0x74u);
    if(first&&(last<first||((last-first)&3u))) {
        if(activeBin==2u)collision_candidate_metrics::other(activeGeneration);++CollisionBatchMetrics.invalidContacts;writeEnd();return;
    }
    const u32 contacts=first?(last-first)>>2:0u;
    volatile CollisionBatchMetricsBin& bin=CollisionBatchMetrics.bins[activeBin];
    const bool initial=bin.samples==0u;
    add(bin.ticksSum,deltaLow,deltaHigh);
    if(initial||less(deltaLow,deltaHigh,bin.ticksMin)) {
        bin.ticksMin.low=deltaLow;bin.ticksMin.high=deltaHigh;
    }
    if(initial||greater(deltaLow,deltaHigh,bin.ticksMax)) {
        bin.ticksMax.low=deltaLow;bin.ticksMax.high=deltaHigh;
    }
    add(bin.contactSum,contacts);
    if(!contacts)++bin.zeroContacts;
    u32 bucket=15u;
    if(!deltaHigh) {
        u32 scaled=deltaLow>>8;bucket=0u;
        while(scaled>1u&&bucket<15u) { scaled>>=1;++bucket; }
    }
    ++bin.histogram[bucket];++bin.samples;
    if(activeBin==2u)collision_candidate_metrics::finish(activeGeneration);
    writeEnd();
}
static __declspec(noinline) void __fastcall end(u32 frame) {
    const u32 tid=__readfsdword(0x24);
    if(tid!=CollisionBatchMetrics.ownerTid||!CollisionBatchMetricsActiveFrame)return;
    if(tid!=activeTid||CollisionBatchMetricsActiveFrame!=frame) {
        writeBegin();++CollisionBatchMetrics.unmatchedEnd;writeEnd();return;
    }
    // Zero/negative count reaches this seam without begin. In particular it
    // cannot complete a stale sample whose old invocation reused this EBP.
    if(*reinterpret_cast<const int*>(frame-4u)<=0) {
        CollisionBatchMetricsActiveFrame=0;return;
    }
    u32 timestampLow,timestampHigh,processorAux;
    __asm {
        rdtscp
        lfence
        mov timestampLow,eax
        mov timestampHigh,edx
        mov processorAux,ecx
    }
    finish(frame,timestampLow,timestampHigh,processorAux);
}
}

namespace root_sweep {
static void noteRoot(bool reused){
    if(CollisionBatchMetrics.enabled!=1u||CollisionBatchMetrics.ownerTid!=__readfsdword(0x24)||
       (CollisionBatchMetrics.revision&1u))return;
    collision_batch_metrics::writeBegin();
    if(CollisionBatchMetrics.enabled==1u){
        collision_candidate_metrics::generation(CollisionBatchMetrics.armGeneration);
        ++CollisionCandidateMetrics.rootEligible;
        if(reused)++CollisionCandidateMetrics.rootReused;
    }
    collision_batch_metrics::writeEnd();
}
}
#include "ordered_bot_root.hpp"

extern "C" __declspec(naked) void CollisionBatchMetricsBeginHook() {
    __asm {
        pushfd
        // The soldier is in EBX throughout the native batch setup. A
        // nested batch invalidates the outer scope, never reusing it.
        push eax
        mov eax,fs:[24h]
        cmp eax,FarBotCollisionOwnerThread
        pop eax
        jne sampling
        mov root_sweep::frame,0
        mov root_sweep::actorAtBegin,0
        cmp dword ptr [ebp-4],5
        jne sampling
        mov root_sweep::actorAtBegin,ebx
        mov root_sweep::authorized,0
        mov root_sweep::valid,0
        mov root_sweep::frame,ebp
    sampling:
        cmp dword ptr [CollisionBatchMetrics+16],1
        jne disabled
        pushad
        mov ecx,ebp
        mov edx,[ebp-4]
        call collision_batch_metrics::begin
        popad
        jmp resume
    disabled:
        cmp dword ptr [CollisionBatchMetricsActiveFrame],0
        je resume
        push eax
        mov eax,fs:[24h]
        cmp eax,dword ptr [CollisionBatchMetrics+20]
        jne clearDone
        mov dword ptr [CollisionBatchMetricsActiveFrame],0
    clearDone:
        pop eax
    resume:
        popfd
        // Replay the displaced unconditional JMP, skipping its six-byte pad.
        // PEB image base keeps the continuation valid after EXE relocation.
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+2ee820h]
        push eax
        mov eax,[esp+4]
        ret 4
    }
}
extern "C" __declspec(naked) void CollisionBatchMetricsEndHook() {
    __asm {
        pushfd
        cmp ebp,root_sweep::frame
        jne endSampling
        mov root_sweep::frame,0
        mov root_sweep::actorAtBegin,0
        mov root_sweep::valid,0
    endSampling:
        cmp dword ptr [CollisionBatchMetrics+16],1
        jne disabled
        pushad
        mov ecx,ebp
        call collision_batch_metrics::end
        popad
        jmp resume
    disabled:
        cmp dword ptr [CollisionBatchMetricsActiveFrame],0
        je resume
        push eax
        mov eax,fs:[24h]
        cmp eax,dword ptr [CollisionBatchMetrics+20]
        jne clearDone
        mov dword ptr [CollisionBatchMetricsActiveFrame],0
    clearDone:
        pop eax
    resume:
        popfd
        mov dword ptr [ebp-8],0
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+2ee9b8h]
        push eax
        mov eax,[esp+4]
        ret 4
    }
}
