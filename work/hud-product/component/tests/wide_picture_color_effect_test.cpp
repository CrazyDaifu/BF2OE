#define main prior_group_edge_runtime_test_main
#include "group_edge_runtime_test.cpp"
#undef main
#include "native_color_code_fixture.hpp"
#include "../src/wide_picture_context.hpp"
#include "../src/map_companion.hpp"

static constexpr uint32_t Root=0x100000,Split=0x101000,Wrapper=0x108000,Effect=0x109000,EffectV=0x10a000,
 Background=0x102000,Picture=0x103000,Text=0x104000,TextLeaf=0x105000,Bar=0x106000,BarLeaf=0x107000,Icon=0x10b000,IconLeaf=0x10c000;
static constexpr uint32_t Frame=0x300000,Ctx=0x310000;
template<std::size_t N,std::size_t R> static void installRange(Memory& m,uint32_t exe,uint32_t rva,const uint8_t (&bytes)[N],const uint16_t (&relocs)[R],unsigned count){
 uint8_t image[N];std::memcpy(image,bytes,N);assert(count<=R);
 for(unsigned k=0;k<count;++k){uint32_t v=0;std::memcpy(&v,image+relocs[k],4);assert(v>=0x400000);v=exe+(v-0x400000);std::memcpy(image+relocs[k],&v,4);}
 auto put=[&](std::size_t at){uint32_t w=0;std::memcpy(&w,image+at,4);m.words[exe+rva+uint32_t(at)]=w;};
 std::size_t i=0;for(;i+4<=N;i+=4)put(i);if(i<N)put(N-4);
}
static void installCode(Memory& m,uint32_t exe){using namespace widepicture::nativecode;
 testnativecolor::install(m,exe);
 installRange(m,exe,BarDrawRva,BarDrawBytes,BarDrawRelocs,BarDrawRelocCount);
 installRange(m,exe,BarJumpRva,BarJumpBytes,BarJumpRelocs,BarJumpRelocCount);
 installRange(m,exe,SetterRva,SetterBytes,SetterRelocs,SetterRelocCount);
 installRange(m,exe,GetterRva,GetterBytes,GetterRelocs,GetterRelocCount);
}
static Memory makeTree(){Memory m;m.transform(Root,Split,401,563,400,64);m.split(Split,Wrapper);
 m.context(Wrapper,Memory::contextV,Background);m.words[Wrapper+8]=Effect;
 m.words[Effect]=EffectV;m.words[EffectV+0x40]=Memory::exe+0x3c2190;m.words[EffectV+0x44]=Memory::exe+0x2b5900;
 m.words[EffectV+0x4c]=Memory::exe+0x3c21f0;m.words[EffectV+0x50]=Memory::exe+0x3c22c0;
 m.transform(Background,Picture,400,-42,105,66,Text);m.leaf(Picture);m.words[Picture+8]=0x12345678;m.words[Picture+0x3c]=0;
 m.transform(Text,TextLeaf,371,-42,120,33,Bar);m.leaf(TextLeaf,Memory::textV);
 m.transform(Bar,BarLeaf,390,-42,100,30,Icon);m.leaf(BarLeaf,Memory::barV);
 m.transform(Icon,IconLeaf,700,-42,105,66);m.leaf(IconLeaf);m.words[IconLeaf+8]=0x12345678;m.words[IconLeaf+0x3c]=0;
 m.words[Frame+0x18]=Ctx;m.words[Ctx]=0;m.words[Ctx+4]=0;m.value(Ctx+0xc,1);
 installCode(m,Memory::exe);return m;
}
static TreeLayout inspect(Memory& m){return inspectLayout(Root,Memory::exe,authoredParent,m,nullptr,false,0,nullptr,nullptr,1600,900);}
struct ChangingRead{Memory& m;uint32_t address,replacement;unsigned seen=0;
 bool operator()(uint32_t a,uint32_t& value){if(a==address&&++seen==2)m.words[a]=replacement;return m(a,value);}};
struct ChangingAtThird{Memory& m;uint32_t address,replacement;unsigned seen=0;
 bool operator()(uint32_t a,uint32_t& value){if(a==address&&++seen==3)m.words[a]=replacement;return m(a,value);}};
struct CodeCountingRead {Memory& m;unsigned codeReads=0;
 bool operator()(uint32_t a,uint32_t& v){using namespace widepicture::nativecode;
  const uint32_t rvas[]={BarDrawRva,BarJumpRva,SetterRva,GetterRva};
  const uint32_t sizes[]={sizeof BarDrawBytes,sizeof BarJumpBytes,sizeof SetterBytes,sizeof GetterBytes};
  for(unsigned i=0;i<4;++i)if(a>=Memory::exe+rvas[i]&&a<Memory::exe+rvas[i]+sizes[i]){++codeReads;break;}
  return m(a,v);}};
#ifndef WIDE_PICTURE_NO_MAIN
int main(){using namespace widepicture::nativecode;
 {auto m=makeTree();auto l=inspect(m);assert(l.valid&&l.widePictureGuardSide==1&&l.widePictureHasBar&&l.widePictureColorEligible);
  assert(l.textEdgeSide==0); // do not expand the existing Picture/Text proof
  assert(widepicture::inspectContext(Frame,m,Memory::exe,l.widePictureColorEligible,l.widePictureHasBar).clear);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);r.enter(Root,200,l,authoredParent,false,Runtime::FrameKind::Transform);
  assert(r.top()->widePictureVeto&&r.top()->blocked&&!r.top()->ownShift);}
 for(uint32_t slot:{0x40u,0x44u,0x4cu,0x50u}){auto m=makeTree();m.words[EffectV+slot]=Memory::exe+1;auto l=inspect(m);assert(l.valid&&!l.widePictureGuardSide);}
 for(uint32_t rva:{BarDrawRva,BarJumpRva,SetterRva,GetterRva}){auto m=makeTree();m.words[Memory::exe+rva]^=1;auto l=inspect(m);assert(l.valid&&!l.widePictureGuardSide);}
 for(unsigned i=0;i<BarDrawRelocCount;++i){auto m=makeTree();const unsigned at=BarDrawRelocs[i];
  m.words[Memory::exe+BarDrawRva+(at/4)*4]^=uint32_t(1)<<(8*(at%4));assert(!inspect(m).widePictureGuardSide);}
 for(unsigned i=0;i<BarJumpRelocCount;++i){auto m=makeTree();m.words[Memory::exe+BarJumpRva+BarJumpRelocs[i]]^=1;assert(!inspect(m).widePictureGuardSide);}
 {auto m=makeTree();m.words[Memory::exe+BarDrawRva+921]^=1;assert(!inspect(m).widePictureGuardSide);}
 {auto m=makeTree();m.words.erase(Memory::exe+BarJumpRva);assert(!inspect(m).widePictureGuardSide);}
 {auto m=makeTree();m.words[Memory::exe+hudtextedge::nativecode::TextRva]^=1;assert(!inspect(m).widePictureGuardSide);}
 {auto m=makeTree();m.words.erase(Effect);assert(!inspect(m).widePictureGuardSide);}
 {auto m=makeTree();ChangingRead changed{m,EffectV+0x40,Memory::exe+1};auto l=inspectLayout(Root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);assert(l.valid&&!l.widePictureGuardSide);}
 {auto m=makeTree();ChangingRead changed{m,Effect,0x11223344};auto l=inspectLayout(Root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);assert(l.valid&&!l.widePictureGuardSide);}
 {auto m=makeTree();ChangingAtThird changed{m,Wrapper+8,0};auto l=inspectLayout(Root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);assert(l.valid&&!l.widePictureGuardSide);}
 // An effect under an unsupported current leaf is never admitted, even if
 // that leaf happens to have a zero-sized rectangle.
 {auto m=makeTree();constexpr uint32_t Extra=0x110000,ExtraLeaf=0x111000;m.words[Icon+4]=Extra;
  m.transform(Extra,ExtraLeaf,1,1,0,0);m.leaf(ExtraLeaf,Memory::compassV);
  auto l=inspect(m);assert(l.valid&&!l.widePictureColorEligible&&!l.widePictureGuardSide);}
 // With no effect, preserve the pre-existing wide guard and avoid all newly
 // added Bar code reads. A non-supported leaf does not change that old route.
 {auto m=makeTree();m.words[Wrapper+8]=0;CodeCountingRead read{m};auto l=inspectLayout(Root,Memory::exe,authoredParent,read,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(l.widePictureGuardSide==1&&read.codeReads==0);}
 // Context color effects independently require all four callbacks and code.
 {auto m=makeTree();m.words[Ctx+4]=Effect;auto l=inspect(m);assert(widepicture::inspectContext(Frame,m,Memory::exe,true,true).clear);
  m.words[EffectV+0x40]=Memory::exe+1;assert(!widepicture::inspectContext(Frame,m,Memory::exe,true,true).clear);
  assert(!widepicture::inspectContext(Frame,m,Memory::exe,false,true).clear);}
 {auto m=makeTree();m.words[Ctx+4]=Effect;m.value(Ctx+0xc,.5f);
  assert(hudtextedge::inspectContext(Frame,m,Memory::exe,true).clear);
  const auto p=widepicture::inspectContext(Frame,m,Memory::exe,true,true);
  assert(!p.clear&&p.reason==hudtextedge::ContextReject::AlphaValue&&p.node==Ctx+0xc&&p.observed==0x3f000000);}
 {auto m=makeTree();m.words[Ctx+4]=Effect;
  ChangingRead changed{m,EffectV+0x40,Memory::exe+1};
  const auto p=widepicture::inspectContext(Frame,changed,Memory::exe,true,true);
  assert(!p.clear&&p.reason==hudtextedge::ContextReject::EffectChanged&&p.node==Effect&&p.count==1);
  assert(hudtextedge::inspectContext(Frame,m,Memory::exe).clear);}
 {auto m=makeTree();m.words[Ctx+4]=Effect;m.words[Memory::exe+BarDrawRva]^=1;
  auto p=widepicture::inspectContext(Frame,m,Memory::exe,true,true);assert(!p.clear&&p.reason==hudtextedge::ContextReject::NativeColorCode);}
 {Memory m;constexpr uint32_t shifted=0x500000;installCode(m,shifted);assert(widepicture::verifyWideColorBarCode(shifted,m));
  m.words[shifted+BarJumpRva]^=1;assert(!widepicture::verifyWideColorBarCode(shifted,m));}
 // The existing Map-companion scanner never consumes the wide proof. An
 // unreadable optional effect object must not poison its sticky reader.
 {auto m=makeTree();m.words.erase(Effect);hudanchor::CompanionRead<Memory> read{m};
  auto l=inspectLayout(Root,Memory::exe,authoredParent,read,nullptr,true);assert(l.valid&&!l.widePictureGuardSide&&!read.failed&&!read.limited);}
 std::puts("PASS wide native color effects: Picture/Text/Bar, code relocation, unknown and changed paths");return 0;
}
#endif
