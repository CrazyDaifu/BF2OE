#include "admission_fixture.hpp"
#include "../src/apply/apply_manager.hpp"
#include "../src/device_trace.hpp"
#include "../src/apply/plane_receipt.hpp"
#include <fstream>
#include <iterator>
#include <iostream>
#include <thread>
#include <cassert>
#include <map>
#include <memory>
#if defined(_WIN32)
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <cstdlib>
using namespace hudapply;
static hudmath::Snapshot snapshot(){hudmath::Snapshot s;s.camera=1;s.renderer=2;s.target=3;s.contextEpoch=1;s.mode=1;s.width=800;s.height=600;s.nearPlane=.01f;s.farDistance=1;s.world=hudmath::identity();s.world[1][1]=-1;s.view=hudmath::identity();s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;s.projection[2][2]=1;s.projection[3][2]=-.01f;s.projection[3][3]=1;s.boundWorld=s.world;s.boundView=s.view;s.boundProjection=s.projection;s.viewportWidth=s.targetWidth=1920;s.viewportHeight=s.targetHeight=1080;s.layoutState=1;s.semantics=hudmath::Semantics::HadamardWorldViewProjectionRowVector;return s;}
struct Receipt {
 hud_batch::Core core;hud_batch::Draw draw;hudbatchmath::Emission emission;hudbatchmath::Source source;hudbatchmath::DrawEvidence evidence;
 hudcanvas::Plane plane{{{-400.5f,-300.5f,.5f},{399.5f,-300.5f,.5f},{399.5f,299.5f,.5f},{-400.5f,-300.5f,.5f},{399.5f,299.5f,.5f},{-400.5f,299.5f,.5f}}};
 Receipt(IDirect3DDevice9* device,unsigned start=12,bool tick=false,bool multi=false,bool gui=true,bool secondGui=true){
  assert(uintptr_t(device)<=UINT32_MAX);auto s=snapshot();source.renderer=2;source.camera=1;source.epoch=1;source.mode=1;source.domainSites=hudbatchmath::NativeDomainMask;source.width=s.width;source.height=s.height;source.nearPlane=s.nearPlane;source.farDistance=s.farDistance;source.world=s.world;source.view=s.view;source.projection=s.projection;
  evidence.viewportObserved=true;evidence.target=s.target;evidence.width=evidence.targetWidth=s.targetWidth;evidence.height=evidence.targetHeight=s.targetHeight;
  hud_batch::Production p;p.quad=0x10000;p.thread=7;p.count=p.delta=multi?3:6;p.packet=p.quad+0x64;p.valid=true;p.guiScope=gui;p.eligible=tick;p.producer.producerToken=0x20000;p.producer.manager=0x30000;p.producer.controller=0x40000;p.producer.scopeSerial=1;p.producer.cameraToken=source.camera;p.producer.renderer=source.renderer;p.producer.device=uint32_t(uintptr_t(device));p.producer.axis=2;p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;p.producer.mode=1;
  assert(core.production(p)==(tick?hud_batch::Ok:hud_batch::MixedProducer));emission.observe(core.batch.generation,0,p.count,&source);
  if(multi){p.guiScope=secondGui;p.packet+=44*3;p.count=6;++p.producer.producerToken;++p.producer.scopeSerial;p.producer.fieldIndex=1;assert(core.production(p)==hud_batch::MixedProducer);emission.observe(core.batch.generation,3,6,&source);}
  hud_batch::Upload u;u.quad=p.quad;u.thread=7;u.count=6;u.flushFrame=0x60000;u.wrapper=0x70000;u.nativeVB=0x80000;u.stride=44;u.lockCount=1;u.lockResult=0x90000;u.valid=true;u.start=start;assert(core.upload(u)==hud_batch::Ok);
  draw.quad=u.quad;draw.thread=7;draw.count=6;draw.primitiveCount=2;draw.type=4;draw.start=start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;draw.owner=p.producer;draw.ordinary=draw.valid=draw.streamChecked=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=true;draw.streamVB=u.nativeVB;draw.streamStride=44;
 }
 Admission admit(bool uploaded=true,bool halfPixel=true,IDirect3DDevice9* d=nullptr){
  if(!d)d=reinterpret_cast<IDirect3DDevice9*>(uintptr_t(draw.owner.device));
  return resolvePlaneFixture(core,draw,emission,&source,evidence,plane,uploaded,halfPixel,d);
 }

};
struct PacketMemory {
 std::map<uint32_t,uint32_t> words;
 bool operator()(uint32_t p,uint32_t& v){auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}
 void set(uint32_t quad,unsigned old,const hudcanvas::Plane& plane){for(unsigned i=0;i<6;++i){const float values[]={plane[i].x,plane[i].y,plane[i].z};
  for(unsigned j=0;j<3;++j){uint32_t bits=0;std::memcpy(&bits,&values[j],4);words[quad+0x64+(old+i)*44+4*j]=bits;}}}
};
static Admission admit(IDirect3DDevice9* d,unsigned start=12){Receipt r(d,start);auto a=r.admit();assert(a.valid()&&!r.core.ticket.valid);return a;}
static std::vector<DWORD> load(const char* root,const std::string& name="baseline__QuadWithTexture__tex__VS.bin"){std::ifstream f(std::string(root)+"/"+name,std::ios::binary);assert(f);std::vector<char>b((std::istreambuf_iterator<char>(f)),{});assert(b.size()%4==0);std::vector<DWORD>w(b.size()/4);std::memcpy(w.data(),b.data(),b.size());return w;}
struct Fixture {IDirect3DVertexShader9* shader;IDirect3DDevice9* device;explicit Fixture(const std::vector<DWORD>& w):shader(new IDirect3DVertexShader9(w)),device(new IDirect3DDevice9(shader)){}~Fixture(){device->Release();shader->Release();}};
static Outcome invoke(Manager& m,IDirect3DDevice9* d,Admission& a,unsigned start=12,uintptr_t thread=7){auto o=m.draw(thread,d,D3DPT_TRIANGLELIST,start,2,a);if(o.disposition==Disposition::NativeFallback){assert(!o.submitted&&SUCCEEDED(o.restore));d->DrawPrimitive(D3DPT_TRIANGLELIST,start,2);}return o;}
static void stop(Manager& m){assert(m.requestStop()==StopStatus::Busy);assert(m.serviceStop(7)==StopStatus::Drained);assert(m.cacheLive()==0);assert(m.requestStop()==StopStatus::Drained);}
static void quarantineCase(const std::vector<DWORD>& words){Fixture f(words);Manager m(true);f.device->cooperativeAfterDraw=D3DERR_INVALIDCALL;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.submitted&&o.disposition==Disposition::RestorationFailed&&m.cacheLive()==1&&!m.nativeFallbackSafe());assert(f.device->draws==1&&f.device->sets==1&&f.device->constantSets==1);const int refs=FakeRefs::live,releases=FakeRefs::releases;const unsigned calls=f.device->stateCalls;assert(m.requestStop()==StopStatus::Busy&&m.serviceStop(7)==StopStatus::Busy);assert(!m.beforeReset(7)&&!m.deviceReady(7,f.device));assert(FakeRefs::live==refs&&FakeRefs::releases==releases&&f.device->stateCalls==calls);std::_Exit(0);}
static unsigned weaponGuiCases(const std::vector<DWORD>& words){
 unsigned checks=0;
 // A complete weapon role selects the X-only rewrite for authored full canvases.
 // All accepted coverage draws span the viewport; bad provenance never promotes.
 for(unsigned scenario=0;scenario<14;++scenario){Fixture f(words);Receipt r(f.device);
  auto upload=r.core.ticket.source;r.core=hud_batch::Core{};r.emission=hudbatchmath::Emission{};
  r.evidence.width=r.evidence.targetWidth=1600;r.evidence.height=r.evidence.targetHeight=900;
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();PacketMemory memory;
  hudcanvas::Plane full=r.plane;
  if(scenario==1)for(auto& v:full){v.x*=1.5f;v.y*=1.5f;}
  hudcanvas::Plane second=full;
  if(scenario==4||scenario==5)for(auto& v:second){v.x*=.25f;v.y*=.25f;}
  const bool multi=scenario==3||scenario==4||scenario==5||scenario==6;
  const bool slow=scenario==7||scenario==8;
  const unsigned count=scenario==8?3u:multi?12u:6u;
  memory.set(r.draw.quad,0,full);if(multi)memory.set(r.draw.quad,6,second);
  for(unsigned old=0;old<count;){hud_batch::Production p;p.quad=r.draw.quad;p.thread=7;
   p.delta=slow?3u:6u;p.count=old+p.delta;p.packet=p.quad+0x64+old*44;p.valid=p.guiScope=true;p.producer=r.draw.owner;
   if(scenario==6&&old)p.packet+=44; // true role cannot bridge a packet gap
   r.core.production(p);r.emission.observe(r.core.batch.generation,old,p.count,&r.source);
   const bool role=scenario!=2&&scenario!=5&&!(scenario==3&&old);
   const bool observed=packets->observe(r.core.batch.generation,p,0,memory,role);
   assert(observed==(scenario!=6||old==0));old=p.count;
  }
  upload.count=count;
  if(scenario==9)++memory.words[r.draw.quad+0x64];
  if(scenario==10)upload.stride=48;
  if(scenario==11)upload.lockResult=0;
  if(scenario==12)++upload.quad;
  packets->verifyUpload(r.core,upload,memory);
  const auto uploadResult=r.core.upload(upload);
  if(uploadResult!=hud_batch::Ok)packets->weaponGuiUploaded=false;
  r.draw.count=count;r.draw.primitiveCount=count/3;r.plane=full;
  if(scenario==13)++packets->generation;
  const bool role=packets->weaponGuiBatchMatches(r.core.batch.generation,r.draw.quad,count);
  const bool roleExpected=scenario==0||scenario==1||scenario==4||scenario==7||scenario==8;
  assert(role==roleExpected);
  const auto policy=multi?CanvasPolicy::fastBatch(r.core,r.draw,r.emission,&r.source,r.evidence,*packets,true):
   CanvasPolicy::single(r.core,r.draw,r.emission,&r.source,r.evidence,r.plane,uploadResult==hud_batch::Ok,true,role);
  auto a=multi?resolveAdmission(r.core,r.draw,r.emission,&r.source,r.evidence,hudcanvas::Plane{},false,true,*packets,f.device):
   resolvePlaneFixture(r.core,r.draw,r.emission,&r.source,r.evidence,r.plane,uploadResult==hud_batch::Ok,true,f.device,role);
  const bool accepted=scenario<=3||scenario==7||scenario==13;
  assert(a.valid()==accepted&&!r.core.ticket.valid);
  if(scenario==4)assert(!policy&&policy.batchReason==BatchGeometryReason::Mixed);
  if(accepted){const bool weaponCover=scenario==0||scenario==1||scenario==7;
   assert(policy&&a.kind()==(weaponCover?Kind::WeaponGuiQuad:Kind::FullCanvas));
   assert(policy.plan.valid&&policy.plan.mapping==hudlayoutplan::Mapping::Stretch);
   assert(hudmath::close(policy.rows[0][0],2.f/800));
  }
  Manager manager(true);const auto before=f.device->constants;
  const auto outcome=manager.draw(7,f.device,D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount,a);
  if(outcome.disposition==Disposition::NativeFallback)f.device->DrawPrimitive(D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount);
  assert(f.device->draws==1&&outcome.submitted==accepted&&f.device->shader==f.shader&&f.device->constants==before);
  if(accepted){auto entry=manager.inspectShader(7,f.device).entry;assert(entry);
   assert(bool(entry->weaponPreservedClone)==(a.kind()==Kind::WeaponGuiQuad)&&!entry->preservedClone);
  }
  assert(!resolvePlaneFixture(r.core,r.draw,r.emission,&r.source,r.evidence,r.plane,true,true,f.device,role).valid());
  stop(manager);++checks;
 }
 assert(FakeRefs::live==0);return checks;
}
static unsigned deploymentCoverCases(const std::vector<DWORD>& words) {
 enum class Case {
  Single, Pair, Four, MissingSight, MissingRole, PartialPlane, MixedRows, UploadChanged,
  Map, Slow, LegacyForeground, GameplayForeground, LegacyUnprovedCover
 };
 unsigned checks=0;
 for(auto scenario:{Case::Single,Case::Pair,Case::Four,Case::MissingSight,Case::MissingRole,
                    Case::PartialPlane,Case::MixedRows,Case::UploadChanged,Case::Map,Case::Slow,
                    Case::LegacyForeground,Case::GameplayForeground,Case::LegacyUnprovedCover}){
  const bool deployment=scenario!=Case::GameplayForeground;
  const bool foreground=scenario==Case::LegacyForeground||scenario==Case::GameplayForeground;
  Fixture f(words);
  Receipt r(f.device);
  auto upload=r.core.ticket.source;
  r.core=hud_batch::Core{};
  r.emission=hudbatchmath::Emission{};
  r.evidence.width=r.evidence.targetWidth=1600;
  r.evidence.height=r.evidence.targetHeight=900;
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();
  PacketMemory memory;
  const bool legacy=foreground||scenario==Case::LegacyUnprovedCover;
  const unsigned count=scenario==Case::Single?6:
      legacy||scenario==Case::Pair||scenario==Case::MixedRows?12:
      scenario==Case::Slow?21:24;
  // Recorded authored tank crosshair and box differ by one authored Y unit.
  // Both uploaded quads should resolve to the same stretch matrix.
  const hudcanvas::Plane crosshair{{
      {-500.5f,-401.5f,.5f},{499.5f,-401.5f,.5f},{499.5f,398.5f,.5f},
      {-500.5f,-401.5f,.5f},{499.5f,398.5f,.5f},{-500.5f,398.5f,.5f}
  }};
  for(unsigned first=0;first<count;){
   auto plane=crosshair;
   if(first)for(auto& v:plane)++v.y;
   if(!first&&scenario==Case::MixedRows)plane=r.plane;
   if((scenario==Case::PartialPlane&&first==12)||(foreground&&first))
    for(auto& v:plane){v.x=v.x*.25f+220;v.y*=.25f;}
   memory.set(r.draw.quad,first,plane);
   hud_batch::Production p;
   p.quad=r.draw.quad;p.thread=r.draw.thread;p.delta=count-first==3?3:6;
   p.count=first+p.delta;p.packet=p.quad+0x64+first*44;
   p.valid=p.guiScope=true;p.producer=r.draw.owner;
   assert(r.core.production(p)==hud_batch::MixedProducer);
   r.emission.observe(r.core.batch.generation,first,p.count,&r.source);
   const unsigned map=scenario==Case::Map&&first==12?12:0;
   const bool role=(scenario!=Case::MissingRole||first!=12)&&(!legacy||!first);
   const bool direct=!legacy||!first;
   const bool sight=deployment&&direct&&(scenario!=Case::MissingSight||first!=12);
   assert(packets->observe(r.core.batch.generation,p,map,map?1:0,memory,role,direct,false,sight));
   first=p.count;
  }
  upload.count=count;
  if(scenario==Case::UploadChanged)++memory.words[r.draw.quad+0x64+12*44];
  const bool fastUpload=packets->verifyUpload(r.core,upload,memory);
  assert(fastUpload==(scenario!=Case::Slow&&scenario!=Case::UploadChanged));
  const auto uploadResult=r.core.upload(upload);
  assert((uploadResult==hud_batch::Ok)==(scenario!=Case::UploadChanged));
  r.draw.count=count;r.draw.primitiveCount=count/3;
  const bool allowed=scenario==Case::Single||scenario==Case::Pair||scenario==Case::Four||foreground;
  const bool preflight=deployment&&(allowed||scenario==Case::PartialPlane||scenario==Case::MixedRows||scenario==Case::LegacyUnprovedCover);
  assert(packets->deploymentCoverBatchMatches(r.core.batch.generation,r.draw.quad,count)==preflight);
  assert(!packets->deploymentCoverBatchMatches(r.core.batch.generation+1,r.draw.quad,count));
  assert(!packets->deploymentCoverBatchMatches(r.core.batch.generation,r.draw.quad+1,count));
  assert(!packets->deploymentCoverBatchMatches(r.core.batch.generation,r.draw.quad,count+6));
  const auto candidates=Admission::candidates(r.core,r.draw,*packets);
  Admission::Decision decision;
  auto admission=Admission::resolve(r.core,r.draw,candidates,r.emission,&r.source,r.evidence,
      crosshair,fastUpload,*packets,true,f.device,decision,deployment);
  assert(admission.valid()==allowed);
  if(scenario==Case::PartialPlane||scenario==Case::MixedRows)
   assert(decision.canvas.batchReason==BatchGeometryReason::Mixed);
  if(allowed){
   assert(admission.kind()==Kind::WeaponGuiQuad&&!r.core.ticket.valid);
   assert(decision.canvas.plan.mapping==hudlayoutplan::Mapping::Stretch);
   assert(hudmath::close(decision.canvas.rows[0][0],2.f/800));
   assert(decision.canvas.coverFirstThenNative==foreground);
   Manager manager(true);
   const auto before=f.device->constants;
   const auto outcome=manager.draw(7,f.device,D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount,admission);
   assert(outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore));
   assert(f.device->shader==f.shader&&f.device->constants==before);
   assert(f.device->draws==(legacy?2u:1u)&&f.device->lastCount==(legacy?2u:count/3));
   stop(manager);
  }
  ++checks;
 }
 assert(FakeRefs::live==0);
 return checks;
}
static unsigned directCoverBatchCases(const std::vector<DWORD>& words){
 enum class Case { Accepted, NoDirectPicture, DirectOnSecond, UploadChanged, SetupFailure, DrawFailure, RestoreFailure, DeviceLost };
 unsigned checks=0;
 for(auto scenario:{Case::Accepted,Case::NoDirectPicture,Case::DirectOnSecond,Case::UploadChanged,
                    Case::SetupFailure,Case::DrawFailure,Case::RestoreFailure,Case::DeviceLost}){
  Fixture f(words);Receipt r(f.device);
  auto upload=r.core.ticket.source;r.core=hud_batch::Core{};r.emission=hudbatchmath::Emission{};
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();PacketMemory memory;
  auto small=r.plane;
  for(auto& v:small){v.x=v.x*.25f+220;v.y*=.25f;}
  memory.set(r.draw.quad,0,r.plane);memory.set(r.draw.quad,6,small);
  for(unsigned old:{0u,6u}){
   hud_batch::Production p{};
   p.quad=r.draw.quad;p.thread=r.draw.thread;p.delta=6;p.count=old+6;
   p.packet=p.quad+0x64+old*44;p.valid=p.guiScope=true;p.producer=r.draw.owner;
   r.core.production(p);
   r.emission.observe(r.core.batch.generation,old,p.count,&r.source);
   const bool direct=scenario==Case::DirectOnSecond?old==6:scenario!=Case::NoDirectPicture&&old==0;
   assert(packets->observe(r.core.batch.generation,p,0,0,memory,false,direct));
  }
  upload.count=12;
  if(scenario==Case::UploadChanged)++memory.words[r.draw.quad+0x64+44*6];
  const bool verified=packets->verifyUpload(r.core,upload,memory);
  assert(verified==(scenario!=Case::UploadChanged));
  const auto uploadResult=r.core.upload(upload);
  assert((uploadResult==hud_batch::Ok)==verified);
  r.draw.count=12;r.draw.primitiveCount=4;
  const bool eligible=scenario==Case::Accepted||scenario==Case::SetupFailure||scenario==Case::DrawFailure||
                      scenario==Case::RestoreFailure||scenario==Case::DeviceLost;
  const auto policy=CanvasPolicy::fastBatch(r.core,r.draw,r.emission,&r.source,r.evidence,*packets,true);
  assert(policy.coverFirstThenNative==eligible);
  if(eligible)assert(policy.kind==Kind::WeaponGuiQuad&&policy.plan.mapping==hudlayoutplan::Mapping::Stretch);
  if(scenario==Case::NoDirectPicture||scenario==Case::DirectOnSecond)
   assert(!policy&&policy.batchReason==BatchGeometryReason::Mixed);
  auto a=resolveAdmission(r.core,r.draw,r.emission,&r.source,r.evidence,hudcanvas::Plane{},false,true,*packets,f.device);
  assert(a.valid()==eligible&&!r.core.ticket.valid);
  f.device->failCreate=scenario==Case::SetupFailure;
  f.device->failDraw=scenario==Case::DrawFailure;
  f.device->failRestore=scenario==Case::RestoreFailure;
  if(scenario==Case::DeviceLost)f.device->cooperativeAfterDraw=D3DERR_DEVICELOST;
  Manager manager(true);const auto before=f.device->constants;
  const auto outcome=manager.draw(7,f.device,D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount,a);
  if(outcome.disposition==Disposition::NativeFallback){
   assert(!outcome.submitted&&SUCCEEDED(outcome.restore));
   f.device->DrawPrimitive(D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount);
  }
  if(scenario!=Case::RestoreFailure&&scenario!=Case::DeviceLost)assert(f.device->shader==f.shader&&f.device->constants==before);
  if(scenario==Case::Accepted){
   assert(outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore));
   assert(f.device->draws==2&&f.device->lastStart==r.draw.start+6&&f.device->lastCount==2);
   assert(f.device->lastDrawConstants==before);
   assert(f.device->sets==2&&f.device->constantSets==2);
  }else if(scenario==Case::DrawFailure){
   assert(outcome.submitted&&FAILED(outcome.draw)&&SUCCEEDED(outcome.restore));
   assert(outcome.disposition==Disposition::Submitted&&f.device->draws==1);
   assert(f.device->lastStart==r.draw.start&&f.device->lastCount==2&&f.device->lastDrawConstants!=before);
  }else if(scenario==Case::RestoreFailure){
   assert(outcome.submitted&&SUCCEEDED(outcome.draw)&&FAILED(outcome.restore)&&!manager.nativeFallbackSafe());
   assert(outcome.disposition==Disposition::RestorationFailed&&f.device->draws==1);
   assert(f.device->lastStart==r.draw.start&&f.device->lastCount==2&&f.device->lastDrawConstants!=before);
   f.device->failRestore=false; // Let the owning render-thread drain retry.
  }else if(scenario==Case::DeviceLost){
   assert(outcome.disposition==Disposition::Submitted&&outcome.submitted&&outcome.draw==D3DERR_DEVICELOST);
   assert(SUCCEEDED(outcome.restore)&&f.device->draws==1&&manager.cacheLive()==0);
  }else{
   assert(outcome.disposition==Disposition::NativeFallback&&!outcome.submitted);
   assert(f.device->draws==1&&f.device->lastStart==r.draw.start&&f.device->lastCount==4);
   assert(f.device->sets==0&&f.device->constantSets==0);
  }
  stop(manager);
  if(scenario!=Case::DeviceLost)assert(f.device->shader==f.shader&&f.device->constants==before);
  ++checks;
 }
 assert(FakeRefs::live==0);return checks;
}
static unsigned mixedPassiveDrawCases(const std::vector<DWORD>& words){
 enum class Case { Ordered, SetupFailure, SecondDrawFailure, RestoreFailure, LostAfterNative, LostAfterCorrected };
 unsigned checks=0;
 for(auto scenario:{Case::Ordered,Case::SetupFailure,Case::SecondDrawFailure,
                    Case::RestoreFailure,Case::LostAfterNative,Case::LostAfterCorrected}){
  Fixture f(words);Receipt r(f.device);
  auto upload=r.core.ticket.source;
  r.core=hud_batch::Core{};r.emission=hudbatchmath::Emission{};
  r.evidence.width=r.evidence.targetWidth=1600;r.evidence.height=r.evidence.targetHeight=900;
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();
  PacketMemory memory;
  const hudcanvas::Plane plate{{{371.3333f,261,.5f},{771.3333f,261,.5f},{771.3333f,300,.5f},
                                {371.3333f,261,.5f},{771.3333f,300,.5f},{371.3333f,300,.5f}}};
  const bool correctedFirst=scenario==Case::RestoreFailure;
  const unsigned deltas[]={6,3,6,3,6};
  unsigned count=0;
  for(unsigned i=0;i<5;++i){
   const bool corner=(i==1||i==2)!=correctedFirst;
   memory.set(r.draw.quad,count,!corner&&i==0?r.plane:plate);
   hud_batch::Production p;
   p.quad=r.draw.quad;p.thread=r.draw.thread;p.delta=deltas[i];p.count=count+p.delta;
   p.packet=p.quad+0x64+44*count;p.valid=p.guiScope=true;p.producer=r.draw.owner;
   assert(r.core.production(p)==hud_batch::MixedProducer);
   r.emission.observe(r.core.batch.generation,count,p.count,&r.source);
   assert(packets->observe(r.core.batch.generation,p,0,0,memory,false,false,corner,false));
   count=p.count;
  }
  upload.count=count;
  packets->verifyUpload(r.core,upload,memory);
  assert(r.core.upload(upload)==hud_batch::Ok);
  r.draw.count=count;r.draw.primitiveCount=count/3;
  const auto candidates=Admission::candidates(r.core,r.draw,*packets);
  Admission::Decision decision;
  auto a=Admission::resolve(r.core,r.draw,candidates,r.emission,&r.source,r.evidence,
     r.plane,false,*packets,true,f.device,decision,false,true);
  assert(a.valid()&&a.kind()==Kind::GeneralGuiQuad&&!r.core.ticket.valid);
  const auto& plan=decision.canvas.mixedHud;
  assert(plan.count==3&&plan.valid(count));
  assert(plan.runs[0].first==0&&plan.runs[0].vertices==6&&plan.runs[0].corrected==correctedFirst);
  assert(plan.runs[1].first==6&&plan.runs[1].vertices==9&&plan.runs[1].corrected!=correctedFirst);
  assert(plan.runs[2].first==15&&plan.runs[2].vertices==9&&plan.runs[2].corrected==correctedFirst);

  std::vector<IDirect3DDevice9::DrawCall> calls;
  f.device->drawTrace=&calls;
  f.device->failConstantsBind=scenario==Case::SetupFailure;
  f.device->failDrawAt=scenario==Case::SecondDrawFailure?2u:0u;
  f.device->failRestore=scenario==Case::RestoreFailure;
  const bool lost=scenario==Case::LostAfterNative||scenario==Case::LostAfterCorrected;
  if(lost){
   f.device->cooperativeAfterDraw=D3DERR_DEVICELOST;
   f.device->cooperativeAfterDrawAt=scenario==Case::LostAfterNative?1u:2u;
  }
  Manager manager(true);
  const auto before=f.device->constants;
  const auto outcome=manager.draw(7,f.device,D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount,a);
  assert(!a.valid());
  if(scenario==Case::SetupFailure){
   assert(!outcome.submitted&&!outcome.applied&&outcome.disposition==Disposition::NativeFallback);
   assert(calls.empty()&&manager.nativeFallbackSafe()&&SUCCEEDED(outcome.restore));
   assert(f.device->shader==f.shader&&f.device->constants==before);
   f.device->DrawPrimitive(D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount);
   assert(calls.size()==1&&calls[0].start==r.draw.start&&calls[0].count==r.draw.primitiveCount);
   assert(calls[0].nativeShader&&calls[0].constants==before);
  }else{
   const unsigned submitted=scenario==Case::Ordered?3u:
      scenario==Case::SecondDrawFailure||scenario==Case::LostAfterCorrected?2u:1u;
   assert(outcome.submitted&&calls.size()==submitted&&f.device->draws==submitted);
   assert(outcome.applied==(scenario!=Case::LostAfterNative));
   for(unsigned i=0;i<submitted;++i){
    assert(calls[i].start==r.draw.start+plan.runs[i].first&&calls[i].count==plan.runs[i].vertices/3);
    assert(calls[i].nativeShader==!plan.runs[i].corrected);
    assert((calls[i].constants==before)==!plan.runs[i].corrected);
   }
   if(scenario==Case::RestoreFailure){
    assert(outcome.disposition==Disposition::RestorationFailed&&FAILED(outcome.restore));
    assert(!manager.nativeFallbackSafe());
    f.device->failRestore=false;
   }else{
    assert(outcome.disposition==Disposition::Submitted&&SUCCEEDED(outcome.restore));
    assert(SUCCEEDED(outcome.draw)==(scenario==Case::Ordered));
    if(lost)assert(outcome.draw==D3DERR_DEVICELOST&&manager.cacheLive()==0);
   }
  }
  stop(manager);
  if(!lost)assert(f.device->shader==f.shader&&f.device->constants==before);
  ++checks;
 }
 assert(FakeRefs::live==0);
 return checks;
}
int main(int argc,char**argv){
#if defined(_WIN32)
 if(argc==3 && std::string(argv[1])=="--quarantine-child"){quarantineCase(load(argv[2]));}
#endif
 // Legacy "tex" fixtures are custom Chat programs with position remapping.
 // Exercise ordinary paths with the actual stock FFP; special Chat fallback
 // is explicitly covered by position_compat_test.
 assert(argc==2);const auto words=load(argv[1],"position_compat/bf2-vsFFP-vs_3_0.bin");
 unsigned checks=weaponGuiCases(words)+directCoverBatchCases(words)+deploymentCoverCases(words)+mixedPassiveDrawCases(words);
 // Optional reporting reads cannot authorize a draw, add one, or change restoration.
 {Fixture f(words);Receipt r(f.device);Manager m(true);auto a=r.admit();const auto before=f.device->constants;PositionProbe probe;
  auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,a,&probe);
  assert(o.submitted&&o.applied&&f.device->draws==1&&f.device->constants==before&&f.device->shader==f.shader);
  assert(std::string(o.reason)=="ok"&&std::string(o.setupStage)=="draw");
  assert(probe.inspectedShader==uintptr_t(f.shader)&&probe.inspectedWords==words);
  assert(probe.inspectedConstantsCaptured&&probe.inspectedBooleansCaptured&&probe.inspectedConstants.size()==256);
  assert(std::memcmp(probe.inspectedConstants.data(),before.data(),256*16)==0);
  assert(std::memcmp(probe.inspectedBooleans.data(),f.device->booleans.data(),16*sizeof(BOOL))==0);
  assert(probe.originalCaptured&&probe.boolsCaptured&&probe.originalWords==words&&probe.constants.size()==256);
  assert(probe.boundObserved&&probe.shaderMatched&&probe.constantsMatched&&probe.selected==probe.bound);
  const unsigned draws=f.device->draws,sets=f.device->sets;const int refs=FakeRefs::live;
  probe.afterBinding(f.device);assert(probe.boundObserved&&!probe.shaderMatched&&!probe.constantsMatched);
  PositionProbe unavailable;D3DCAPS9 caps;f.device->failSnapshot=true;unavailable.before(f.device,f.shader,f.shader,0,probe.selected,caps);f.device->failSnapshot=false;
  assert(!unavailable.originalCaptured&&FAILED(unavailable.originalHr));
  assert(f.device->draws==draws&&f.device->sets==sets&&FakeRefs::live==refs&&f.device->constants==before);
  for(unsigned fault=0;fault<2;++fault){Receipt next(f.device);auto nextAdmission=next.admit();PositionProbe incomplete;
   f.device->failWideProbeRead=fault==0;f.device->failBoundProbeRead=fault==1;
   const auto stillDrawn=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,nextAdmission,&incomplete);
   f.device->failWideProbeRead=f.device->failBoundProbeRead=false;
   assert(stillDrawn.applied&&stillDrawn.submitted&&SUCCEEDED(stillDrawn.draw)&&SUCCEEDED(stillDrawn.restore));
   assert(fault==0?!incomplete.originalCaptured:!incomplete.boundObserved);
   assert(fault==0?!incomplete.inspectedConstantsCaptured:incomplete.inspectedConstantsCaptured);
   assert(f.device->draws==draws+fault+1&&f.device->constants==before&&f.device->shader==f.shader);
  }
  stop(m);++checks;
 }
 // Clone failure occurs before the complete shader/constant snapshot. The
 // bounded probe may report cached bytes for this current shader independently.
 {Fixture f(words);Receipt r(f.device);Manager m(true);auto a=r.admit();PositionProbe probe;f.device->failCreate=true;
  const auto before=f.device->constants;const auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,a,&probe);
  assert(!o.submitted&&!o.applied&&std::string(o.setupStage)=="ensure-clone"&&std::string(o.reason)=="setup_failed");
  assert(!probe.originalCaptured&&!probe.boundObserved&&probe.inspectedShader==uintptr_t(f.shader)&&probe.inspectedWords==words);
  assert(probe.inspectedConstantsCaptured&&probe.inspectedBooleansCaptured&&probe.inspectedConstants.size()==256);
  assert(std::memcmp(probe.inspectedConstants.data(),before.data(),256*16)==0);
  assert(f.device->draws==0&&f.device->shader==f.shader&&f.device->constants==before);stop(m);++checks;
 }
 // Actual fast-append boundaries across a complete batch: one matrix, one draw.
 for(unsigned scenario=0;scenario<11;++scenario){Fixture f(words);Receipt r(f.device);PacketMemory memory;static hudgui::FastBatchReceipt packets;
  hudcanvas::Plane first=r.plane,second=r.plane;
  if(scenario!=1&&scenario!=2)for(auto& v:first){v.x*=.25f;v.y*=.25f;}
  if(scenario!=1&&scenario!=2&&scenario!=3)for(auto& v:second){v.x=v.x*.25f+220;v.y*=.25f;}
  if(scenario==2){for(auto& v:first){v.x*=1.5f;v.y*=1.5f;}second=first;}
  if(scenario==4)second[0].x+=3;
  memory.set(r.draw.quad,0,first);memory.set(r.draw.quad,6,second);
  hud_batch::Production p;p.quad=r.draw.quad;p.thread=7;p.count=p.delta=6;p.packet=p.quad+0x64;p.valid=p.guiScope=true;p.producer=r.draw.owner;
  // A mixed ordinary/Map stream can exercise native fast geometry without
  // supplying the complete Map ownership needed by the separate Map route.
  assert(packets.observe(r.core.batch.generation,p,0,memory));
  p.count=scenario==7?9:12;p.delta=scenario==7?3:6;p.packet+=44*6;if(scenario==6)p.guiScope=false;
  r.core.production(p);assert(packets.observe(r.core.batch.generation,p,4,memory));
  r.emission.observe(r.core.batch.generation,6,p.count,&r.source);auto u=r.core.ticket.source;u.count=p.count;
  if(scenario==5)++memory.words[r.draw.quad+0x64+44*6];
  const bool verified=packets.verifyUpload(r.core,u,memory);
  assert(verified==(scenario!=5&&scenario!=7));
  r.core.upload(u);r.draw.count=p.count;r.draw.primitiveCount=p.count/3;
  if(scenario==8)++packets.generation;
  if(scenario==9)r.draw.streamOffset=4;
  if(scenario==10)r.draw.shaderStructural=false;
  const auto policy=CanvasPolicy::fastBatch(r.core,r.draw,r.emission,&r.source,r.evidence,packets,true);
  if(scenario==3)assert(!policy&&policy.batchReason==BatchGeometryReason::Mixed);
  if(scenario==4)assert(!policy&&policy.batchReason==BatchGeometryReason::Geometry);
  if(scenario==7)assert(!policy&&policy.batchReason==BatchGeometryReason::Slow&&packets.slow==1);
  auto a=resolveAdmission(r.core,r.draw,r.emission,&r.source,r.evidence,hudcanvas::Plane{},false,true,packets,f.device);
  assert(a.valid()==(scenario<3));assert(!r.core.ticket.valid);
  Manager m(true);const auto before=f.device->constants;auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount,a);
  if(o.disposition==Disposition::NativeFallback)f.device->DrawPrimitive(D3DPT_TRIANGLELIST,r.draw.start,r.draw.primitiveCount);
  assert(f.device->draws==1&&f.device->lastCount==r.draw.primitiveCount&&f.device->shader==f.shader&&f.device->constants==before);
  assert(o.submitted==(scenario<3));if(scenario>=3)assert(f.device->sets==0);
  if(scenario<3){const auto rw=rewritePosition(words,hudp0::Caps{});const float x=f.device->lastDrawConstants[rw.constantBase*4];assert(scenario==0?x<2.f/800:x==2.f/800);}
  assert(packets.mapScopes==4&&packets.mapVertices==p.delta&&packets.mapBounds.valid&&!packets.mapUploaded);stop(m);++checks;
 }
 // General GUI uses the same owned shader/state machinery, without tick identity.
 for(unsigned shape=0;shape<3;++shape){Fixture f(words);Receipt r(f.device);
  if(shape==0)for(auto& v:r.plane){v.x=v.x*.25f+250;v.y=v.y*.25f-180;}
  if(shape==2)for(auto& v:r.plane){v.x*=1.5f;v.y*=1.5f;}
  assert(!r.core.batch.allFreshTicks&&r.core.batch.allObservedGui);
  const auto probe=CanvasPolicy::single(r.core,r.draw,r.emission,&r.source,r.evidence,r.plane,true,true);
  assert(probe&&r.core.ticket.valid);auto a=r.admit();
  const Kind expected=shape==0?Kind::GeneralGuiQuad:(shape==1?Kind::FullCanvas:Kind::OverscanCanvas);
  assert(a.valid()&&a.kind()==expected&&!r.core.ticket.valid);
  Manager m(true);const auto before=f.device->constants;auto o=invoke(m,f.device,a);
  assert(o.submitted&&o.applied&&f.device->draws==1&&f.device->shader==f.shader&&f.device->constants==before);
  const auto rewritten=rewritePosition(words,hudp0::Caps{});const float x=f.device->lastDrawConstants[rewritten.constantBase*4];
  assert(shape==0?x<2.f/800:x==2.f/800);assert(!r.admit().valid());stop(m);++checks;
 }
 for(unsigned fault=0;fault<16;++fault){Fixture f(words);Receipt r(f.device,12,false,false,fault!=13);
  for(auto& v:r.plane){v.x*=.25f;v.y*=.25f;}
  bool uploaded=true,halfPixel=true;
  if(fault==0)uploaded=false;
  if(fault==1)halfPixel=false;
  if(fault==2)++r.emission.generation;
  if(fault==3)r.source.domainSites=0;
  if(fault==4)r.evidence.viewportObserved=false;
  if(fault==5)r.core.ticket.valid=false;
  if(fault==6)r.draw.shaderStructural=false;
  if(fault==7)++r.draw.owner.device;
  if(fault==8)r.draw.streamOffset=4;
  if(fault==9)r.plane[0].x=0;
  if(fault==10)++r.source.epoch;
  if(fault==11)++r.draw.start;
  if(fault==12){r.draw.count=12;r.draw.primitiveCount=4;}
  if(fault==14){auto changed=r.plane;changed[0].x+=1;assert(!verifyPlaneUpload(r.core,true,r.core.batch.generation,r.plane,true,changed));}
  if(fault==15)r.source.width=1066;
  auto a=r.admit(uploaded,halfPixel,f.device);assert(!a.valid()&&!r.core.ticket.valid);
  Manager m(true);const auto o=invoke(m,f.device,a);assert(!o.submitted&&f.device->draws==1&&f.device->sets==0);stop(m);++checks;
 }
 for(unsigned fault=0;fault<4;++fault){Fixture f(words);Receipt r(f.device);
  for(auto& v:r.plane){v.x*=.25f;v.y*=.25f;}
  f.device->offscreen=fault==0;f.device->zwrite=fault==1;f.device->stencil=fault==2;f.device->failSnapshot=fault==3;
  auto a=r.admit();assert(a.valid());Manager m(true);auto o=invoke(m,f.device,a);
  assert(!o.submitted&&f.device->draws==1&&f.device->sets==0);stop(m);++checks;
 }
 assert(FakeRefs::live==0);

 // A genuinely complete two-quad GUI batch remains unmodified, not merely a
 // mismatching draw-count negative fixture. No mixed fullscreen/GUI split here.
 {Fixture f(words);Receipt r(f.device);auto u=r.core.ticket.source;
  hud_batch::Production p;p.quad=r.draw.quad;p.thread=r.draw.thread;p.count=12;p.delta=6;
  p.packet=p.quad+0x64+44*6;p.valid=p.guiScope=true;p.producer=r.draw.owner;
  assert(r.core.production(p)==hud_batch::MixedProducer);
  r.emission.observe(r.core.batch.generation,6,12,&r.source);u.count=12;assert(r.core.upload(u)==hud_batch::Ok);
  r.draw.count=12;r.draw.primitiveCount=4;assert(r.core.wantsCompleteBatchStream(r.draw));
  auto a=r.admit();assert(!a.valid()&&a.reason()==unsigned(AdmissionReason::Provenance)&&!r.core.ticket.valid);
  const auto& fallback=r.core.samples[(r.core.stats.samples-1)%hud_batch::SampleCapacity];
  assert(fallback.policy==unsigned(hud_batch::BatchPolicy::SinglePictureDiagnostic)&&fallback.reason==hud_batch::MixedProducer);++checks;
 }
 // PUREDEVICE metadata is not a substitute for testing the actual getters.
 // Readable translated devices can apply; unavailable state/constant/caps
 // still rejects before the first shader or constant write, with one native draw.
 for(unsigned fault=0;fault<4;++fault){Fixture f(words);Manager m(true);f.device->creationFlags=D3DCREATE_PUREDEVICE;
  f.device->failState=fault==1;f.device->failSnapshot=fault==2;f.device->failCaps=fault==3;
  const auto before=f.device->constants;auto a=admit(f.device);auto o=invoke(m,f.device,a);
  assert(f.device->draws==1&&f.device->shader==f.shader&&f.device->constants==before);
  if(fault==0)assert(o.submitted&&o.applied&&f.device->sets==2&&f.device->constantSets==2);
  else assert(!o.submitted&&!o.applied&&o.disposition==Disposition::NativeFallback&&f.device->sets==0&&f.device->constantSets==0);
  stop(m);++checks;
 }
 assert(FakeRefs::live==0);
 for(bool tick:{false,true})for(unsigned fault=0;fault<13;++fault){Fixture f(words);Manager m(true);Receipt first(f.device,12,tick);auto warm=tick?first.admit(false,true,f.device):first.admit();assert(invoke(m,f.device,warm).submitted);const unsigned sets=f.device->sets,constantSets=f.device->constantSets;const int refs=FakeRefs::live;
  switch(fault){case 0:f.device->offscreen=true;break;case 1:f.device->extraRT=true;f.device->extraResult=S_OK;break;case 2:f.device->zwrite=1;break;case 3:f.device->stencil=1;break;case 4:f.device->failTarget=true;break;case 5:f.device->failChain=true;break;case 6:f.device->chain->failBack=true;break;case 7:f.device->primary->failIdentity=true;break;case 8:f.device->extraResult=E_FAIL;break;case 9:f.device->extraResult=S_OK;break;case 10:f.device->extraRT=true;break;case 11:f.device->failState=true;break;case 12:f.device->numRTs=5;break;}
  Receipt second(f.device,12,tick);auto a=tick?second.admit(false,true,f.device):second.admit();assert(a.valid());auto o=invoke(m,f.device,a);assert(!o.applied&&!o.submitted&&o.disposition==Disposition::NativeFallback&&f.device->draws==2&&f.device->sets==sets&&f.device->constantSets==constantSets&&FakeRefs::live==refs);assert(m.hits()==0&&o.protection!=ProtectionReason::Admitted);assert(f.device->primary->refs==2&&f.device->other->refs==1&&f.device->chain->refs==1);
  f.device->offscreen=f.device->extraRT=f.device->failTarget=f.device->failChain=f.device->chain->failBack=f.device->primary->failIdentity=f.device->failState=false;
  f.device->zwrite=f.device->stencil=0;f.device->extraResult=D3DERR_NOTFOUND;f.device->numRTs=4;
  Receipt third(f.device,12,tick);auto recovered=tick?third.admit(false,true,f.device):third.admit();assert(invoke(m,f.device,recovered).submitted&&f.device->draws==3&&m.hits()==1&&m.builds()==1);
  stop(m);++checks;
 }
 for(unsigned mode=0;mode<2;++mode){Fixture f(words);Manager m(true);if(mode==0){f.device->stencil=1;f.device->stencilMask=0;}else{f.device->offscreen=true;f.device->other->identity=f.device->primary;}auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);stop(m);++checks;}
 assert(FakeRefs::live==0);
 for(unsigned mode=0;mode<3;++mode){Fixture f(words);Receipt r(f.device,12,false,mode!=0,mode==2,mode==1);assert(!r.core.batch.allObservedGui);auto a=r.admit();assert(!a.valid()&&!r.core.ticket.valid);Manager m(true);auto o=invoke(m,f.device,a);assert(!o.applied&&!o.submitted&&f.device->draws==1&&f.device->sets==0);stop(m);++checks;}
 {Fixture f(words);Receipt r(f.device,12,true,true,false,false);assert(!r.core.batch.allObservedGui);auto a=r.admit(false,true,f.device);assert(a.valid());Manager m(true);auto o=invoke(m,f.device,a);assert(o.submitted);stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Receipt r(f.device,12,true);assert(!acceptPlaneCapture(r.core,false));assert(r.core.batch.poisoned&&!r.admit(false,true,f.device).valid());++checks;}

 for(bool readable:{true,false}){Fixture f(words);Receipt r(f.device,12,true);auto current=r.plane;current[0].x+=1;
  assert(!verifyPlaneUpload(r.core,true,r.core.batch.generation,r.plane,readable,current));
  assert(r.core.batch.poisoned&&!r.core.ticket.valid&&!r.core.wantsWholeBatchStream(r.draw));assert(!r.admit(false,true,f.device).valid());++checks;}

 {Fixture f(words);Receipt r(f.device,12,true);auto policy=CanvasPolicy::single(r.core,r.draw,r.emission,&r.source,r.evidence,r.plane,true,true);assert(policy&&r.core.ticket.valid);auto a=r.admit();assert(a.valid()&&!r.core.ticket.valid);Manager m(true);invoke(m,f.device,a);stop(m);++checks;}

 for(HRESULT hr:{E_FAIL,D3DERR_INVALIDCALL,HRESULT(1)}){Fixture f(words);Manager m(true);f.device->cooperativeResult=hr;auto a=admit(f.device);auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,a);assert(o.disposition==Disposition::RestorationFailed&&!o.submitted&&!m.nativeFallbackSafe()&&m.cacheLive()==0&&f.device->stateCalls==0);assert(m.requestStop()==StopStatus::Busy&&m.serviceStop(7)==StopStatus::Busy);++checks;}
 {Fixture f(words);Manager m(true);f.device->cooperativeAfterDraw=D3DERR_DEVICELOST;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.submitted&&o.disposition==Disposition::Submitted&&f.device->draws==1&&m.cacheLive()==0);assert(f.device->sets==1&&f.device->constantSets==1);stop(m);++checks;}
 // Unknown driver status intentionally retains possibly dirty COM state forever.
 // Verify in a subprocess terminated by OS; never fabricate cleanup of quarantine.
 {
#if defined(_WIN32)
 const char* childArgs[]={argv[0],"--quarantine-child",argv[1],nullptr};
 const intptr_t childStatus=_spawnv(_P_WAIT,argv[0],childArgs);assert(childStatus==0);
#else
 const pid_t child=fork();assert(child>=0);if(child==0)quarantineCase(words);
 int status=0;assert(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
#endif
 ++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);f.device->cooperativeResult=D3DERR_DEVICELOST;auto a=admit(f.device);auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,a);assert(!o.submitted&&!a.valid()&&f.device->stateCalls==0&&f.device->draws==0&&m.cacheLive()==0);assert(!m.deviceReady(7,f.device)&&f.device->stateCalls==0);stop(m);++checks;}
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);unsigned calls=f.device->stateCalls;f.device->cooperativeResult=D3DERR_DEVICENOTRESET;assert(m.requestStop()==StopStatus::Busy);assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0&&f.device->stateCalls==calls&&f.device->refs==1&&f.shader->refs==2);++checks;}
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);auto* original=f.device->shader;assert(f.device->resetForTest(true)==D3D_OK&&f.device->shader==original);assert(m.deviceReady(7,f.device));auto b=admit(f.device);auto o=invoke(m,f.device,b);assert(o.submitted&&m.builds()==1&&m.hits()==1&&f.device->shader==original);stop(m);++checks;}
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);assert(FAILED(f.device->resetForTest(false)));unsigned calls=f.device->stateCalls;auto b=admit(f.device);auto o=m.draw(7,f.device,D3DPT_TRIANGLELIST,12,2,b);assert(!o.submitted&&f.device->stateCalls==calls&&m.cacheLive()==0);assert(!m.deviceReady(7,f.device)&&f.device->stateCalls==calls);assert(m.beforeReset(7)&&f.device->stateCalls==calls);stop(m);++checks;}
 {Fixture f(words);Manager m(true);f.device->failRestore=true;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.disposition==Disposition::RestorationFailed);unsigned calls=f.device->stateCalls;f.device->cooperativeResult=D3DERR_DEVICELOST;assert(m.requestStop()==StopStatus::Busy);assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0&&f.device->stateCalls==calls);++checks;}
 assert(FakeRefs::live==0);
 for(unsigned fault=0;fault<12;++fault){Fixture f(words);Receipt r(f.device);bool uploaded=true,halfPixel=true;
  if(fault==0)uploaded=false;
  if(fault==1)halfPixel=false;
  if(fault==2)++r.emission.generation;
  if(fault==3)r.source.domainSites=0;
  if(fault==4)r.evidence.viewportObserved=false;
  if(fault==5)r.core.ticket.valid=false;
  if(fault==6)r.draw.shaderStructural=false;
  if(fault==7)++r.draw.owner.device;
  if(fault==8)r.draw.streamOffset=4;
  if(fault==9)r.plane[0].x=0;
  if(fault==10)++r.source.epoch;
  if(fault==11)++r.draw.start;
  auto a=r.admit(uploaded,halfPixel,f.device);assert(!a.valid()&&!r.core.ticket.valid);++checks;
 }
 assert(FakeRefs::live==0);
 for(bool multi:{false,true}){Fixture f(words);Receipt r(f.device,12,true,multi);assert(r.core.batch.pure==!multi);auto a=r.admit(false,true,f.device);assert(a.valid()&&!r.core.ticket.valid);Manager m(true);auto o=invoke(m,f.device,a);assert(o.applied&&o.submitted&&f.device->draws==1);auto rewritten=rewritePosition(words,hudp0::Caps{});const float x=f.device->lastDrawConstants[rewritten.constantBase*4];const float y=f.device->lastDrawConstants[rewritten.constantBase*4+5];assert(std::fabs(x*1920+y*1080)<1e-5f);assert(x<2.f/800);assert(!r.admit(false,true,f.device).valid());stop(m);++checks;}
 {Fixture f(words);Receipt r(f.device);assert(!r.admit(false,true,f.device).valid()&&!r.core.ticket.valid);++checks;}
 {Fixture f(words);Receipt r(f.device,12,true,true);r.source.width=1400;assert(!r.admit(false,true,f.device).valid()&&!r.core.ticket.valid);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);auto rewritten=rewritePosition(words,hudp0::Caps{});const unsigned slot=rewritten.constantBase*4;assert(f.device->lastDrawConstants[slot]==2.f/800);assert(f.device->lastDrawConstants[slot+5]==-2.f/600);assert(f.device->lastDrawConstants[slot+3]==(2.f/800)*.5f-1.f/1920);assert(f.device->lastDrawConstants[slot+7]==(-2.f/600)*.5f+1.f/1080);stop(m);++checks;}
 assert(FakeRefs::live==0);
 for(const std::string variant:{"baseline","candidate"})for(const std::string pass:{"notex","masked","tex"}){
  const auto input=load(argv[1],variant+"__QuadWithTexture__"+pass+"__VS.bin");const auto rewritten=rewritePosition(input,hudp0::Caps{});assert(rewritten.words.size()==input.size()+19);
  std::vector<bool> allowed(input.size(),false);
  for(const auto& ins:rewritten.program.instructions){if(ins.opcode==0||ins.opcode==31||ins.opcode==81||(ins.opcode>=40&&ins.opcode<=43))continue;const auto d=input[ins.at+1];if(hudp0::type(d)==6&&hudp0::number(d)==unsigned(rewritten.program.positionOutput))allowed[ins.at+1]=true;}
  unsigned changes=0;
  for(size_t i=0;i<input.size()-1;++i){if(!allowed[i])assert(input[i]==rewritten.words[i]);else {assert(hudp0::type(rewritten.words[i])==0&&hudp0::number(rewritten.words[i])==rewritten.scratchTemp);assert((input[i]&~(0x70001800u|0x7ffu))==(rewritten.words[i]&~(0x70001800u|0x7ffu)));++changes;}}
  assert(changes&&rewritten.words.back()==0x0000ffffu);
  for(uint32_t marker:{0x41473048u,0x42503048u,0x43463048u}){auto derived=rewritten.words;derived[input.size()]=marker;bool rejected=false;try{rewritePosition(derived,hudp0::Caps{});}catch(const hudp0::Error& e){rejected=std::string(e.what())=="owned_tick_clone_already_present";}assert(rejected);}++checks;
 }
 {Fixture f(words);Manager m(true);auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.applied&&o.submitted&&f.device->draws==1);stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Manager m;int releases=FakeRefs::releases;assert(m.requestStop()==StopStatus::Busy);assert(m.requestStop()==StopStatus::Busy);assert(m.cacheLive()==0&&FakeRefs::releases==releases);assert(m.serviceStop(7)==StopStatus::Drained);++checks;}
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);auto b=admit(f.device);auto o=invoke(m,f.device,b,12,8);assert(o.disposition==Disposition::Busy&&!o.submitted&&f.device->draws==1&&b.valid());stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.disposition==Disposition::NativeFallback&&f.device->draws==1&&m.cacheLive()==0);stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);auto initial=f.device->constants;auto a=admit(f.device);auto moved=std::move(a);assert(!a.valid()&&moved.valid());auto o=invoke(m,f.device,moved);assert(o.submitted&&o.applied&&f.device->draws==1&&f.device->lastStart==12&&f.device->lastCount==2&&m.cacheLive()==1&&m.builds()==1&&f.device->shader==f.shader&&f.device->constants==initial);assert(f.device->refs==2&&f.shader->refs==3);auto b=admit(f.device);invoke(m,f.device,b);assert(m.hits()==1&&m.builds()==1&&f.device->creates==1&&f.device->draws==2);
 int releases=FakeRefs::releases;std::thread external([&]{assert(m.requestStop()==StopStatus::Busy);});external.join();assert(FakeRefs::releases==releases&&m.cacheLive()==1);assert(m.requestStop()==StopStatus::Busy);assert(m.serviceStop(8)==StopStatus::Busy&&FakeRefs::releases==releases);assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0&&f.device->refs==1&&f.shader->refs==2);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words),g(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);auto b=admit(g.device);invoke(m,g.device,b);assert(m.builds()==2&&m.cacheLive()==1&&f.device->refs==1&&f.shader->refs==2&&g.device->refs==2);stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);auto a=admit(f.device);invoke(m,f.device,a);auto* replacement=new IDirect3DVertexShader9(words);f.device->nativeShader=replacement;f.device->SetVertexShader(replacement);auto b=admit(f.device);invoke(m,f.device,b);assert(m.builds()==2&&m.hits()==0&&m.cacheLive()==2&&f.shader->refs==2&&replacement->refs==3);stop(m);replacement->Release();++checks;}
 assert(FakeRefs::live==0);
 for(unsigned fault=0;fault<4;++fault){Fixture f(words);Manager m(true);f.device->failCreate=fault==0;f.device->failSnapshot=fault==1;f.device->failBind=fault==2;f.device->failConstantsBind=fault==3;auto before=f.device->constants;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.disposition==Disposition::NativeFallback&&!o.submitted&&f.device->draws==1&&f.device->shader==f.shader&&f.device->constants==before);const char* stages[]={"ensure-clone","snapshot-constants","bind-shader","bind-constants"};assert(std::string(o.reason)=="setup_failed"&&std::string(o.setupStage)==stages[fault]);stop(m);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);f.device->failDraw=true;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.submitted&&FAILED(o.draw)&&o.disposition==Disposition::Submitted&&f.device->draws==1);stop(m);++checks;}
 assert(FakeRefs::live==0);
 for(bool preDraw:{false,true}){Fixture f(words);Manager m(true);f.device->failRestore=true;f.device->failBind=preDraw;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.disposition==Disposition::RestorationFailed&&o.submitted==!preDraw&&f.device->draws==(preDraw?0u:1u)&&m.cacheLive()==1);assert(m.requestStop()==StopStatus::Busy);int releases=FakeRefs::releases;assert(m.cacheLive()==1&&FakeRefs::releases==releases);assert(m.serviceStop(7)==StopStatus::Busy&&m.cacheLive()==1);f.device->failRestore=false;assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);f.device->failConstantsRestore=true;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.disposition==Disposition::RestorationFailed&&o.submitted&&f.device->draws==1);assert(m.requestStop()==StopStatus::Busy);assert(m.serviceStop(7)==StopStatus::Busy);assert(m.cacheLive()==1);f.device->failConstantsRestore=false;assert(m.serviceStop(7)==StopStatus::Drained&&f.device->draws==1);++checks;}
 assert(FakeRefs::live==0);
 {Fixture f(words);Manager m(true);auto a=admit(f.device);auto o=invoke(m,f.device,a,13);assert(o.disposition==Disposition::NativeFallback&&!a.valid()&&f.device->creates==0&&f.device->draws==1);auto b=admit(f.device);invoke(m,f.device,b);assert(m.beforeReset(7)&&m.cacheLive()==0);auto c=admit(f.device);invoke(m,f.device,c);assert(m.builds()==2);stop(m);++checks;}
 assert(FakeRefs::live==0);
 // Observation IDs are local. Failed attempts do not establish a new live generation.
 {Fixture f(words);Manager m(true);hudreport::DeviceTrace trace;
  auto* d=f.device;const auto dev=uint32_t(uintptr_t(d));
  hudbatchmath::DrawEvidence view{};view.viewportObserved=true;view.target=uintptr_t(d->primary);
  view.width=view.targetWidth=1920;view.height=view.targetHeight=1080;
  auto poll=[&](){const bool ready=m.deviceReady(7,d);return trace.availability(7,dev,ready,m.monitorStats());};
  auto draw=[&](){auto a=admit(d);return invoke(m,d,a);};
  assert(poll()&&trace.ready);auto first=draw();
  assert(trace.firstDraw(7,dev,view,first,m));
  // A focus-only interval does not manufacture a reset or new first draw.
  assert(!poll()&&!trace.firstDraw(7,dev,view,draw(),m)&&trace.observation==1);
  assert(!m.beforeReset(8)&&!m.monitorStats().beforeResetCalls);
  for(unsigned retry=0;retry<2;++retry){
   assert(m.beforeReset(7)&&!m.cacheLive()&&m.nativeFallbackSafe());
   assert(FAILED(d->resetForTest(false)));
   const auto calls=d->stateCalls;
   assert(poll()&&!trace.ready&&!poll()&&calls==d->stateCalls&&!trace.firstDraw(7,dev,view,first,m));
  }
  assert(m.beforeReset(7)&&m.monitorStats().beforeResetCalls==3&&m.monitorStats().beforeResetDrained==3);
  assert(d->resetForTest(true)==D3D_OK&&poll()&&trace.ready&&m.monitorStats().recoveryObserved==1);
  d->offscreen=true;assert(!trace.firstDraw(7,dev,view,draw(),m));d->offscreen=false;
  d->failDraw=true;assert(!trace.firstDraw(7,dev,view,draw(),m));d->failDraw=false;
  view.width=1600;assert(!trace.firstDraw(7,dev,view,draw(),m));
  view.targetWidth=1600;view.height=view.targetHeight=900;
  auto ok=draw();assert(!trace.firstDraw(8,dev,view,ok,m)&&!trace.firstDraw(7,dev+1,view,ok,m));
  assert(trace.firstDraw(7,dev,view,ok,m)&&!trace.firstDraw(7,dev,view,draw(),m));
  assert(d->resetForTest(true)==D3D_OK&&!poll());
  // Same pointers and dimensions without a visible lost edge are ambiguous.
  assert(!trace.firstDraw(7,dev,view,draw(),m));
  view.target++;assert(!trace.firstDraw(7,dev,view,draw(),m));
  view.target--;view.width=view.targetWidth=1920;view.height=view.targetHeight=1080;
  assert(trace.firstDraw(7,dev,view,draw(),m));
  stop(m);++checks;
 }
 // Production inspection and draw share one immutable-program cache. Alternate
 // real shader identities: only cold objects are read and clones are lazy.
 {Fixture f(words);Manager m(true);auto* second=new IDirect3DVertexShader9(load(argv[1],"candidate__QuadWithTexture__tex__VS.bin"));
  for(unsigned i=0;i<40;++i){auto* current=i%2?second:f.shader;f.device->nativeShader=current;f.device->SetVertexShader(current);
   assert(m.deviceReady(7,f.device));const unsigned creates=f.device->creates;
   auto observed=m.inspectShader(7,f.device);assert(observed.entry&&observed.inspection.accepted&&observed.hit==(i>=2));
   assert(f.device->creates==creates&&bool(observed.entry->clone)==(i>=2));
   const auto before=f.device->constants;auto a=admit(f.device);auto o=invoke(m,f.device,a);
   assert(o.submitted&&SUCCEEDED(o.restore)&&f.device->shader==current&&f.device->constants==before);
  }
  assert(f.shader->functionCalls==2&&second->functionCalls==2&&f.device->creates==2&&m.builds()==2&&m.hits()==38&&m.cacheLive()==2&&f.device->draws==40);
  // Failed submission remains exactly one call even with multiple live clones.
  f.device->failDraw=true;auto a=admit(f.device);auto o=invoke(m,f.device,a);assert(o.submitted&&FAILED(o.draw)&&f.device->draws==41&&f.device->creates==2);
  stop(m);assert(f.shader->refs==1&&second->refs==2&&f.device->refs==1);second->Release();++checks;
 }
 assert(FakeRefs::live==0);
 // Exact eight-entry LRU: touching the second object protects it when the first
 // evicted object returns; no unbounded shader/device references survive Stop.
 {Fixture f(words);Manager m(true);IDirect3DVertexShader9* originals[9]{f.shader};
  for(unsigned i=1;i<9;++i)originals[i]=new IDirect3DVertexShader9(words);
  for(unsigned i=0;i<9;++i){f.device->nativeShader=originals[i];f.device->SetVertexShader(originals[i]);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);}
  assert(m.cacheLive()==8&&m.builds()==9&&f.shader->refs==1&&originals[1]->refs==2);
  f.device->nativeShader=originals[1];f.device->SetVertexShader(originals[1]);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);
  f.device->nativeShader=originals[0];f.device->SetVertexShader(originals[0]);auto b=admit(f.device);assert(invoke(m,f.device,b).submitted);
  assert(m.cacheLive()==8&&m.builds()==10&&m.hits()==1&&originals[1]->refs==2&&originals[2]->refs==1&&f.shader->functionCalls==4);
  stop(m);assert(f.shader->refs==2&&f.device->refs==1);for(unsigned i=1;i<9;++i){assert(originals[i]->refs==1);originals[i]->Release();}++checks;
 }
 assert(FakeRefs::live==0);
 // Structural rejection is immutable and reusable, including programs outside
 // the four-item diagnostic snapshot. It never creates or submits a clone.
 {auto invalid=words;invalid[0]=0xfffe0200u;Fixture f(invalid);Manager m(true);
  IDirect3DVertexShader9* warm[4]{};const char* names[]={"baseline__QuadWithTexture__tex__VS.bin","candidate__QuadWithTexture__tex__VS.bin","baseline__QuadWithTexture__masked__VS.bin","baseline__QuadWithTexture__notex__VS.bin"};
  for(unsigned i=0;i<4;++i){warm[i]=new IDirect3DVertexShader9(load(argv[1],names[i]));f.device->nativeShader=warm[i];f.device->SetVertexShader(warm[i]);assert(m.deviceReady(7,f.device));assert(m.inspectShader(7,f.device).inspection.accepted);}
  f.device->nativeShader=f.shader;f.device->SetVertexShader(f.shader);const unsigned sets=f.device->sets;
  for(unsigned i=0;i<6;++i){assert(m.deviceReady(7,f.device));auto observed=m.inspectShader(7,f.device);assert(observed.entry&&!observed.inspection.accepted&&observed.hit==(i!=0));}
  assert(f.shader->functionCalls==2&&m.cacheLive()==5&&f.device->creates==0);
  auto a=admit(f.device);assert(!invoke(m,f.device,a).submitted&&f.device->draws==1&&f.device->sets==sets&&f.shader->functionCalls==2);
  stop(m);for(auto* shader:warm){assert(shader->refs==1);shader->Release();}++checks;
 }
 assert(FakeRefs::live==0);
 // Failed getters and shader creation are transient, so a later healthy draw
 // may recover without rereading an already cached valid program.
 {Fixture f(words);Manager m(true);f.shader->failFunctionData=true;assert(m.deviceReady(7,f.device));assert(!m.inspectShader(7,f.device).entry&&m.cacheLive()==1&&f.device->refs==2);
  f.shader->failFunctionData=false;auto observed=m.inspectShader(7,f.device);assert(observed.entry&&observed.inspection.accepted&&f.shader->functionCalls==4&&f.device->creates==0);
  f.device->failCreate=true;auto a=admit(f.device);assert(!invoke(m,f.device,a).submitted&&m.cacheLive()==1&&f.device->draws==1);
  f.device->failCreate=false;auto b=admit(f.device);assert(invoke(m,f.device,b).submitted&&f.device->creates==2&&f.shader->functionCalls==4&&f.device->draws==2);stop(m);++checks;
 }
 assert(FakeRefs::live==0);
 // Even a failed acquisition holds the cached device until render-thread drain.
 // Never advertise clean=0 just because no program entry was inserted yet.
 for(unsigned fault=0;fault<3;++fault){Fixture f(words);Manager m(true);
  f.device->failCaps=fault==0;f.shader->failFunctionSize=fault==1;f.shader->failFunctionData=fault==2;
  assert(m.deviceReady(7,f.device));auto observed=m.inspectShader(7,f.device);
  assert(!observed.entry&&m.cacheLive()==1&&f.device->refs==2&&f.shader->refs==2);
  assert(m.requestStop()==StopStatus::Busy&&m.cacheLive()==1&&f.device->refs==2);
  assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0&&f.device->refs==1&&f.shader->refs==2);
  assert(m.requestStop()==StopStatus::Drained);++checks;
 }
 assert(FakeRefs::live==0);
 // One device can Reset while all cached shaders survive; a reported lost
 // device instead drains every program without subsequent state getters.
 {Fixture f(words);Manager m(true);auto* second=new IDirect3DVertexShader9(words);
  for(auto* current:{f.shader,second}){f.device->nativeShader=current;f.device->SetVertexShader(current);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);}
  assert(m.cacheLive()==2&&f.device->resetForTest(true)==D3D_OK&&m.deviceReady(7,f.device));
  f.device->nativeShader=f.shader;f.device->SetVertexShader(f.shader);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted&&m.builds()==2&&m.hits()==1);
  const unsigned calls=f.device->stateCalls;f.device->cooperativeResult=D3DERR_DEVICELOST;
  assert(!m.deviceReady(7,f.device)&&m.cacheLive()==0&&f.device->stateCalls==calls&&f.device->refs==1&&second->refs==1&&f.shader->refs==2);
  stop(m);second->Release();++checks;
 }
 assert(FakeRefs::live==0);
 // Switching during inspection also drains the previous device's programs;
 // Stop must drain parsed-only entries for which no clone has ever been made.
 {Fixture f(words),g(words);Manager m(true);auto* second=new IDirect3DVertexShader9(words);
  for(auto* current:{f.shader,second}){f.device->nativeShader=current;f.device->SetVertexShader(current);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);}
  assert(m.cacheLive()==2);
  assert(m.deviceReady(7,g.device));auto observed=m.inspectShader(7,g.device);
  assert(observed.entry&&!observed.entry->clone&&g.device->creates==0&&m.cacheLive()==1&&f.device->refs==1&&f.shader->refs==1&&second->refs==2&&g.device->refs==2);
  stop(m);assert(g.device->refs==1&&g.shader->refs==2);second->Release();++checks;
 }
 assert(FakeRefs::live==0);
 // A cached program is never a cached per-draw protection receipt.
 {Fixture f(words);Manager m(true);auto a=admit(f.device);assert(invoke(m,f.device,a).submitted);
  f.device->zwrite=1;auto b=admit(f.device);auto rejected=invoke(m,f.device,b);
  assert(!rejected.submitted&&rejected.protection==ProtectionReason::DepthWriteEnabled&&f.device->draws==2&&m.builds()==1);
  f.device->zwrite=0;auto c=admit(f.device);assert(invoke(m,f.device,c).submitted&&f.device->draws==3&&m.builds()==1&&m.hits()==1);stop(m);++checks;
 }
 assert(FakeRefs::live==0);
 std::cout<<"PASS "<<checks<<" production-manager FakeCOM scenarios; drained refs zero, quarantine refs retained until subprocess exit; no real D3D/game execution.\n";
 return 0;
}
