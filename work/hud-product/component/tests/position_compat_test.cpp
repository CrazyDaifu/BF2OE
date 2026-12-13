// Owned shader programs and FakeCOM only; never attaches to a game/device.
#define main hud_existing_fixture_main
#include "corrective_apply_test.cpp"
#undef main
#include <limits>
namespace {
using W=hudp0::Word;using V=hudp0::Vec4;using Registers=std::array<V,12>;
struct Inputs {std::array<V,16> vertex{};std::vector<V> constants=std::vector<V>(256);};
// Test-only numeric interpreter for the already-whitelisted VS1.1/VS3 instructions.
// Original and clone execute identical prefix arithmetic; this is not a GPU
// rounding/driver claim and cannot authorize a production shader.
Registers run(const std::vector<W>& words,Inputs input){
 const auto p=hudp0::inspect(words);std::array<V,32> temps{};Registers outputs{};
 for(const auto& ins:p.instructions)if(ins.opcode==81)for(unsigned lane=0;lane<4;++lane)
  std::memcpy(&input.constants[hudp0::number(words[ins.at+1])][lane],&words[ins.at+2+lane],4);
 auto read=[&](W s,unsigned lane){unsigned type=hudp0::type(s),n=hudp0::number(s),c=(s>>(16+lane*2))&3;
  float f=type==0?temps[n][c]:type==1?input.vertex[n][c]:input.constants[n][c];
  const unsigned mod=(s>>24)&15;if(mod==11||mod==12)f=std::fabs(f);if(mod==1||mod==12)f=-f;return f;};
 std::function<void(size_t,size_t)> execute;
 execute=[&](size_t begin,size_t end){for(size_t i=begin;i<end;++i){const auto& ins=p.instructions[i];unsigned code=ins.opcode;size_t at=ins.at;
  if(code==0||code==31||code==81)continue;
  if(code==40||code==41){bool condition=false;
   if(code==41){const float a=read(words[at+1],0),b=read(words[at+2],0);const unsigned c=(words[at]>>16)&255;
    condition=c==1?a>b:c==2?a==b:c==3?a>=b:c==4?a<b:c==5?a!=b:a<=b;}
   else condition=((words[at+1]>>24)&15)==13; // owned bool snapshot is all false
   if(condition)execute(i+1,ins.alternative?ins.alternative:ins.end);
   else if(ins.alternative)execute(ins.alternative+1,ins.end);
   i=ins.end;continue;
  }
  if(code==42||code==43)continue;const auto d=words[at+1];V result{};
  for(unsigned lane=0;lane<4;++lane)if(d&(1u<<(16+lane))){float v=0;
   if(code==8||code==9||hudp0::matrixOp(code)){
    const W right=hudp0::matrixOp(code)?hudp0::src(2,hudp0::number(words[at+3])+lane):words[at+3];
    const unsigned n=code==8?3:code==9?4:hudp0::matrixColumns(code);
    for(unsigned j=0;j<n;++j)v+=read(words[at+2],j)*read(right,j);
   }else {const bool scalar=code==6||code==7||code==14||code==15;const float a=read(words[at+2],scalar?0:lane),b=ins.args>=3?read(words[at+3],lane):0;
    switch(code){case 1:v=a;break;case 2:v=a+b;break;case 3:v=a-b;break;case 4:v=a*b+read(words[at+4],lane);break;case 5:v=a*b;break;
     case 6:v=1/a;break;case 7:v=1/std::sqrt(std::fabs(a));break;case 10:v=std::fmin(a,b);break;case 11:v=std::fmax(a,b);break;
     case 12:v=a<b?1.f:0.f;break;case 13:v=a>=b?1.f:0.f;break;case 14:v=std::exp2(a);break;case 15:v=std::log2(std::fabs(a));break;
     case 18:v=a*b+(1-a)*read(words[at+4],lane);break;case 19:v=a-std::floor(a);break;case 35:v=std::fabs(a);break;default:assert(false);}
   }
   if(d&0x00100000u)v=std::fmax(0.f,std::fmin(1.f,v));result[lane]=v;
  }
  auto& out=hudp0::type(d)==0?temps[hudp0::number(d)]:outputs[hudp0::outputIndex(p,d)];
  for(unsigned lane=0;lane<4;++lane)if(d&(1u<<(16+lane)))out[lane]=result[lane];
 }};execute(0,p.instructions.size());return outputs;
}
Inputs input(){Inputs a;a.vertex[0]={300,-540,.4f,1};a.vertex[1]={1,1,1,1};a.vertex[2]={.2f,.3f,0,1};a.vertex[3]={.6f,.7f,0,1};
 for(unsigned i=0;i<4;++i){a.constants[i][i]=1;a.constants[4+i][i]=1;}
 a.constants[1][1]=-1;a.constants[8][0]=2.f/800;a.constants[9][1]=2.f/600;a.constants[10][2]=1;a.constants[11][2]=-.01f;a.constants[11][3]=1;
 a.constants[12][0]=.75f;a.constants[20][1]=-2.f/600;return a;}
void append(std::vector<W>& w,std::initializer_list<W> words){w.insert(w.end(),words);}
std::vector<W> simple(){using namespace hudp0;return {0xfffe0300u,op(31,2),0x80000000u,dst(1,0),op(31,2),0x8000000au,dst(1,1),op(31,2),0x80000000u,dst(6,0),
 op(81,5),dst(2,4),0x44480000u,0x40000000u,0x3f000000u,0x3f800000u,
 op(9,3),dst(6,0,1),src(1,0),src(2,0),
 op(2,3),dst(0,0,2),src(1,0),src(2,4,0),
 op(5,3),dst(6,0,2),src(0,0),src(2,20),
 op(5,3),dst(6,0,4),src(1,0),src(2,4,0xaa),
 op(1,2),dst(6,0,8),src(2,4,0x55),0x0000ffffu};}
void suffixAndNumeric(const std::vector<W>& words){
 const auto original=input();const auto p=hudp0::inspect(words);const auto before=run(words,original);
 for(unsigned width:{1440u,1920u,2520u}){auto rows=snapshot();rows.viewportWidth=rows.targetWidth=width;rows.viewportHeight=rows.targetHeight=1080;
  for(auto mode:{PositionRewriteMode::CanonicalAll,PositionRewriteMode::PreserveYzw}){
   const auto rewrite=rewritePosition(words,hudp0::Caps{},mode);auto changed=original;
   auto matrix=hudmath::sourceRows(rows.world,rows.view,rows.projection);matrix[0]={2.f*1080/(600*width),0,0,0};
   for(unsigned i=0;i<4;++i)changed.constants[rewrite.constantBase+i]=matrix[i];
   const auto after=run(rewrite.words,changed);float expected=0;for(unsigned lane=0;lane<4;++lane)expected+=original.vertex[p.positionInput][lane]*matrix[0][lane];
   assert(std::fabs(after[p.positionOutput][0]-expected)<1e-6f);
   for(unsigned lane=1;lane<4;++lane){if(mode==PositionRewriteMode::PreserveYzw)assert(after[p.positionOutput][lane]==before[p.positionOutput][lane]);
    else {float canonical=0;for(unsigned k=0;k<4;++k)canonical+=original.vertex[p.positionInput][k]*matrix[lane][k];assert(std::fabs(after[p.positionOutput][lane]-canonical)<1e-6f);}}
   for(unsigned out=0;out<12;++out)if(out!=unsigned(p.positionOutput))assert(after[out]==before[out]);
  }
 }
}
void proofCases(){using namespace hudp0;auto base=simple();assert(proportionalXMapping(base,inspect(base)));
 // Admission owns the whole projection. Uniform matrix XY/Z/translation
 // terms are intentionally accepted; only PRE-projection encodings are proved.
 {auto projected=base;const auto p=inspect(projected);const auto at=p.instructions[4].at;
  const std::vector<W> definition{op(81,5),dst(2,0),0x3f333333u,0x3e99999au,0x3e4ccccdu,0x3dcccccd};
  projected.insert(projected.begin()+at,definition.begin(),definition.end());assert(proportionalXMapping(projected,inspect(projected)));}
 // Replace only the X writer; the final Y/Z/W custom operations stay defined.
 const auto at=inspect(base).instructions[4].at;assert((base[at]&0xffff)==9);
 auto program=[&](const std::vector<W>& sequence){auto w=base;w.erase(w.begin()+at,w.begin()+at+4);w.insert(w.begin()+at,sequence.begin(),sequence.end());return w;};
 for(bool positionCondition:{false,true}){std::vector<W> body;
  append(body,{op(41,2)|(4u<<16),src(1,positionCondition?0:1),src(2,4),op(5,3),dst(6,0,1),src(1,0),src(2,0),op(42,0),op(1,2),dst(6,0,1),src(1,0),op(43,0)});
  auto w=program(body);assert(proportionalXMapping(w,inspect(w))==!positionCondition);
 }
 // COLOR may select two proportional scales of the SAME projected X too.
 for(bool positionCondition:{false,true}){std::vector<W> body;
  append(body,{op(9,3),dst(0,1,1),src(1,0),src(2,0),op(5,3),dst(0,2,1),src(0,1),src(2,4,0xaa),
    op(18,4),dst(6,0,1),src(1,positionCondition?0:1),src(0,2),src(0,1)});
  auto w=program(body);assert(proportionalXMapping(w,inspect(w))==!positionCondition);
 }
 // Compiler-flattened COLOR LRP of two raw-X ratios is also pure scaling.
 for(bool positionCondition:{false,true}){std::vector<W> body;
  append(body,{op(5,3),dst(0,1,1),src(1,0),src(2,0),op(18,4),dst(6,0,1),src(1,positionCondition?0:1),src(0,1),src(1,0)});
  auto w=program(body);assert(proportionalXMapping(w,inspect(w))==!positionCondition);
 }
 for(unsigned kind=0;kind<4;++kind){std::vector<W> body;
  if(kind==0)append(body,{op(2,3),dst(6,0,1),src(1,0),src(2,0)}); // translation
  if(kind==1)append(body,{op(2,3),dst(6,0,1),src(1,0),src(1,0,0x55)}); // XY mix
  if(kind==2)append(body,{op(5,3),dst(6,0,1),src(1,0),src(1,0)}); // nonlinear
  if(kind==3)append(body,{op(1,2),dst(6,0,1),src(0,3)}); // uninitialized
  auto w=program(body);assert(!proportionalXMapping(w,inspect(w)));
 }
}
void modeCache(const std::vector<W>& words){
 Fixture f(words);Manager m(true);
 for(unsigned i=0;i<20;++i){Receipt receipt(f.device,12,i%2==0);auto a=i%2==0?receipt.admit(false,true,f.device):receipt.admit();assert(invoke(m,f.device,a).submitted);}
 assert(m.builds()==2&&m.hits()==18&&m.cacheLive()==1&&f.shader->functionCalls==2);
 assert(m.deviceReady(7,f.device));auto observed=m.inspectShader(7,f.device);assert(observed.entry->clone&&observed.entry->preservedClone);
 for(auto* clone:{observed.entry->clone,observed.entry->preservedClone})assert(clone->refs==1);
 f.device->failDraw=true;Receipt r(f.device,12,true);auto a=r.admit(false,true,f.device);assert(invoke(m,f.device,a).submitted&&f.device->draws==21);f.device->failDraw=false;
 stop(m);assert(f.device->refs==1&&f.shader->refs==2);
 // Fresh kind, never shader identity, selects GUI versus coverage authority.
 for(unsigned kind=0;kind<4;++kind){Fixture fixture(words);Manager manager(true);Receipt receipt(fixture.device,12,kind==0);
  if(kind==1)for(auto& v:receipt.plane){v.x*=.25f;v.y*=.25f;}
  if(kind==3)for(auto& v:receipt.plane){v.x*=1.5f;v.y*=1.5f;}
  auto admitted=kind==0?receipt.admit(false,true,fixture.device):kind==2?receipt.admit():receipt.admit();
  assert(admitted.valid());assert(admitted.kind()==(kind==0?Kind::NativeTick:kind==1?Kind::GeneralGuiQuad:kind==2?Kind::FullCanvas:Kind::OverscanCanvas));
  assert(invoke(manager,fixture.device,admitted).submitted);assert(manager.deviceReady(7,fixture.device));auto entry=manager.inspectShader(7,fixture.device).entry;
  assert(entry&&bool(entry->preservedClone)==(kind<2)&&bool(entry->clone)==(kind>=2));stop(manager);
 }
}
void rejectedDraw(const std::vector<W>& words){Fixture f(words);Manager m(true);
 for(unsigned i=0;i<3;++i){Receipt r(f.device,12,true);auto a=r.admit(false,true,f.device);const auto constants=f.device->constants;auto o=invoke(m,f.device,a);assert(!o.applied&&!o.submitted&&f.device->draws==i+1&&f.device->creates==0&&f.device->sets==0&&constants==f.device->constants);}
 assert(f.shader->functionCalls==2);auto observed=m.inspectShader(7,f.device);assert(observed.entry->preserveRejected);
 Receipt full(f.device);auto a=full.admit();assert(invoke(m,f.device,a).submitted&&f.device->creates==1&&m.builds()==1);stop(m);
}
void evictionAndLoss(const std::vector<W>& words){
 Fixture f(words);Manager m(true);IDirect3DVertexShader9* shaders[9]{f.shader};for(unsigned i=1;i<9;++i)shaders[i]=new IDirect3DVertexShader9(words);
 for(auto* shader:shaders){f.device->nativeShader=shader;f.device->SetVertexShader(shader);for(bool tick:{false,true}){Receipt r(f.device,12,tick);auto a=tick?r.admit(false,true,f.device):r.admit();assert(invoke(m,f.device,a).submitted);}}
 assert(m.builds()==18&&m.cacheLive()==8&&f.shader->refs==1);
 assert(m.beforeReset(7)&&m.cacheLive()==0);for(unsigned i=1;i<8;++i)assert(shaders[i]->refs==1);
 for(bool tick:{false,true}){Receipt r(f.device,12,tick);auto a=tick?r.admit(false,true,f.device):r.admit();assert(invoke(m,f.device,a).submitted);}
 f.device->cooperativeResult=D3DERR_DEVICELOST;assert(!m.deviceReady(7,f.device)&&m.cacheLive()==0);f.device->cooperativeResult=D3D_OK;
 Fixture second(words);for(bool tick:{false,true}){Receipt r(second.device,12,tick);auto a=tick?r.admit(false,true,second.device):r.admit();assert(invoke(m,second.device,a).submitted);}
 stop(m);assert(second.device->refs==1);for(unsigned i=1;i<9;++i)shaders[i]->Release();
}
void preserveFailures(const std::vector<W>& words){
 for(bool constants:{false,true}){Fixture f(words);Manager m(true);auto warm=admit(f.device);assert(invoke(m,f.device,warm).submitted);
  f.device->failRestore=!constants;f.device->failConstantsRestore=constants;Receipt r(f.device,12,true);auto a=r.admit(false,true,f.device);const auto outcome=invoke(m,f.device,a);
  assert(outcome.submitted&&outcome.disposition==Disposition::RestorationFailed&&f.device->draws==2&&m.cacheLive()==1);
  assert(m.requestStop()==StopStatus::Busy&&m.serviceStop(7)==StopStatus::Busy&&f.device->draws==2);
  f.device->failRestore=f.device->failConstantsRestore=false;assert(m.serviceStop(7)==StopStatus::Drained&&m.cacheLive()==0&&f.device->draws==2);
 }
 {Fixture f(words);Manager m(true);auto warm=admit(f.device);assert(invoke(m,f.device,warm).submitted);f.device->failCreate=true;
  Receipt r(f.device,12,true);auto a=r.admit(false,true,f.device);assert(!invoke(m,f.device,a).submitted&&f.device->draws==2);
  f.device->failCreate=false;Receipt retry(f.device,12,true);auto b=retry.admit(false,true,f.device);assert(invoke(m,f.device,b).submitted&&m.builds()==2&&f.device->creates==3&&f.device->draws==3);stop(m);
 }
}
unsigned weaponGuiCompatibility(const std::vector<W>& words){
 assert(!proportionalXMapping(words,hudp0::inspect(words)));unsigned checks=0;
 const auto rewrite=rewritePosition(words,hudp0::Caps{},PositionRewriteMode::WeaponGuiPreserveYzw);
 assert(rewrite.words.size()==words.size()+10);
 const auto p=hudp0::inspect(words);
 // Execute the actual RECBZ prefix both ways. The special mode owns only X;
 // source YZW and all UV/color outputs remain bit-identical in this interpreter.
 for(bool overscan:{false,true})for(const auto& viewport:{std::pair<unsigned,unsigned>{800,600},{1600,900},{2520,1080}}){
  Fixture fixture(words);Receipt receipt(fixture.device);
  receipt.evidence.width=receipt.evidence.targetWidth=viewport.first;
  receipt.evidence.height=receipt.evidence.targetHeight=viewport.second;
  if(overscan)for(auto& v:receipt.plane){v.x*=1.5f;v.y*=1.5f;}
  const auto policy=CanvasPolicy::single(receipt.core,receipt.draw,receipt.emission,&receipt.source,receipt.evidence,receipt.plane,true,true,true);
  assert(policy&&policy.kind==Kind::WeaponGuiQuad&&receipt.core.ticket.valid);
  assert(policy.plan.mapping==hudlayoutplan::Mapping::Stretch);
  for(float side:{-1.f,1.f}){
   const float sourceX=(side*400.f-.5f)*(overscan?1.5f:1.f);
   auto edge=input();edge.vertex[p.positionInput]={sourceX,0,.4f,1};
   for(unsigned i=0;i<4;++i)edge.constants[rewrite.constantBase+i]=policy.rows[i];
   // Exact native canvas edges are placed on the destination half pixel.
   const float expected=overscan?sourceX/400.f:side-1.f/viewport.first;
   assert(std::fabs(run(rewrite.words,edge)[p.positionOutput][0]-expected)<1e-6f);
  }
  for(float alpha:{.01f,1.f})for(const V& position:{V{0,0,.4f,1},V{300,-540,.4f,1},V{-650,-260,.4f,1}}){
   auto original=input();original.vertex[p.positionInput]=position;original.vertex[1][3]=alpha;
   const auto before=run(words,original);auto changed=original;
   for(unsigned i=0;i<4;++i)changed.constants[rewrite.constantBase+i]=policy.rows[i];
   const auto after=run(rewrite.words,changed);float expected=0;
   for(unsigned lane=0;lane<4;++lane)expected+=position[lane]*policy.rows[0][lane];
   assert(std::fabs(after[p.positionOutput][0]-expected)<1e-6f);
   assert(std::memcmp(&after[p.positionOutput][1],&before[p.positionOutput][1],3*sizeof(float))==0);
   for(unsigned out=0;out<12;++out)if(out!=unsigned(p.positionOutput))assert(std::memcmp(after[out].data(),before[out].data(),sizeof(V))==0);
   ++checks;
  }
 }
 // A cached weapon clone must never grant the same shader a proof exemption
 // for ordinary geometry or for a batch whose native role is mixed.
 {Fixture fixture(words);Manager manager(true);Receipt weapon(fixture.device);
  auto a=resolvePlaneFixture(weapon.core,weapon.draw,weapon.emission,&weapon.source,weapon.evidence,weapon.plane,true,true,fixture.device,true);
  assert(a.valid()&&a.kind()==Kind::WeaponGuiQuad&&invoke(manager,fixture.device,a).submitted);
  auto entry=manager.inspectShader(7,fixture.device).entry;
  assert(entry&&entry->weaponPreservedClone&&!entry->preservedClone&&!entry->clone);
  Receipt ordinary(fixture.device);for(auto& v:ordinary.plane){v.x*=.25f;v.y*=.25f;}
  auto b=resolvePlaneFixture(ordinary.core,ordinary.draw,ordinary.emission,&ordinary.source,ordinary.evidence,ordinary.plane,true,true,fixture.device,true);
  assert(b.valid()&&b.kind()==Kind::GeneralGuiQuad&&!invoke(manager,fixture.device,b).submitted);
  assert(entry->preserveRejected&&entry->weaponPreservedClone&&!entry->preservedClone);
  Receipt mixed(fixture.device);PacketMemory memory;auto small=mixed.plane;
  for(auto& v:small){v.x*=.25f;v.y*=.25f;}
  memory.set(mixed.draw.quad,0,mixed.plane);memory.set(mixed.draw.quad,6,small);
  auto packets=std::make_unique<hudgui::FastBatchReceipt>();
  hud_batch::Production packet;packet.quad=mixed.draw.quad;packet.thread=7;packet.delta=packet.count=6;
  packet.packet=packet.quad+0x64;packet.valid=packet.guiScope=true;packet.producer=mixed.draw.owner;
  assert(packets->observe(mixed.core.batch.generation,packet,0,memory,true));
  packet.count=12;packet.packet+=44*6;assert(mixed.core.production(packet)==hud_batch::MixedProducer);
  assert(packets->observe(mixed.core.batch.generation,packet,0,memory,false));
  mixed.emission.observe(mixed.core.batch.generation,6,12,&mixed.source);auto upload=mixed.core.ticket.source;upload.count=12;
  assert(packets->verifyUpload(mixed.core,upload,memory)&&mixed.core.upload(upload)==hud_batch::Ok);
  mixed.draw.count=12;mixed.draw.primitiveCount=4;
  assert(!packets->weaponGuiBatchMatches(mixed.core.batch.generation,mixed.draw.quad,12));
  const auto policy=CanvasPolicy::fastBatch(mixed.core,mixed.draw,mixed.emission,&mixed.source,mixed.evidence,*packets,true);
  assert(!policy&&policy.batchReason==BatchGeometryReason::Mixed);
  auto c=resolveAdmission(mixed.core,mixed.draw,mixed.emission,&mixed.source,mixed.evidence,hudcanvas::Plane{},false,true,*packets,fixture.device);
  assert(!c.valid()&&!mixed.core.ticket.valid);const auto initial=fixture.device->constants;
  const auto native=manager.draw(7,fixture.device,D3DPT_TRIANGLELIST,12,4,c);
  assert(!native.submitted&&native.disposition==Disposition::NativeFallback);fixture.device->DrawPrimitive(D3DPT_TRIANGLELIST,12,4);
  assert(fixture.device->draws==3&&fixture.device->constants==initial&&fixture.device->shader==fixture.shader);
  Receipt coverage(fixture.device);auto d=coverage.admit();assert(d.valid()&&d.kind()==Kind::FullCanvas);
  assert(invoke(manager,fixture.device,d).submitted&&entry->clone&&entry->weaponPreservedClone&&!entry->preservedClone);
  Receipt failed(fixture.device);auto e=resolvePlaneFixture(failed.core,failed.draw,failed.emission,&failed.source,failed.evidence,failed.plane,true,true,fixture.device,true);
  fixture.device->failDraw=true;const auto outcome=invoke(manager,fixture.device,e);fixture.device->failDraw=false;
  assert(outcome.submitted&&FAILED(outcome.draw)&&SUCCEEDED(outcome.restore)&&fixture.device->draws==5);
  assert(fixture.device->shader==fixture.shader&&fixture.device->constants==initial&&manager.builds()==2);
  stop(manager);assert(fixture.device->refs==1&&fixture.shader->refs==2);++checks;
 }
 assert(FakeRefs::live==0);return checks;
}
}
int main(int argc,char**argv){assert(argc==2);const char* root=argv[1];unsigned green=0,red=0;
 for(const char* file:{"bf2-vsFFP-vs_3_0.bin","bf2-vsFFPMasked-vs_3_0.bin","escape-vsFFP-vs_3_0.bin","escape-vsFFPMasked-vs_3_0.bin"}){
  const auto words=load(root,std::string("position_compat/")+file);assert(proportionalXMapping(words,hudp0::inspect(words)));suffixAndNumeric(words);modeCache(words);assert(FakeRefs::live==0);++green;}
 for(const char* file:{"bf2-vsFFPChat-vs_3_0.bin","recbz-vsFFPChat-vs_3_0.bin"}){
  const auto words=load(root,std::string("position_compat/")+file);assert(!proportionalXMapping(words,hudp0::inspect(words)));bool rejected=false;
  try{rewritePosition(words,hudp0::Caps{},PositionRewriteMode::PreserveYzw);}catch(const hudp0::Error&e){rejected=std::string(e.what())=="x_mapping_not_proven";}assert(rejected);rejectedDraw(words);assert(FakeRefs::live==0);++red;}
 for(const char* file:{"baseline__QuadWithTexture__tex__VS.bin","candidate__QuadWithTexture__tex__VS.bin"}){const auto words=load(root,file);assert(!proportionalXMapping(words,hudp0::inspect(words)));rejectedDraw(words);assert(FakeRefs::live==0);++red;}
 for(const char* file:{"escape-vsFFP-vs_1_1.bin","zcf-vsFFP-vs_1_1.bin"}){
  const auto legacy=load(root,std::string("position_compat/")+file);const auto p=hudp0::inspect(legacy);
  assert(hudp0::legacy(p)&&p.positionOutputType==4&&p.limits.temps==12&&p.limits.constants==96&&p.limits.slots==128);
  assert(proportionalXMapping(legacy,p));suffixAndNumeric(legacy);modeCache(legacy);assert(FakeRefs::live==0);++green;}
 const unsigned weaponChecks=weaponGuiCompatibility(load(root,"position_compat/recbz-vsFFPChat-vs_3_0.bin"));
 const auto source=simple();proofCases();suffixAndNumeric(source);const auto before=run(source,input());assert(before[0][1]<1&&before[0][1]>-1&&before[0][3]==2);
 const auto ordinary=load(root,"position_compat/bf2-vsFFP-vs_3_0.bin");evictionAndLoss(ordinary);assert(FakeRefs::live==0);preserveFailures(ordinary);assert(FakeRefs::live==0);
 std::printf("PASS actual shader compatibility: %u GUI/Map green, %u special-X red, %u authenticated weapon/fullscreen checks; numeric original YZW/side outputs, COLOR scale branches, isolated clone modes/Reset/lost/device/Stop and single-draw fallback\n",green,red,weaponChecks);
}
