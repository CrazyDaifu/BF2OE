#define main existing_text_edge_fixture_main
#include "text_edge_group_test.cpp"
#undef main
#include <vector>

struct Recording {
 Memory source;std::vector<uint32_t> addresses;
 bool operator()(uint32_t address,uint32_t& value){addresses.push_back(address);return source(address,value);}
};
static TreeLayout inspectWithEvidence(Recording& r,hudtextedge::Evidence& e){
 return inspectLayout(Root,Memory::exe,Canvas,r,nullptr,false,0,nullptr,&e);
}
static void unchanged(Memory setup,hudtextedge::Reject expected,uint32_t failureNode=0){
 Recording a{setup},b{setup};hudtextedge::Evidence e;
 const auto observed=inspectWithEvidence(a,e);
 const auto baseline=inspectLayout(Root,Memory::exe,Canvas,b);
 assert(a.addresses==b.addresses);
 assert(observed.valid==baseline.valid&&observed.leaves==baseline.leaves&&observed.textEdgeSide==baseline.textEdgeSide&&
        observed.textEdgeCandidate==baseline.textEdgeCandidate&&observed.textEdgeOverhang==baseline.textEdgeOverhang&&
        observed.signature==baseline.signature&&observed.evidence.reason==baseline.evidence.reason);
 assert(e.reason==expected);if(failureNode)assert(e.node==failureNode);
}
int main(){using R=hudtextedge::Reject;
 unchanged(make(1),R::None);
 {auto m=make(1);m.number(Picture+0x24,1);unchanged(m,R::PictureAngle,Picture);}
 {auto m=make(1);m.words.erase(Picture+0x24);unchanged(m,R::PictureAngleRead,Picture);}
 {auto m=make(1);m.words[Picture+0x1c]=0x17000;unchanged(m,R::PictureBinding,Picture);}
 {auto m=make(1);m.words.erase(Picture+0x1c);unchanged(m,R::PictureBindingRead,Picture);}
 {auto m=make(1);m.words[Picture+0x3c]=1;unchanged(m,R::PictureMode,Picture);}
 {auto m=make(1);m.words.erase(Picture+0x3c);unchanged(m,R::PictureModeRead,Picture);}
 {auto m=make(1);m.changingAddress=Picture+0x3c;unchanged(m,R::PictureRecheckChanged,Picture);}
 {auto m=make(1);m.number(Show+0x14,.5f);unchanged(m,R::ShowFade,Show);}
 {auto m=make(1);m.changingAddress=Show+0x14;unchanged(m,R::ShowRecheckChanged,Show);}
 {auto m=make(1);m.number(PictureTransform+20,181);unchanged(m,R::PictureBounds,Picture);}
 {auto m=make(1);m.number(TextTransform+12,2.5f);unchanged(m,R::TextBounds,Text);}
 {auto m=make(1);m.number(Row+16,115);unchanged(m,R::LeafArea,Picture);}
 {auto m=make(1);m.leaf(Picture,Memory::barV);unchanged(m,R::LeafType,Picture);}
 {auto m=make(1);m.words[PictureTransform+4]=0;unchanged(m,R::MissingPrerequisite,Root);}
 {auto m=make(1);m.words[Memory::textV+0x68]=Memory::exe+0x12345;unchanged(m,R::Topology,Text);}
 {auto m=make(1);m.words[Row]=Memory::splitV;m.words[Memory::splitV+0x68]=Memory::exe+0x12345;
  unchanged(m,R::SplitCallback,Row);}
 {auto m=make(1);constexpr uint32_t N=0x17000,V=Memory::exe+0x530088;
  m.words[V+0x54]=Memory::exe+0x42c240;m.words[V+0x68]=Memory::exe+0xd2ab0;
  m.words[Show+4]=N;m.words[N]=V;m.words[N+4]=Row;m.words[N+8]=0x99900;unchanged(m,R::ContextEffect,N);}
 {auto m=make(1);constexpr uint32_t N=0x17000,V=Memory::exe+0x54a448;
  m.words[V+0x54]=Memory::exe+0x42c4e0;m.words[V+0x68]=Memory::exe+0xd2ab0;
  m.words[Show+4]=N;m.words[N]=V;m.words[N+4]=Row;m.words[N+8]=0x99900;m.changingAddress=N+8;
  unchanged(m,R::ContextRecheckChanged,N);}
 constexpr uint32_t F=0x20000,A=0x21000,B=0x22000;
 auto context=[=](){Memory m;m.words[F+0x18]=A;m.words[A]=B;m.words[A+4]=0;m.words[A+0xc]=0x3f800000;m.words[B]=0;m.words[B+4]=0;return m;};
 {auto m=context();auto p=hudtextedge::inspectContext(F,m);assert(p.clear&&p.reason==hudtextedge::ContextReject::None);}
 {auto m=context();m.words[A+4]=7;auto p=hudtextedge::inspectContext(F,m);assert(!p.clear&&p.reason==hudtextedge::ContextReject::Effect&&p.node==A+4&&p.observed==7);}
 {auto m=context();m.words.erase(B+4);auto p=hudtextedge::inspectContext(F,m);assert(!p.clear&&p.reason==hudtextedge::ContextReject::EffectRead&&p.node==B+4);}
 {auto m=context();m.changingAddress=A+0xc;auto p=hudtextedge::inspectContext(F,m);assert(!p.clear&&p.reason==hudtextedge::ContextReject::AlphaChanged&&p.node==A+0xc);}
 std::puts("PASS same-traversal text-edge first rejection and unchanged reader/decisions");
}
