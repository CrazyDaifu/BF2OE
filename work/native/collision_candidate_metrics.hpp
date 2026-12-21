#pragma once

// Separate from CBM1: generation-scoped, single-owner aggregates. Every
// public write is made inside CBM1's revision transaction. Readers must read
// both blocks between matching even CBM1 revision values.
struct CollisionCandidateMetricsBlock {
    u32 magic,version,bytes,generation;
    u32 completedBatches,unknownMissing,unknownDuplicate,unknownInvalid;
    u32 unknownLostActive,unknownOther;
    u32 probeHistogram[14],batchMaxHistogram[14];
    u32 rootEligible,rootReused; // Reserved in v1.
    // v2. First disposition per five-probe input and bounded locality observations.
    u32 farReasons[18];
    u32 observedPairs,sameMesh,otherActor,nearOtherActor;
    u32 firstEmptyLaterHit,allEmpty;
};
static_assert(sizeof(CollisionCandidateMetricsBlock)==256,"collision candidate metrics ABI");
extern "C" volatile CollisionCandidateMetricsBlock CollisionCandidateMetrics={
    0x314d4343u,2u,256u,0u
};

namespace collision_candidate_metrics {
static u32 seen,duplicate,invalid,nested,counts[5];
static void stage(u32 overlap=0) {
    seen=duplicate=invalid=0;nested=overlap;
    for(u32 i=0;i<5;i++)counts[i]=0;
}
static void generation(u32 value) {
    if(CollisionCandidateMetrics.generation==value)return;
    for(u32 i=0;i<18;++i)CollisionCandidateMetrics.farReasons[i]=0;
    CollisionCandidateMetrics.rootEligible=CollisionCandidateMetrics.rootReused=0;
    CollisionCandidateMetrics.observedPairs=CollisionCandidateMetrics.sameMesh=0;
    CollisionCandidateMetrics.otherActor=CollisionCandidateMetrics.nearOtherActor=0;
    CollisionCandidateMetrics.firstEmptyLaterHit=CollisionCandidateMetrics.allEmpty=0;
    CollisionCandidateMetrics.completedBatches=0;
    CollisionCandidateMetrics.unknownMissing=0;
    CollisionCandidateMetrics.unknownDuplicate=0;
    CollisionCandidateMetrics.unknownInvalid=0;
    CollisionCandidateMetrics.unknownLostActive=0;
    CollisionCandidateMetrics.unknownOther=0;
    for(u32 i=0;i<14;i++) {
        CollisionCandidateMetrics.probeHistogram[i]=0;
        CollisionCandidateMetrics.batchMaxHistogram[i]=0;
    }
    _ReadWriteBarrier();CollisionCandidateMetrics.generation=value;
}
static u32 bucket(u32 n) {
    if(!n)return 0;if(n==1)return 1;if(n<4)return 2;if(n<8)return 3;
    if(n<16)return 4;if(n<32)return 5;if(n<64)return 6;if(n<128)return 7;
    if(n<256)return 8;if(n<512)return 9;if(n<768)return 10;
    if(n<1024)return 11;if(n<1536)return 12;return 13;
}
static void lost(u32 gen) { generation(gen);++CollisionCandidateMetrics.unknownLostActive; }
static void other(u32 gen) { generation(gen);++CollisionCandidateMetrics.unknownOther; }
static void finish(u32 gen) {
    generation(gen);
    if(nested)++CollisionCandidateMetrics.unknownLostActive;
    else if(invalid)++CollisionCandidateMetrics.unknownInvalid;
    else if(duplicate)++CollisionCandidateMetrics.unknownDuplicate;
    else if(seen!=31u)++CollisionCandidateMetrics.unknownMissing;
    else {
        u32 highest=0;
        for(u32 i=0;i<5;i++) {
            const u32 n=counts[i];++CollisionCandidateMetrics.probeHistogram[bucket(n)];
            if(n>highest)highest=n;
        }
        if(!highest)++CollisionCandidateMetrics.allEmpty;
        else if(!counts[0])++CollisionCandidateMetrics.firstEmptyLaterHit;
        ++CollisionCandidateMetrics.batchMaxHistogram[bucket(highest)];
        ++CollisionCandidateMetrics.completedBatches;
    }
}
static bool inside(u32 p,u32 n,u32 low,u32 high) {
    return !(p&3u)&&p>=low&&p<=high&&n<=high-p;
}
static bool vectorCount(u32 begin,u32 end,u32 cap,u32& count) {
    if(((begin|end|cap)&3u)||(!begin&&(end||cap))||
       (begin&&(end<begin||cap<end)))return false;
    count=begin?(end-begin)>>2:0u;return true;
}
// All inspected EBP slots are within this thread's committed TEB stack bounds.
// A missing/unrecognised chain is not counted as a zero-candidate probe.
static __declspec(noinline) void __cdecl observe(u32 frame,u32 vector) {
    if(CollisionBatchMetrics.enabled!=1u||!CollisionBatchMetricsActiveFrame||invalid||nested||
       collision_batch_metrics::activeBin!=2u||
       collision_batch_metrics::activeGeneration!=CollisionBatchMetrics.armGeneration||
       __readfsdword(0x24)!=collision_batch_metrics::activeTid)return;
    const u32 base=*reinterpret_cast<const u32*>(__readfsdword(0x30)+8u);
    if(!base||base>0xff9f710fu||vector!=base+0x608ef0u)return;
    const u32 low=__readfsdword(8),high=__readfsdword(4);
    const u32 active=CollisionBatchMetricsActiveFrame;
    if(low>=high||active<12u||!inside(active-12u,4u,low,high))return;
    const u32 expected[4]={0x30ae03u,0x304d24u,0x2e9adfu,0x2ee99bu};
    for(u32 i=0;i<4;i++) {
        if(!inside(frame,8u,low,high))return;
        const u32 next=*reinterpret_cast<const u32*>(frame);
        const u32 ret=*reinterpret_cast<const u32*>(frame+4u);
        if(ret!=base+expected[i]||next<=frame||!inside(next,8u,low,high))return;
        frame=next;
    }
    if(frame!=active)return;
    const u32 index=*reinterpret_cast<const u32*>(active-12u);
    if(index>=5u)return;
    const volatile u32* const v=reinterpret_cast<const volatile u32*>(vector);
    const u32 begin=v[1],end=v[2],cap=v[3];
    u32 count=0;
    if(!vectorCount(begin,end,cap,count)) {
        invalid=1;return;
    }
    const u32 bit=1u<<index;
    if(seen&bit)duplicate|=bit;
    seen|=bit;counts[index]=count;
}
}

extern "C" __declspec(naked) void CollisionCandidateMetricsExitHook() {
    __asm {
        pushfd
        cmp dword ptr [CollisionBatchMetrics+16],1
        jne resume
        cmp dword ptr [CollisionBatchMetricsActiveFrame],0
        je resume
        pushad
        mov eax,fs:[34h]
        push eax
        push edi
        push ebp
        call collision_candidate_metrics::observe
        add esp,8
        pop eax
        mov fs:[34h],eax
        popad
    resume:
        popfd
        // Original 30C402: mov ecx,[edi+4]; test ecx,ecx.
        mov ecx,[edi+4]
        test ecx,ecx
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+30c407h]
        xchg eax,[esp]
        ret
    }
}
