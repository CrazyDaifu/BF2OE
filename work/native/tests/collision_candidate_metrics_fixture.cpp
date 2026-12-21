#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
typedef unsigned int u32;
#include "../collision_batch_metrics.hpp"

static unsigned checks;
static void check(bool ok,const char* what) {
    ++checks;if(!ok){std::fprintf(stderr,"FAIL %s\n",what);ExitProcess(1);}
}
static void reset() {
    CollisionBatchMetrics.enabled=1;CollisionBatchMetrics.ownerTid=GetCurrentThreadId();
    CollisionBatchMetrics.armGeneration=1;CollisionBatchMetrics.status=1;
    CollisionBatchMetricsActiveFrame=0;collision_candidate_metrics::stage();
}
static void checkBatchScope(){
    using namespace root_sweep;
    // Private x86 frames; no engine calls. Check the path even on a cache hit.
    u32 stack[80]={},soldier[96]={},response[8]={},proxy[2]={},player[64]={},holder[2]={};
    const u32 base=0x400000,fp=reinterpret_cast<u32>(stack);
    const u32 returns[]={0x70ae03,0x704d24,0x6e9adf,0x6ee99b};
    for(u32 i=0;i<4;i++){
        stack[i*2]=i==3?fp+256:fp+8*(i+1);
        stack[i*2+1]=returns[i];
    }
    frame=fp+256;stack[63]=5;stack[40]=reinterpret_cast<u32>(response);
    actorAtBegin=response[6]=holder[1]=reinterpret_cast<u32>(soldier);
    soldier[0]=0x8e80f8;soldier[0x154/4]=0x8e7f80;soldier[0x15c/4]=0x8e7ea0;
    soldier[0x168/4]=reinterpret_cast<u32>(proxy);proxy[1]=reinterpret_cast<u32>(player);
    player[0]=0x8ac530;player[0xd8/4]=1;player[0x80/4]=reinterpret_cast<u32>(holder);
    player[0xd4/4]=0x100;
    check(!inBatch(fp,base)&&!frame,"human rejected");
    frame=fp+256;actorAtBegin=holder[1];player[0xd4/4]=0x101;
    for(u32 i=0;i<5;i++){stack[61]=i;check(inBatch(fp,base),"ordered bot scope");}
    stack[61]=5;check(!inBatch(fp,base),"probe index");
    stack[61]=0;stack[63]=3;check(!inBatch(fp,base),"three probes excluded");
    stack[63]=5;stack[5]^=1;check(!inBatch(fp,base),"foreign caller");
    stack[5]^=1;stack[0]=fp;check(!inBatch(fp,base),"invalid frame chain");
    frame=0;actorAtBegin=authorized=valid=0;
}
int main() {
    checkBatchScope();
    check(sizeof(CollisionCandidateMetrics)==256&&CollisionCandidateMetrics.magic==0x314d4343u&&
          CollisionCandidateMetrics.version==2&&CollisionCandidateMetrics.bytes==256&&
          !CollisionCandidateMetrics.generation,"initial ABI");
    const u32 edges[]={0,1,2,3,4,7,8,15,16,31,32,63,64,127,128,255,256,511,512,767,768,1023,1024,1535,1536,0xffffffffu};
    const u32 expected[]={0,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    for(unsigned i=0;i<sizeof(edges)/sizeof(edges[0]);++i)check(collision_candidate_metrics::bucket(edges[i])==expected[i],"bucket boundary");
    u32 count=99;
    check(collision_candidate_metrics::vectorCount(0,0,0,count)&&count==0,"null vector");
    check(collision_candidate_metrics::vectorCount(0x1000,0x1004,0x1008,count)&&count==1,"aligned vector");
    check(!collision_candidate_metrics::vectorCount(0x1001,0x1005,0x1009,count),"all pointers misaligned");
    check(!collision_candidate_metrics::vectorCount(0x1000,0x1004,0x1009,count),"misaligned capacity");
    check(!collision_candidate_metrics::vectorCount(0x1000,0x1005,0x1008,count),"misaligned end");
    check(!collision_candidate_metrics::vectorCount(0,4,4,count),"null begin inconsistent");
    check(!collision_candidate_metrics::vectorCount(0x1000,0x0ffc,0x1008,count),"end before begin");
    check(!collision_candidate_metrics::vectorCount(0x1000,0x1008,0x1004,count),"capacity before end");
    reset();collision_candidate_metrics::seen=31;
    const u32 counts[]={0,8,256,768,1536};
    for(unsigned i=0;i<5;i++)collision_candidate_metrics::counts[i]=counts[i];
    collision_candidate_metrics::finish(1);
    check(CollisionCandidateMetrics.generation==1&&CollisionCandidateMetrics.completedBatches==1,"complete batch");
    for(u32 v:counts)check(CollisionCandidateMetrics.probeHistogram[collision_candidate_metrics::bucket(v)]==1,"probe histogram");
    check(CollisionCandidateMetrics.batchMaxHistogram[13]==1,"maximum histogram");
    collision_candidate_metrics::stage();collision_candidate_metrics::seen=15;collision_candidate_metrics::finish(1);
    check(CollisionCandidateMetrics.unknownMissing==1&&CollisionCandidateMetrics.completedBatches==1,"missing remains unknown");
    collision_candidate_metrics::stage();collision_candidate_metrics::seen=31;collision_candidate_metrics::duplicate=1;collision_candidate_metrics::finish(1);
    check(CollisionCandidateMetrics.unknownDuplicate==1&&CollisionCandidateMetrics.completedBatches==1,"duplicate remains unknown");
    collision_candidate_metrics::stage();collision_candidate_metrics::invalid=1;collision_candidate_metrics::finish(1);
    check(CollisionCandidateMetrics.unknownInvalid==1&&CollisionCandidateMetrics.completedBatches==1,"invalid remains unknown");
    collision_candidate_metrics::lost(1);collision_candidate_metrics::other(1);
    check(CollisionCandidateMetrics.unknownLostActive==1&&CollisionCandidateMetrics.unknownOther==1,"discarded samples accounted");
    collision_candidate_metrics::stage();collision_candidate_metrics::seen=31;collision_candidate_metrics::finish(2);
    check(CollisionCandidateMetrics.generation==2&&CollisionCandidateMetrics.completedBatches==1&&
          !CollisionCandidateMetrics.unknownMissing&&!CollisionCandidateMetrics.unknownDuplicate&&
          !CollisionCandidateMetrics.unknownInvalid&&!CollisionCandidateMetrics.unknownLostActive&&
          !CollisionCandidateMetrics.unknownOther&&CollisionCandidateMetrics.probeHistogram[0]==5&&
          CollisionCandidateMetrics.batchMaxHistogram[0]==1,"new generation resets old aggregates");
    check(CollisionCandidateMetrics.allEmpty==1,"all empty probes");
    collision_candidate_metrics::stage();collision_candidate_metrics::seen=31;
    collision_candidate_metrics::counts[4]=1;collision_candidate_metrics::finish(2);
    check(CollisionCandidateMetrics.firstEmptyLaterHit==1&&CollisionCandidateMetrics.allEmpty==1,"first empty is not a reject");
    CollisionCandidateMetrics.farReasons[3]=11;CollisionCandidateMetrics.observedPairs=7;
    collision_candidate_metrics::generation(3);
    check(!CollisionCandidateMetrics.farReasons[3]&&!CollisionCandidateMetrics.observedPairs&&
          !CollisionCandidateMetrics.firstEmptyLaterHit&&!CollisionCandidateMetrics.allEmpty,"reset v2");
    CollisionBatchMetrics.armGeneration=3;
    root_sweep::noteRoot(false);root_sweep::noteRoot(true);
    check(CollisionCandidateMetrics.rootEligible==2&&CollisionCandidateMetrics.rootReused==1,"root counters");
    CollisionBatchMetrics.enabled=0;root_sweep::noteRoot(true);
    check(CollisionCandidateMetrics.rootEligible==2,"disabled");
    collision_candidate_metrics::generation(4);
    check(!CollisionCandidateMetrics.rootEligible&&!CollisionCandidateMetrics.rootReused,"root generation");
    check(!(CollisionBatchMetrics.revision&1u),"idle revision even");
    std::printf("PASS %u collision candidate source checks\n",checks);return 0;
}
