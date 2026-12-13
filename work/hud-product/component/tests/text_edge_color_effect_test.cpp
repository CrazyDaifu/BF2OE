#define main prior_text_edge_group_test_main
#include "text_edge_group_test.cpp"
#undef main
#include "../src/map_companion.hpp"
#include "native_color_code_fixture.hpp"

// Fixture uses the same passive tree topology as the existing edge-group test.
// Native callback addresses are verified behaviors, not object or MOD names.
static constexpr uint32_t Effect=0x21000,EffectV=0x22000,Wrapper=0x23000,WrapperV=Memory::exe+0x530088;
static void colorEffect(Memory& m,uint32_t effect=Effect,uint32_t vptr=EffectV){
 m.words[effect]=vptr;m.words[vptr+0x4c]=Memory::exe+0x3c21f0;m.words[vptr+0x50]=Memory::exe+0x3c22c0;
 testnativecolor::install(m,Memory::exe);
}
static Memory tree(int side=1){auto m=make(side);colorEffect(m);
 m.words[WrapperV+0x54]=Memory::exe+0x42c240;m.words[WrapperV+0x68]=Memory::exe+0xd2ab0;
 m.words[Show+4]=Wrapper;m.words[Wrapper]=WrapperV;m.words[Wrapper+4]=Row;m.words[Wrapper+8]=Effect;
 return m;
}
static void treeTests(){
 for(int side:{-1,1}){auto m=tree(side);auto l=inspect(m);assert(l.valid&&l.textEdgeSide==side&&l.textEdgeOverhang==2);}
 {auto m=tree();m.words[EffectV+0x4c]=Memory::exe+0x12345;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 {auto m=tree();m.words[EffectV+0x50]=Memory::exe+0x12345;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 {auto m=tree();m.words.erase(Effect);assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.words.erase(EffectV+0x4c);assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.words.erase(EffectV+0x50);assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.changingAddress=Effect;assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.changingAddress=EffectV+0x4c;assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.changingAddress=EffectV+0x50;assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.changingAddress=Wrapper+8;assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.number(Show+0x14,.5f);assert(inspect(m).textEdgeSide==0);}
 {auto m=tree();m.words[Effect]=0xfffffff0u;assert(inspect(m).textEdgeSide==0);}
 // A native detour, code-tail mutation, unavailable page or modified helper
 // revokes only this optional proof while retaining the valid original tree.
 {auto m=tree();m.words[Memory::exe+hudtextedge::nativecode::TextRva]^=1;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide&&l.group.closed);}
 {auto m=tree();m.words[Memory::exe+hudtextedge::nativecode::PictureRva+185]^=1;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 {auto m=tree();m.words[Memory::exe+hudtextedge::nativecode::WriterRva]^=1;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 {auto m=tree();m.words[Memory::exe+hudtextedge::nativecode::TextChainRva+84-3]^=1;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 {auto m=tree();m.words.erase(Memory::exe+hudtextedge::nativecode::TextRva);auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
 // A second active native color effect is separately checked and rechecked.
 {auto m=tree();constexpr uint32_t Wrapper2=0x24000,Effect2=0x25000,V2=0x26000;
  colorEffect(m,Effect2,V2);m.words[Wrapper+4]=Wrapper2;m.words[Wrapper2]=WrapperV;m.words[Wrapper2+4]=Row;m.words[Wrapper2+8]=Effect2;
  assert(inspect(m).textEdgeSide==1);m.changingAddress=V2+0x50;assert(inspect(m).textEdgeSide==0);}
 // Even zero-sized non-Picture/Text leaf types are not covered by the color
 // proof; do not grant authority based on an incomplete rendering model.
 {auto m=tree();constexpr uint32_t ExtraT=0x27000,Extra=0x28000;
  m.words[TextTransform+4]=ExtraT;m.transform(ExtraT,Extra,0,0,0,0);m.leaf(Extra,Memory::barV);
  auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);}
}
static void contextTests(){
 constexpr uint32_t Frame=0x30000,A=0x31000,B=0x32000;
 auto context=[=](){Memory m;m.words[Frame+0x18]=A;m.words[A]=B;m.words[A+4]=Effect;m.words[A+0xc]=0x3f800000;
  m.words[B]=0;m.words[B+4]=0;colorEffect(m);return m;};
 {auto m=context();auto p=hudtextedge::inspectContext(Frame,m,Memory::exe);assert(p.clear&&p.count==2);}
 {auto m=context();assert(!hudtextedge::inspectContext(Frame,m).clear);} // callers must provide current exe
 {auto m=context();m.words[B+4]=Effect;assert(hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words[EffectV+0x4c]=Memory::exe+1;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words[EffectV+0x50]=Memory::exe+1;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words.erase(Effect);assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words.erase(EffectV+0x4c);assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words.erase(EffectV+0x50);assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.changingAddress=Effect;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.changingAddress=EffectV+0x4c;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.changingAddress=EffectV+0x50;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.changingAddress=A+4;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.changingAddress=A;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words[B]=A;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words[A+0xc]=0x3f000000;assert(!hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=context();m.words[Memory::exe+hudtextedge::nativecode::WriterRva]^=1;
  auto p=hudtextedge::inspectContext(Frame,m,Memory::exe);assert(!p.clear&&p.reason==hudtextedge::ContextReject::NativeColorCode);}
 {auto m=context();m.words.erase(Memory::exe+hudtextedge::nativecode::PictureRva);
  auto p=hudtextedge::inspectContext(Frame,m,Memory::exe);assert(!p.clear&&p.reason==hudtextedge::ContextReject::NativeColorCode);}
}
static void nativeCodeTests(){using namespace hudtextedge::nativecode;
 {Memory m;testnativecolor::install(m,Memory::exe);assert(hudtextedge::verifyNativeColorCode(Memory::exe,m));}
 for(uint32_t rva:{TextRva,PictureRva,WriterRva,TextDispatchRva,PictureDispatchRva,TextChainRva,PictureChainRva}){
  auto m=tree();m.words[Memory::exe+rva]^=1;auto l=inspect(m);assert(l.valid&&!l.textEdgeSide);
 }
 {Memory m;constexpr uint32_t shifted=0x500000;testnativecolor::install(m,shifted);assert(hudtextedge::verifyNativeColorCode(shifted,m));
  m.words[shifted+TextRva+44]^=0x1000000;assert(!hudtextedge::verifyNativeColorCode(shifted,m));}
 {Memory m;assert(!hudtextedge::verifyNativeColorCode(0xffff0000,m));}
 // The native Map-companion reader has sticky failures. It never consumes the
 // text-edge proof, so stopAtDomains skips native byte reads altogether.
 {auto m=tree();m.words.erase(Memory::exe+TextRva);hudanchor::CompanionRead<Memory> read{m};
  auto l=inspectLayout(Root,Memory::exe,Canvas,read,nullptr,true);assert(l.valid&&!l.textEdgeSide&&!read.failed&&!read.limited);}
 // Effect objects and wrapper payloads are also optional text-edge proof
 // reads. Their absence must not poison the real sticky Map reader.
 {auto m=tree();m.words.erase(Effect);hudanchor::CompanionRead<Memory> read{m};
  auto l=inspectLayout(Root,Memory::exe,Canvas,read,nullptr,true);assert(l.valid&&!l.textEdgeSide&&!read.failed&&!read.limited);}
 {auto m=tree();m.words.erase(Wrapper+8);hudanchor::CompanionRead<Memory> read{m};
  auto l=inspectLayout(Root,Memory::exe,Canvas,read,nullptr,true);assert(l.valid&&!l.textEdgeSide&&!read.failed&&!read.limited);}
}
struct CodeCountingRead {Memory& memory;unsigned codeReads=0;
 bool operator()(uint32_t address,uint32_t& value){using namespace hudtextedge::nativecode;
  const uint32_t rvas[]={TextRva,PictureRva,WriterRva,TextDispatchRva,PictureDispatchRva,TextChainRva,PictureChainRva};
  const uint32_t sizes[]={sizeof TextBytes,sizeof PictureBytes,sizeof WriterBytes,sizeof TextDispatchBytes,sizeof PictureDispatchBytes,sizeof TextChainBytes,sizeof PictureChainBytes};
  for(unsigned i=0;i<7;++i)if(address>=Memory::exe+rvas[i]&&address<Memory::exe+rvas[i]+sizes[i]){++codeReads;break;}
  return memory(address,value);
 }};
static void codeReadBudget(){
 // No active color effect means no reads from any new native-code range.
 {auto m=make(1);CodeCountingRead read{m};auto l=inspectLayout(Root,Memory::exe,Canvas,read);assert(l.textEdgeSide==1&&read.codeReads==0);}
 // Multiple current color effects are validated with one complete scan per
 // current tree proof, not once for each effect.
 {auto m=tree();constexpr uint32_t Wrapper2=0x24000,Effect2=0x25000,V2=0x26000;
  colorEffect(m,Effect2,V2);m.words[Wrapper+4]=Wrapper2;m.words[Wrapper2]=WrapperV;m.words[Wrapper2+4]=Row;m.words[Wrapper2+8]=Effect2;
  CodeCountingRead read{m};auto l=inspectLayout(Root,Memory::exe,Canvas,read);assert(l.textEdgeSide==1&&read.codeReads==189);}
 // The independent entry-context proof also scans once, only when active.
 {Memory m;constexpr uint32_t Frame=0x30000,A=0x31000,B=0x32000;
  m.words[Frame+0x18]=A;m.words[A]=B;m.words[A+4]=0;m.words[A+0xc]=0x3f800000;m.words[B]=0;m.words[B+4]=0;
  CodeCountingRead noColor{m};assert(hudtextedge::inspectContext(Frame,noColor,Memory::exe).clear&&noColor.codeReads==0);
  colorEffect(m);m.words[A+4]=Effect;m.words[B+4]=Effect;
  CodeCountingRead colors{m};assert(hudtextedge::inspectContext(Frame,colors,Memory::exe).clear&&colors.codeReads==189);}
}
int main(){assert(prior_text_edge_group_test_main()==0);treeTests();contextTests();nativeCodeTests();codeReadBudget();
 std::puts("PASS native color-only active effects: current/closed chain, both callbacks, mutation and unknown failures");return 0;}
