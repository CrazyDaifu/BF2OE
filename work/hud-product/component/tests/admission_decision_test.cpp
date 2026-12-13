// Owned Core/receipt cases; no game, native hook, D3D device or loader.
#define main admission_existing_apply_main
#include "corrective_apply_test.cpp"
#undef main
#include "../src/hud_scene_state.hpp"

static hudapply::Admission selected(Receipt& r,const hudapply::Admission::Candidates& candidates,
                                   hudapply::Admission::Decision& decision,bool uploaded=true,
                                   const hudbatchmath::Source* source=nullptr) {
 return hudapply::Admission::resolve(r.core,r.draw,candidates,r.emission,source?source:&r.source,
  r.evidence,r.plane,uploaded,EmptyAdmissionPackets,true,
  reinterpret_cast<IDirect3DDevice9*>(uintptr_t(r.draw.owner.device)),decision);
}
static unsigned mixedDeploymentCases(){
 using A=hudapply::Admission;
 using hudanchor::HudDrawPermission;
 using hudanchor::HudScene;
 assert(hudanchor::drawPermission(HudScene::Deployment,false,false,true)==HudDrawPermission::MixedPassiveOverlay);
 assert(hudanchor::drawPermission(HudScene::Deployment,true,false,true)==HudDrawPermission::PassiveOverlay);
 assert(hudanchor::drawPermission(HudScene::Deployment,false,true,true)==HudDrawPermission::CoverOverlay);
 assert(hudanchor::drawPermission(HudScene::Passive,false,false,true)==HudDrawPermission::Gameplay);
 assert(hudanchor::drawPermission(HudScene::Unknown,false,false,true)==HudDrawPermission::Native);

 enum class Case { Mixed, AllCorner, AllNative, NoSource, BadUpload, Map, Cover, CombinedCover, RunLimit, GuiGap };
 unsigned tested=0;
 for(auto scenario:{Case::Mixed,Case::AllCorner,Case::AllNative,Case::NoSource,Case::BadUpload,
                    Case::Map,Case::Cover,Case::CombinedCover,Case::RunLimit,Case::GuiGap}){
  Receipt r(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
  auto upload=r.core.ticket.source;
  r.core=hud_batch::Core{};
  r.emission=hudbatchmath::Emission{};
  r.evidence.width=r.evidence.targetWidth=1600;r.evidence.height=r.evidence.targetHeight=900;
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();
  constexpr std::array<unsigned,5> deltas{6,3,6,3,6};
  auto rectangle=[](float left,float right,float top,float bottom){
   return hudcanvas::Plane{{{left,top,.5f},{right,top,.5f},{right,bottom,.5f},
                            {left,top,.5f},{right,bottom,.5f},{left,bottom,.5f}}};
  };
  // At 1600x900 the stock right plate's shifted X is 238+133.3333.
  const auto plate=rectangle(371.3333f,771.3333f,261,300);
  PacketMemory memory;
  unsigned count=0,tagged=0;
  const bool overLimit=scenario==Case::RunLimit;
  const unsigned packetCount=overLimit?MixedHudDraw::MaxRuns+1:unsigned(deltas.size());
  for(unsigned index=0;index<packetCount;++index){
   const bool corner=scenario==Case::AllCorner||
       (scenario!=Case::AllNative&&(overLimit?index%2!=0:index==1||index==2||index==4))||
       (scenario==Case::Cover&&index==0);
   auto vertices=plate;
   if(index==0&&!overLimit&&scenario!=Case::AllCorner)vertices=r.plane;
   if(scenario==Case::CombinedCover&&index==1)vertices=rectangle(-400,0,-300,300);
   if(scenario==Case::CombinedCover&&index==2)vertices=rectangle(0,400,-300,300);
   memory.set(r.draw.quad,count,vertices);
   hud_batch::Production p;
   p.quad=r.draw.quad;p.thread=r.draw.thread;
   p.delta=overLimit?3:deltas[index];p.count=count+p.delta;p.packet=p.quad+0x64+44*count;
   p.valid=true;p.guiScope=scenario!=Case::GuiGap||index!=3;p.producer=r.draw.owner;
   assert(r.core.production(p)==hud_batch::MixedProducer);
   r.emission.observe(r.core.batch.generation,count,p.count,&r.source);
   const unsigned map=scenario==Case::Map&&index==3?12:0;
   assert(packets->observe(r.core.batch.generation,p,map,map?1:0,memory,false,false,corner,false));
   if(corner)tagged+=p.delta;
   count=p.count;
  }
  upload.count=count;
  if(scenario==Case::BadUpload)++memory.words[upload.quad+0x64+44*6];
  packets->verifyUpload(r.core,upload,memory);
  r.core.upload(upload);
  r.draw.count=count;r.draw.primitiveCount=count/3;
  assert(packets->deploymentCornerVertices==tagged);
  const bool preflight=scenario==Case::Mixed||scenario==Case::NoSource||scenario==Case::CombinedCover;
  assert(packets->mixedDeploymentCornerMatches(r.core.batch.generation,r.draw.quad,count)==preflight);
  assert(!packets->mixedDeploymentCornerMatches(r.core.batch.generation+1,r.draw.quad,count));
  assert(!packets->mixedDeploymentCornerMatches(r.core.batch.generation,r.draw.quad+1,count));
  assert(!packets->mixedDeploymentCornerMatches(r.core.batch.generation,r.draw.quad,count+3));
  const auto candidates=A::candidates(r.core,r.draw,*packets);
  A::Decision decision;
  auto admission=A::resolve(r.core,r.draw,candidates,r.emission,scenario==Case::NoSource?nullptr:&r.source,
      r.evidence,r.plane,false,*packets,true,reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)),decision,false,true);
  assert(admission.valid()==(scenario==Case::Mixed));
  if(scenario==Case::NoSource)assert(admission.reason()==unsigned(AdmissionReason::Math));
  if(scenario==Case::CombinedCover)assert(decision.canvas.batchReason==BatchGeometryReason::Geometry);
  if(scenario==Case::Mixed){
   // The native cover means that no old route is a candidate for this batch.
   assert(!candidates.any()&&candidates.completeGui);
   assert(decision.route==A::DecisionRoute::Canvas&&!r.core.ticket.valid);
   assert(decision.canvas.plan.mapping==hudlayoutplan::Mapping::Centered);
   const auto& plan=decision.canvas.mixedHud;
   assert(plan.count==4&&plan.valid(count));
   assert(plan.runs[0].first==0&&plan.runs[0].vertices==6&&!plan.runs[0].corrected);
   assert(plan.runs[1].first==6&&plan.runs[1].vertices==9&&plan.runs[1].corrected);
   assert(plan.runs[2].first==15&&plan.runs[2].vertices==3&&!plan.runs[2].corrected);
   assert(plan.runs[3].first==18&&plan.runs[3].vertices==6&&plan.runs[3].corrected);
   const double pixels=800+800*double(decision.canvas.rows[0][0])*371.3333;
   assert(std::fabs(pixels-1357.)<.01);
  }
  ++tested;
 }
 return tested;
}
int main() {
 using A=hudapply::Admission;unsigned checks=mixedDeploymentCases();
 // Classification belongs to the original pre-capture point. A later invalid
 // Core still records the selected rejection once rather than switching policy.
 for(unsigned mutation=0;mutation<5;++mutation){
  auto r=std::make_unique<Receipt>(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
  const auto candidates=A::candidates(r->core,r->draw,EmptyAdmissionPackets);
  assert(candidates.plane&&candidates.completeGui&&!candidates.tick);
  if(mutation==0)r->core.ticket.valid=false;
  if(mutation==1)r->core.stopped=true;
  if(mutation==2)r->core.disabled=true;
  if(mutation==3)r->core.batch.poisoned=true;
  if(mutation==4)++r->draw.owner.cameraToken;
  const auto before=r->core.stats.ordinaryDraws;A::Decision decision;
  auto a=selected(*r,candidates,decision);
  assert(!a.valid()&&decision.route==A::DecisionRoute::Canvas&&!r->core.ticket.valid);
  assert(r->core.stats.ordinaryDraws==before+1);
  const auto& sample=r->core.samples[(r->core.stats.samples-1)%hud_batch::SampleCapacity];
  assert(sample.policy==unsigned(hud_batch::BatchPolicy::CompleteBatchProvenance));++checks;
 }
 // Capture math failure rejects within the selected route and uses one ticket.
 {auto r=std::make_unique<Receipt>(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
  const auto candidates=A::candidates(r->core,r->draw,EmptyAdmissionPackets);
  r->source.dirty=1;A::Decision decision;auto a=selected(*r,candidates,decision);
  assert(!a.valid()&&a.reason()==unsigned(AdmissionReason::Math));
  assert(decision.route==A::DecisionRoute::Canvas&&!r->core.ticket.valid&&r->core.stats.ordinaryDraws==1);++checks;}
 // A second ordinary draw cannot reuse the first draw's ticket or Admission.
 {auto r=std::make_unique<Receipt>(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
  auto first=r->admit();assert(first.valid()&&r->core.stats.ordinaryDraws==1&&!r->core.ticket.valid);
  auto second=r->admit();assert(!second.valid()&&r->core.stats.ordinaryDraws==2&&!r->core.ticket.valid);
  const auto& sample=r->core.samples[(r->core.stats.samples-1)%hud_batch::SampleCapacity];
  assert(sample.policy==unsigned(hud_batch::BatchPolicy::SinglePictureDiagnostic));++checks;}
 // Unknown/non-ordinary draws never consume an otherwise fresh ticket.
 {auto r=std::make_unique<Receipt>(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
  r->draw.ordinary=false;A::Decision decision;
  auto a=resolveAdmission(r->core,r->draw,r->emission,&r->source,r->evidence,r->plane,
   true,true,EmptyAdmissionPackets,reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)),&decision);
  assert(!a.valid()&&decision.route==A::DecisionRoute::None&&r->core.ticket.valid&&r->core.stats.ordinaryDraws==0);++checks;}
 // Two genuine producer identities remain eligible for the whole-batch tick
 // route without pretending the batch has strict single-picture provenance.
 {auto r=std::make_unique<Receipt>(reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)),12,true,true);
  assert(!r->core.batch.pure&&r->core.batch.allFreshTicks&&r->core.batch.multipleTokens);
  const auto candidates=A::candidates(r->core,r->draw,EmptyAdmissionPackets);
  assert(candidates.tick);A::Decision decision;auto a=selected(*r,candidates,decision,false);
  assert(a.valid()&&a.kind()==Kind::NativeTick&&decision.route==A::DecisionRoute::Tick);
  assert(!r->core.ticket.valid&&r->core.stats.allTickMultiProducerTicketDraws==1&&r->core.stats.wholeBatchMathCertified==1);++checks;}
 std::printf("PASS %u owned admission route/late-invalidation/capture-math/one-use/fallback/multi-producer cases\n",checks);
}
