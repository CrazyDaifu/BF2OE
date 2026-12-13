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
int main() {
    check(sizeof(CollisionCandidateMetrics)==160&&CollisionCandidateMetrics.magic==0x314d4343u&&
          CollisionCandidateMetrics.version==1&&CollisionCandidateMetrics.bytes==160&&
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
    check(!(CollisionBatchMetrics.revision&1u),"idle revision even");
    std::printf("PASS %u collision candidate source checks\n",checks);return 0;
}
