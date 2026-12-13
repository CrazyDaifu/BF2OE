// Experimental, self-contained source fixture. It does not run BF2.
#define WIDE_PICTURE_NO_MAIN
#include "wide_picture_color_effect_test.cpp"
#include "../src/native_predicate_code.hpp"
#include <chrono>
#include <vector>
#include <algorithm>

static constexpr uint32_t Show=0x120000,Conditional=0x121000,AlphaEffect=0x122000,AlphaV=0x123000,
 Predicate=0x124000,PredV=0x125000,Not=0x126000,NotV=0x127000,Bound=0x128000,BoundV=0x129000,
 Literal=0x12a000,LiteralV=0x12b000,BoundValue=0x12c000;

static void installPartialCode(Memory& m,uint32_t exe=Memory::exe){using namespace fadepredicate_native;
 installRange(m,exe,AndRva,AndBytes,AndRelocs,AndRelocCount);
 installRange(m,exe,NotRva,NotBytes,NotRelocs,NotRelocCount);
 installRange(m,exe,BoundBoolRva,BoundBoolBytes,BoundBoolRelocs,BoundBoolRelocCount);
 installRange(m,exe,LiteralBoolRva,LiteralBoolBytes,LiteralBoolRelocs,LiteralBoolRelocCount);
 installRange(m,exe,AlphaTextRva,AlphaTextBytes,AlphaTextRelocs,AlphaTextRelocCount);
 installRange(m,exe,AlphaPictureRva,AlphaPictureBytes,AlphaPictureRelocs,AlphaPictureRelocCount);
 installRange(m,exe,AlphaSetterRva,AlphaSetterBytes,AlphaSetterRelocs,AlphaSetterRelocCount);
 installRange(m,exe,AlphaGetterRva,AlphaGetterBytes,AlphaGetterRelocs,AlphaGetterRelocCount);
 installRange(m,exe,ShowDrawRva,ShowDrawBytes,ShowDrawRelocs,ShowDrawRelocCount);
 installRange(m,exe,AlphaWrapperRva,AlphaWrapperBytes,AlphaWrapperRelocs,AlphaWrapperRelocCount);
 installRange(m,exe,SharedDrawRva,SharedDrawBytes,SharedDrawRelocs,SharedDrawRelocCount);
 installRange(m,exe,DefaultCallbackRva,DefaultCallbackBytes,DefaultCallbackRelocs,DefaultCallbackRelocCount);
}
static Memory fadeTree(){Memory m=makeTree();installPartialCode(m);using namespace fadepredicate_native;
 const uint32_t showV=Memory::exe+0x5386c8;m.words[showV+0x54]=Memory::exe+0x435df0;
 m.words[Background+4]=Show;m.words[Show]=showV;m.words[Show+4]=Conditional;m.words[Show+8]=Predicate;m.value(Show+0x14,1);
 m.context(Conditional,Memory::effectContextV,Text);m.words[Conditional+8]=AlphaEffect;
 m.words[AlphaEffect]=AlphaV;m.words[AlphaV+0x40]=Memory::exe+AlphaSetterRva;m.words[AlphaV+0x44]=Memory::exe+AlphaGetterRva;
 m.words[AlphaV+0x4c]=Memory::exe+AlphaTextRva;m.words[AlphaV+0x50]=Memory::exe+AlphaPictureRva;
 m.words[Predicate]=PredV;m.words[PredV+0x5c]=Memory::exe+AndRva;m.words[Predicate+8]=Not;m.words[Predicate+12]=Literal;
 m.words[Not]=NotV;m.words[NotV+0x5c]=Memory::exe+NotRva;m.words[Not+8]=Bound;
 m.words[Bound]=BoundV;m.words[BoundV+0x5c]=Memory::exe+BoundBoolRva;m.words[Bound+8]=BoundValue;m.words[BoundValue]=1;
 m.words[Literal]=LiteralV;m.words[LiteralV+0x5c]=Memory::exe+LiteralBoolRva;m.words[Literal+8]=1;
 return m;
}
struct CountRead {Memory& m;unsigned reads=0;bool operator()(uint32_t a,uint32_t& v){++reads;return m(a,v);}};
static TreeLayout fadeInspect(Memory& m){return inspectLayout(Root,Memory::exe,authoredParent,m,nullptr,false,0,nullptr,nullptr,1600,900);}
static void veto(const TreeLayout& l,float alpha){Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
 r.enter(Root,200,l,authoredParent,false,Runtime::FrameKind::Transform);
 if(!(!r.top()->ownShift&&r.top()->blocked))std::fprintf(stderr,"alpha %.2f veto=%d blocked=%d shift=%f owner=%d leaves=%u\n",double(alpha),r.top()->widePictureVeto,r.top()->blocked,double(r.top()->ownShift),r.top()->owner,l.leaves);
 assert(!r.top()->ownShift&&r.top()->blocked);if(alpha>0)assert(r.top()->widePictureVeto);}
int main(){
 {Memory m;constexpr uint32_t shifted=0x500000;installCode(m,shifted);installPartialCode(m,shifted);
  assert(partialalpha::verifyPartialCode(shifted,true,m));m.words[shifted+fadepredicate_native::ShowDrawRva]^=1;assert(!partialalpha::verifyPartialCode(shifted,true,m));}
 // A visible background witness remains while another child fades. The
 // native alpha value is not changed and the whole group remains unshifted.
 for(float alpha:{0.f,.1f,.5f,.9f,1.f}){auto m=fadeTree();m.value(Show+0x14,alpha);const auto before=m.words;auto l=fadeInspect(m);
  assert(l.valid&&l.widePictureGuardSide==1);veto(l,alpha);assert(m.words==before);}
 // Actual observed primitive predicate: BoundBool as the Show's direct child.
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[Show+8]=Bound;auto l=fadeInspect(m);assert(l.widePictureGuardSide==1);veto(l,.5f);}
 // Multiple independently owned alpha effects are each closed and rechecked.
 {auto m=fadeTree();m.value(Show+0x14,.5f);constexpr uint32_t next=0x130000,effect2=0x131000,vtable2=0x132000;
  m.words[Conditional+4]=next;m.context(next,Memory::effectContextV,Text);m.words[next+8]=effect2;
  m.words[effect2]=vtable2;for(uint32_t slot:{0x40u,0x44u,0x4cu,0x50u})m.words[vtable2+slot]=m.words[AlphaV+slot];
  auto l=fadeInspect(m);assert(l.widePictureGuardSide==1);veto(l,.5f);
  m.words[vtable2+0x4c]=Memory::exe+1;assert(!fadeInspect(m).widePictureGuardSide);}
 // An object or predicate connection changing during proof is not a receipt.
 {auto m=fadeTree();m.value(Show+0x14,.5f);ChangingRead changed{m,AlphaV+0x40,Memory::exe+1};
  auto l=inspectLayout(Root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);assert(!l.widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);ChangingRead changed{m,Predicate+8,0};
  auto l=inspectLayout(Root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);assert(!l.widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[PredV+0x5c]=Memory::exe+1;assert(!fadeInspect(m).widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[AlphaV+0x50]=Memory::exe+1;assert(!fadeInspect(m).widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[Memory::exe+fadepredicate_native::ShowDrawRva]^=1;assert(!fadeInspect(m).widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[Memory::exe+fadepredicate_native::AndRva]^=1;assert(!fadeInspect(m).widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words.erase(AlphaEffect);assert(!fadeInspect(m).widePictureGuardSide);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);m.words[Not+8]=Predicate;assert(!fadeInspect(m).widePictureGuardSide);}
 // Retain the R61 unsupported-leaf guard even under a valid alpha effect.
 {auto m=fadeTree();m.value(Show+0x14,.5f);constexpr uint32_t extra=0x130000,leaf=0x131000;
  m.words[Icon+4]=extra;m.transform(extra,leaf,1,1,0,0);m.leaf(leaf,Memory::compassV);assert(!fadeInspect(m).widePictureGuardSide);}
 // Exact source root never bypasses existing owner/blocked/4:3 policies.
 {auto m=fadeTree();m.value(Show+0x14,.5f);auto l=fadeInspect(m);Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(2,150,box(350,-50,390,-20),authoredParent,false);assert(r.top()->owner);r.enter(Root,200,l,authoredParent,false,Runtime::FrameKind::Transform);
  assert(!r.top()->widePictureVeto&&!r.top()->ownShift&&r.top()->owner);}
 {auto m=fadeTree();m.value(Show+0x14,.5f);auto l=inspectLayout(Root,Memory::exe,authoredParent,m,nullptr,false,0,nullptr,nullptr,800,600);assert(!l.widePictureGuardSide);}
 // Center-authored groups never obtain a corner-wide veto from this proof.
 {auto m=fadeTree();m.value(Show+0x14,.5f);for(uint32_t n:{Background,Text,Bar,Icon})m.value(n+12,0.f);
  auto l=fadeInspect(m);assert(!l.widePictureGuardSide);}
 // Compare synthetic in-memory map reader cost across stable and fade states.
 for(float alpha:{1.f,.5f}){std::vector<double> times;double reads=0;for(unsigned run=0;run<7;++run){auto m=fadeTree();m.value(Show+0x14,alpha);CountRead r{m};
   auto begin=std::chrono::steady_clock::now();for(unsigned i=0;i<1000;++i){auto l=inspectLayout(Root,Memory::exe,authoredParent,r,nullptr,false,0,nullptr,nullptr,1600,900);assert(l.widePictureGuardSide==1);}
   auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();times.push_back(double(ns)/1000/1000);reads=double(r.reads)/1000;}
  std::sort(times.begin(),times.end());std::printf("alpha=%.1f fake-map reads=%.1f median-us=%.3f (not BF2 FPS)\n",double(alpha),reads,times[3]);}
 std::puts("PASS partial alpha reader/Runtime candidate and guards");
}
