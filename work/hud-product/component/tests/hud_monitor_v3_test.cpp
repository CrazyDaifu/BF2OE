#include "../src/hud_runtime_monitor.hpp"
#include <cassert>
#include <cstdio>
int main(){
 using namespace hudmon;
 Monitor m;Page p1;PageV2 p2;PageV3 p3;
 auto& identity=m.identityBeforeHooks();identity.pid=37;identity.creationLow=71;identity.creationHigh=89;
 identity.identityKnown=identity.buildKnown=1;identity.runtimeBuildId[0]=0xab;
 identity.persistedMode=2;identity.backend=uint32_t(Backend::Corrective);identity.drawMetricsAvailable=1;
 m.ordinary();
 const uint32_t words[]={0xfffe0200u,0x0200001fu,0x80000000u,0x900f0000u,0x0000ffffu};
 hud_batch_shader::Diagnostic diagnostic;auto result=hud_batch_shader::inspect(words,5,hudp0::Caps{},&diagnostic);
 assert(result.reason==hud_batch_shader::BytecodeRejected);
 m.shaderRejected(Kind::None,5,3,result,diagnostic);
 auto accepted=result;accepted.accepted=true;accepted.reason=hud_batch_shader::Accepted;
 m.shaderRejected(Kind::Tick,5,3,accepted,diagnostic);
 assert(m.publish(p1,p2,p3,1000,1,true,true));
 SnapshotV3 v3;assert(read(p3,v3));assert(v3.firstShaderFailures[0].valid==0);
 m.shaderRejected(Kind::Tick,UINT64_C(0x100000007),0x12345678,result,diagnostic);
 m.shaderRejected(Kind::Tick,UINT64_C(0x100000008),0x98765432,result,diagnostic);
 auto second=result;second.reason=hud_batch_shader::NoUnusedTemp;
 m.shaderRejected(Kind::Tick,9,2,second,diagnostic);
 m.shaderRejected(Kind::Canvas,11,4,result,diagnostic);
 assert(m.publish(p1,p2,p3,1001,2,true,true));assert(read(p3,v3));
 assert(v3.shaderReasons[0][3]==2&&v3.shaderReasons[0][5]==1&&v3.shaderReasons[1][3]==1);
 const auto& first=v3.firstShaderFailures[0];
 assert(first.valid==1&&first.reason==3&&first.drawOrdinal==1&&first.generation==UINT64_C(0x100000007));
 assert(first.shaderValue==0x12345678&&first.version==0xfffe0200u&&first.wordCount==5);
 assert(first.errorOffset==0&&first.snippetCount==5&&first.words[0]==words[0]);
 assert(!std::strcmp(first.error,"only_vs_1_1_or_3_0_supported"));
 assert(v3.firstShaderFailures[1].generation==11);
 Snapshot v1;assert(read(p1,v1));assert(!std::memcmp(&v1,&v3.v2.v1,sizeof v1));
 assert(v3.v2.detailSize==1344&&v3.v2.detailVersion==2&&v3.detailSize==1888&&v3.detailVersion==3);
 assert(!m.publish(p1,p2,p3,1002,2,true,true));
 for(const auto policy:{CanvasPolicy::GeneralGuiQuad,CanvasPolicy::FullCanvas,CanvasPolicy::OverscanCanvas}){
  m.canvasPolicyAdmitted(policy);m.canvasPolicyOutcome(policy,false);m.canvasPolicyOutcome(policy,true);
 }
 assert(m.publish(p1,p2,p3,1003,2,true,true));CanvasPolicyDetail canvas;assert(read(p3,canvas));
 for(unsigned i=0;i<3;++i)assert(canvas.admitted[i]==1&&canvas.corrected[i]==1);
 assert(read(p3,v3)&&v3.detailSize==1888&&v3.detailVersion==3);
 MapAppendDetail map;assert(read(p3,map)&&map.scopeMask==0);
 map.sampledMs=1004;map.scopeMask=12;map.mapVertices=map.count=12;map.appendCounts=2;map.decision=1;
 map.flags=511;map.viewportWidth=1600;map.viewportHeight=900;map.targetX=.001875f;map.targetY=-2.f/600;
 assert(m.wantsMapSample(12,1004));m.mapSample(map);m.slowGuiPreserved();
 assert(!m.wantsMapSample(6,1005)&&m.wantsMapSample(6,4005));
 assert(m.publish(p1,p2,p3,1004,2,true,true));assert(read(p3,map)&&map.scopeMask==12&&map.count==12&&map.appendCounts==2);
 assert(read(p3,canvas)&&canvas.slowGuiPreserved==1);assert(read(p3,v3)&&v3.detailSize==1888);
 p3.sequence.store(3);assert(!read(p3,map)&&!read(p3,canvas)&&!read(p3,v3));p3.sequence.store(4);
 p3.words[1348/4].store(4);assert(!read(p3,v3));p3.words[1348/4].store(3);
 p3.words[980/4].store(3);assert(!read(p3,v3));p3.words[980/4].store(2);
 p3.words[12/4].store(7);assert(!read(p3,v3));
 puts("hud_monitor_v3: native publish/layout/first-failure/histogram/legacy-prefix/seqlock checks PASS");
}
