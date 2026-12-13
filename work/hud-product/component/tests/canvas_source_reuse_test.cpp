#include "../src/apply/admission.hpp"
#include "fixtures/canvas_source_reuse_oracle.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <memory>
#include <algorithm>
#include <chrono>
#include <cstring>
using hudapply::CanvasPolicy;
static unsigned comparisons=0;
static hudcanvas::Plane rectangle(float l,float t,float r,float b) {
 return {{{l,t,.5f},{r,t,.5f},{r,b,.5f},{l,t,.5f},{r,b,.5f},{l,b,.5f}}};
}
static hudmath::Snapshot snapshot(unsigned width,unsigned height) {
 hudmath::Snapshot s;s.camera=3;s.renderer=4;s.target=9;s.contextEpoch=1;
 s.mode=s.layoutState=1;s.width=800;s.height=600;s.nearPlane=.01f;s.farDistance=1;
 s.world=s.view=hudmath::identity();s.world[1][1]=-1;
 s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;s.projection[2][2]=1;
 s.projection[3][2]=-.01f;s.projection[3][3]=1;
 s.viewportWidth=s.targetWidth=width;s.viewportHeight=s.targetHeight=height;return s;
}
static void samePlan(const hudlayoutplan::CanvasPlan& a,const hudlayoutplan::CanvasPlan& b) {
 assert(a.valid==b.valid&&a.mapping==b.mapping&&a.logicalShift==b.logicalShift);
 assert(a.viewport.valid==b.viewport.valid&&a.viewport.width==b.viewport.width&&a.viewport.height==b.viewport.height);
 assert(a.viewport.edge==b.viewport.edge&&a.viewport.centeredNdcScaleX==b.viewport.centeredNdcScaleX);
}
static void same(const hudapply::CanvasPolicyResult& a,const hudapply::CanvasPolicyResult& b) {
 assert(bool(a)==bool(b)&&a.reason==b.reason&&a.kind==b.kind&&a.batchReason==b.batchReason);
 assert(a.rows==b.rows);samePlan(a.plan,b.plan);++comparisons;
}
// The historical oracle still supplies the ordinary geometry and half-pixel rows.
// The weapon role selects a shader variant for a covering draw.
static hudapply::CanvasPolicyResult expectedWeaponCoverage(hudapply::CanvasPolicyResult original,bool weapon) {
 using hudapply::Kind;
 if(weapon&&(original.kind==Kind::FullCanvas||original.kind==Kind::OverscanCanvas))
  original.kind=Kind::WeaponGuiQuad;
 return original;
}
static void fault(hudmath::Snapshot& s,unsigned n) {
 switch(n){case 0:break;case 1:s.camera=0;break;case 2:s.world[0][0]=-1;break;
 case 3:s.world[1][1]=1;break;case 4:s.world[0][0]=2;break;case 5:s.world[3][0]=27;break;
 case 6:s.projection[0][0]*=2;break;case 7:s.view[1][0]=1;break;case 8:s.dirtyFlags=1;break;
 case 9:s.viewportX=1;break;case 10:++s.targetWidth;break;case 11:s.layoutState=0;break;
 case 12:s.world[0][0]=std::numeric_limits<float>::quiet_NaN();break;case 13:s.contextEpoch=0;break;
 default:assert(false);}
}
static hudcanvas::Plane shape(unsigned n) {
 auto p=rectangle(-400,-300,400,300);
 switch(n){case 0:break;case 1:p=rectangle(-400.5f,-300.5f,399.5f,299.5f);break;
 case 2:p=rectangle(-512,-384,512,384);break;case 3:p=rectangle(-12,-12,12,12);break;
 case 4:p=rectangle(220,150,395,290);break;
 case 5:p={{{-80,0,.5f},{0,-30,.5f},{80,0,.5f},{-80,0,.5f},{80,0,.5f},{0,30,.5f}}};break;
 case 6:p[4].z=.7f;break;case 7:p[0].x=std::numeric_limits<float>::infinity();break;
 case 8:p[0]=p[1];break;case 9:for(auto& v:p)v.z=2;break;
 case 10:p=rectangle(-400,-300,400,300);p[4].x=200;break;
 case 11:p=rectangle(-512,-384,512,384);for(auto& v:p)v.x+=150;break;
 default:assert(false);}return p;
}
static void planeCases() {
 const unsigned aspects[][2]={{800,600},{1280,1024},{1600,900},{1280,800},{2520,1080},{3840,1080},{1919,1079},{600,900}};
 for(const auto& wh:aspects)for(unsigned f=0;f<14;++f){
  legacy_hudapply::Admission::CanvasContext c;c.live=snapshot(wh[0],wh[1]);fault(c.live,f);
  const auto certified=hudmath::evaluate(c.live,c.live,hudmath::Target::StretchPreservingGuiQuad);
  for(unsigned g=0;g<12;++g){const auto p=shape(g);
   const auto oldFull=legacy_hudcanvas::evaluateGeometry(p,c.live,c.live);
   const auto full=hudcanvas::evaluateGeometry(p,c.live,c.live);
   assert(oldFull.failure==full.failure);if(full){assert(oldFull.rows==full.rows);samePlan(oldFull.plan,full.plan);}++comparisons;
   const auto oldGui=legacy_hudgui::evaluateGeometry(p,c.live,c.live);
   const auto gui=hudgui::evaluateGeometry(p,c.live,c.live);
   assert(oldGui.failure==gui.failure&&oldGui.policy==gui.policy);if(gui){assert(oldGui.rows==gui.rows);samePlan(oldGui.plan,gui.plan);}++comparisons;
   const auto original=legacy_hudapply::Admission::planePolicy(c,p,false);
   for(bool weapon:{false,true})
    same(expectedWeaponCoverage(original,weapon),hudapply::CanvasPolicy::plane(c.live,p,weapon,certified));
  }
 }
}
static void batchCases() {
 const auto s=snapshot(1600,900);hudbatchmath::Source source;
 source.renderer=uint32_t(s.renderer);source.camera=uint32_t(s.camera);source.epoch=s.contextEpoch;
 source.mode=s.mode;source.domainSites=hudbatchmath::NativeDomainMask;source.width=s.width;source.height=s.height;
 source.nearPlane=s.nearPlane;source.farDistance=s.farDistance;source.world=s.world;source.view=s.view;source.projection=s.projection;
 for(unsigned planes:{1u,2u,40u})for(unsigned scenario=0;scenario<12;++scenario)for(bool weapon:{false,true}){
  auto core=std::make_unique<hud_batch::Core>();auto packets=std::make_unique<hudgui::FastBatchReceipt>();hudbatchmath::Emission emission;
  hud_batch::Production p{};p.quad=0x10000;p.thread=7;p.delta=6;p.valid=p.guiScope=true;
  p.producer.manager=1;p.producer.controller=2;p.producer.cameraToken=3;p.producer.renderer=4;
  p.producer.device=5;p.producer.scopeSerial=6;p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;
  for(unsigned i=0;i<planes;++i){p.count=(i+1)*6;p.packet=p.quad+0x64+i*264;
   const auto reason=core->production(p);assert(reason==hud_batch::MixedProducer||reason==hud_batch::Ok);
   emission.observe(core->batch.generation,i*6,p.count,&source);
   const auto plane=shape(scenario==0?0:scenario==1?1:scenario==2?2:scenario==3?3:scenario==4&&i?0:scenario==5&&i?6:4);
   auto read=[&](uint32_t address,uint32_t& bits){const unsigned at=address-p.packet,vertex=at/44,axis=(at%44)/4;
    assert(vertex<6&&axis<3);const float value=axis==0?plane[vertex].x:axis==1?plane[vertex].y:plane[vertex].z;std::memcpy(&bits,&value,4);return true;};
   assert(packets->observe(core->batch.generation,p,0,read,weapon));
  }
  hud_batch::Upload u{};u.quad=p.quad;u.thread=7;u.count=p.count;u.flushFrame=0x50000;u.wrapper=0x60000;u.nativeVB=0x70000;
  u.start=12;u.stride=44;u.lockCount=1;u.lockResult=1;u.valid=true;assert(core->upload(u)==hud_batch::Ok);
  // Planning fixture: existing FakeCOM/receipt cases cover the byte comparison.
  packets->uploaded=true;packets->weaponGuiUploaded=weapon;
  hud_batch::Draw draw{};draw.quad=p.quad;draw.thread=7;draw.count=p.count;draw.primitiveCount=p.count/3;draw.type=4;
  draw.start=u.start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;draw.owner=p.producer;
  draw.ordinary=draw.valid=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=draw.streamChecked=true;
  draw.streamVB=u.nativeVB;draw.streamStride=44;
  hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=9;
  evidence.width=evidence.targetWidth=1600;evidence.height=evidence.targetHeight=900;
  auto live=source;auto currentEmission=emission;bool halfPixel=true;
  if(scenario==6){live.world[0][0]=2;currentEmission.source=live;}
  if(scenario==7)currentEmission.generation++;
  if(scenario==8)packets->generation++;
  if(scenario==9)halfPixel=false;
  if(scenario==10)packets->slow=1;
  if(scenario==11)evidence.x=1;
  const bool ticket=core->ticket.valid;
  const auto result=CanvasPolicy::fastBatch(*core,draw,currentEmission,&live,evidence,*packets,halfPixel);
  const bool weaponRole=packets->weaponGuiBatchMatches(core->batch.generation,draw.quad,draw.count);
  packets->weaponGuiUploaded=false;
  const auto original=legacy_hudapply::CanvasPolicy::fastBatch(*core,draw,currentEmission,&live,evidence,*packets,halfPixel);
  same(expectedWeaponCoverage(original,weaponRole),result);
  assert(core->ticket.valid==ticket); // non-authorizing probes retain the one-use ticket
 }
}
struct BenchInput {
 hud_batch::Core core;hudgui::FastBatchReceipt packets;hudbatchmath::Emission emission;
 hudbatchmath::Source source;hud_batch::Draw draw;hudbatchmath::DrawEvidence evidence;
 explicit BenchInput(unsigned planes) {
  const auto s=snapshot(1600,900);source.renderer=4;source.camera=3;source.epoch=1;source.mode=1;
  source.domainSites=hudbatchmath::NativeDomainMask;source.width=800;source.height=600;
  source.nearPlane=s.nearPlane;source.farDistance=s.farDistance;source.world=s.world;source.view=s.view;source.projection=s.projection;
  hud_batch::Production p{};p.quad=0x10000;p.thread=7;p.delta=6;p.valid=p.guiScope=true;
  p.producer.manager=1;p.producer.controller=2;p.producer.cameraToken=3;p.producer.renderer=4;
  p.producer.device=5;p.producer.scopeSerial=6;p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;
  for(unsigned i=0;i<planes;++i){p.count=(i+1)*6;p.packet=p.quad+0x64+i*264;
   const auto reason=core.production(p);assert(reason==hud_batch::MixedProducer||reason==hud_batch::Ok);
   emission.observe(core.batch.generation,i*6,p.count,&source);
   const auto plane=rectangle(220.f-float(i%3),150,395.f-float(i%3),290);
   auto read=[&](uint32_t address,uint32_t& bits){const unsigned at=address-p.packet,vertex=at/44,axis=(at%44)/4;
    assert(vertex<6&&axis<3);const float value=axis==0?plane[vertex].x:axis==1?plane[vertex].y:plane[vertex].z;
    std::memcpy(&bits,&value,4);return true;};
   assert(packets.observe(core.batch.generation,p,0,read,false));
  }
  hud_batch::Upload u{};u.quad=p.quad;u.thread=7;u.count=p.count;u.flushFrame=0x50000;u.wrapper=0x60000;u.nativeVB=0x70000;
  u.start=12;u.stride=44;u.lockCount=1;u.lockResult=1;u.valid=true;assert(core.upload(u)==hud_batch::Ok);
  packets.uploaded=true; // outside timing; only the planning path is measured
  draw.quad=p.quad;draw.thread=7;draw.count=p.count;draw.primitiveCount=p.count/3;draw.type=4;
  draw.start=u.start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;draw.owner=p.producer;
  draw.ordinary=draw.valid=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=draw.streamChecked=true;
  draw.streamVB=u.nativeVB;draw.streamStride=44;evidence.viewportObserved=true;evidence.target=9;
  evidence.width=evidence.targetWidth=1600;evidence.height=evidence.targetHeight=900;
 }
};
using BenchPolicy=hudapply::CanvasPolicyResult (*)(BenchInput&);
__declspec(noinline) static hudapply::CanvasPolicyResult oldPolicy(BenchInput& b) {
 return legacy_hudapply::CanvasPolicy::fastBatch(b.core,b.draw,b.emission,&b.source,b.evidence,b.packets,true);
}
__declspec(noinline) static hudapply::CanvasPolicyResult newPolicy(BenchInput& b) {
 return CanvasPolicy::fastBatch(b.core,b.draw,b.emission,&b.source,b.evidence,b.packets,true);
}
static volatile unsigned benchInput=0;
static volatile uint64_t benchSink=0;
struct BenchResult {double milliseconds=0;uint64_t checksum=0;};
static BenchResult timed(BenchInput& input,BenchPolicy policy,unsigned loops) {
 benchInput=0;uint64_t checksum=1469598103934665603ull;
 const auto start=std::chrono::steady_clock::now();
 for(unsigned i=0;i<loops;++i){
  // Volatile changing input and noinline policy calls prevent loop hoisting.
  input.evidence.width=input.evidence.targetWidth=1600+(benchInput++&1u);
  const auto result=policy(input);
  for(const auto& row:result.rows)for(float value:row){uint32_t bits=0;std::memcpy(&bits,&value,4);checksum=(checksum^bits)*1099511628211ull;}
  checksum=(checksum^uint32_t(result.kind)^uint32_t(result.reason)^uint32_t(result.batchReason))*1099511628211ull;
  checksum=(checksum^uint32_t(result.plan.mapping)^uint32_t(result.plan.valid))*1099511628211ull;
 }
 const auto stop=std::chrono::steady_clock::now();benchSink=checksum;
 return {std::chrono::duration<double,std::milli>(stop-start).count(),checksum};
}
static void benchmark() {
 for(unsigned planes:{1u,40u}){
  auto input=std::make_unique<BenchInput>(planes);
  const auto old=oldPolicy(*input),current=newPolicy(*input);same(old,current);assert(old&&old.kind==hudapply::Kind::GeneralGuiQuad);
  const unsigned loops=planes==1?300000u:30000u;double oldMs[7]{},newMs[7]{};
  timed(*input,oldPolicy,2000);timed(*input,newPolicy,2000);
  for(unsigned round=0;round<7;++round){BenchResult baseline,updated;
   if(round%2){updated=timed(*input,newPolicy,loops);baseline=timed(*input,oldPolicy,loops);}
   else {baseline=timed(*input,oldPolicy,loops);updated=timed(*input,newPolicy,loops);}
   assert(baseline.checksum==updated.checksum);oldMs[round]=baseline.milliseconds;newMs[round]=updated.milliseconds;
   std::printf("BENCH planes=%u loops=%u round=%u first=%s old_ms=%.6f new_ms=%.6f checksum=%016llx\n",
    planes,loops,round,round%2?"new":"old",baseline.milliseconds,updated.milliseconds,
    static_cast<unsigned long long>(baseline.checksum));
  }
  std::sort(oldMs,oldMs+7);std::sort(newMs,newMs+7);
  std::printf("SUMMARY planes=%u loops=%u old_median_ms=%.6f old_min_ms=%.6f old_max_ms=%.6f new_median_ms=%.6f new_min_ms=%.6f new_max_ms=%.6f ratio=%.6f\n",
   planes,loops,oldMs[3],oldMs[0],oldMs[6],newMs[3],newMs[0],newMs[6],newMs[3]/oldMs[3]);
 }
 std::puts("PASS O2 local fastBatchPolicy CPU microbenchmark; identical work/checksums; no game FPS or CPU claim");
}
int main(int argc,char** argv){
 if(argc==2&&!std::strcmp(argv[1],"--benchmark")){benchmark();return 0;}
 assert(argc==1);planeCases();batchCases();std::printf("PASS fresh canvas source reuse: %u exact prior-source comparisons; rows, plans, rejection reasons and ticket retention\n",comparisons);
}
