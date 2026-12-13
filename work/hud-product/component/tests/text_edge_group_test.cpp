#include "../src/group_edge_runtime.hpp"
#include "../src/text_edge_context.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,transformV=exe+0x535ec8,splitV=exe+0x5377d0,
  showV=exe+0x5386c8,pictureV=exe+0x535128,textV=exe+0x5360c0,barV=exe+0x538f70;
 std::map<uint32_t,uint32_t> words;
 uint32_t changingAddress=0;unsigned seenChanging=0;
 Memory(){
  words[transformV+0x54]=exe+0x42d340;words[transformV+0x68]=exe+0xd2ab0;
  words[splitV+0x54]=exe+0x4358f0;words[splitV+0x68]=exe+0xd2ab0;
  words[showV+0x54]=exe+0x435df0;
  for(uint32_t v:{pictureV,textV,barV})words[v+0x54]=exe+0x42bc60;
  words[pictureV+0x68]=exe+0x3acab0;words[textV+0x68]=exe+0x3d39b0;words[barV+0x68]=exe+0x3d1450;
 }
 bool operator()(uint32_t address,uint32_t& value){auto it=words.find(address);if(it==words.end())return false;
  value=it->second;if(address==changingAddress&&++seenChanging==2)value+=4;return true;}
 void number(uint32_t address,float value){std::memcpy(&words[address],&value,4);}
 void transform(uint32_t p,uint32_t child,float x,float y,float w,float h,uint32_t sibling=0){
  words[p]=transformV;words[p+4]=sibling;words[p+8]=child;
  number(p+12,x);number(p+16,y);number(p+20,w);number(p+24,h);
 }
 void leaf(uint32_t p,uint32_t v){words[p]=v;words[p+4]=0;
  if(v==pictureV||v==barV){words[p+0xc]=0;words[p+0x1c]=p+0x20;number(p+0x24,0);words[p+0x3c]=0;}}
 void show(uint32_t p,uint32_t next,float alpha){words[p]=showV;words[p+4]=next;number(p+0x14,alpha);}
};
static constexpr uint32_t Root=0x10000,Show=0x11000,Row=0x12000,PictureTransform=0x13000,
 Picture=0x14000,TextTransform=0x15000,Text=0x16000;
static const float Canvas[5]={-400,-300,800,600,1};
static Memory make(int side){Memory m;
 m.transform(Root,Show,side>0?620.f:0.f,488,180,60,0x77700); // root sibling must be excluded
 m.show(Show,Row,1);m.transform(Row,PictureTransform,0,98,180,14);
 m.transform(PictureTransform,Picture,0,0,180,14,TextTransform);m.leaf(Picture,Memory::pictureV);
 m.transform(TextTransform,Text,side>0?2.f:-2.f,-2,180,14);m.leaf(Text,Memory::textV);
 return m;
}
static TreeLayout inspect(Memory& m){return inspectLayout(Root,Memory::exe,Canvas,m);}
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
static void accepted(){
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  Memory m=make(side);const auto layout=inspect(m);assert(layout.valid&&layout.textEdgeSide==side&&layout.leaves==2);
  assert(choose(layout.group,size.first,size.second).reason==Reason::ManualOrOverscan);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},Canvas,true);
  r.enter(Root,200,layout,Canvas,false,Runtime::FrameKind::Transform);
  const float edge=float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));const float shift=edge>2?edge-2:0;
  near(r.top()->ownShift,side*shift);assert(r.top()->owner==(shift>0));
  float inherited[5];std::memcpy(inherited,r.top()->adjusted,sizeof inherited);
  const auto child=inspectLayout(Row,Memory::exe,inherited,m);
  r.enter(Row,300,child,inherited,false,Runtime::FrameKind::Transform);
  near(r.top()->ownShift,0);assert(r.top()->owner==(shift>0));
  r.leave(Row,300,Runtime::FrameKind::Transform);r.leave(Root,200,Runtime::FrameKind::Transform);r.leave(1,100);
  assert(!r.depth&&!r.broken);
 }
 // Two current rows belong to the same carrier. A hidden downstream branch
 // is not in the native current Show traversal; once shown, its unsupported
 // callback must revoke the fresh whole-group proof.
 {auto m=make(1);constexpr uint32_t Show2=0x17000,Row2=0x18000,PicT2=0x19000,Pic2=0x1a000,
   TextT2=0x1b000,Text2=0x1c000,Hidden=0x1d000,Unknown=0x1e000,UnknownV=0x1f000;
  m.words[Row+4]=Show2;m.show(Show2,Row2,1);m.transform(Row2,PicT2,0,84,180,14,Hidden);
  m.transform(PicT2,Pic2,0,0,180,14,TextT2);m.leaf(Pic2,Memory::pictureV);
  m.transform(TextT2,Text2,2,-2,180,14);m.leaf(Text2,Memory::textV);
  m.show(Hidden,Unknown,0);m.words[UnknownV+0x54]=Memory::exe+0x42bc60;m.words[UnknownV+0x68]=Memory::exe+0x12345;m.leaf(Unknown,UnknownV);
  const auto layout=inspect(m);assert(layout.valid&&layout.leaves==4&&layout.textEdgeSide==1);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},Canvas,true);
  r.enter(Root,200,layout,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->owner);near(r.top()->ownShift,400.f/3.f-2.f);
  float inherited[5];std::memcpy(inherited,r.top()->adjusted,sizeof inherited);
  r.enter(Row,300,{},inherited,false,Runtime::FrameKind::Transform);assert(r.top()->owner&&!r.top()->ownShift);
  r.leave(Row,300,Runtime::FrameKind::Transform);r.enter(Row2,400,{},inherited,false,Runtime::FrameKind::Transform);
  assert(r.top()->owner&&!r.top()->ownShift);r.leave(Row2,400,Runtime::FrameKind::Transform);
  m.number(Hidden+0x14,1);assert(!inspect(m).valid);
 }
}
static void rejected(){
 {auto m=make(1);m.number(Picture+0x24,1);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words[Picture+0x1c]=0x17000;m.words[0x17000]=0;assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words.erase(Picture+0x1c);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words.erase(Picture+0x24);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words.erase(Picture+0x3c);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words[Picture+0x3c]=1;assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.changingAddress=Picture+0x3c;assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.changingAddress=Picture+0x1c;assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(Show+0x14,.5f);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.changingAddress=Show+0x14;assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(PictureTransform+20,181);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(TextTransform+12,2.5f);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(-1);m.number(TextTransform+12,-2.5f);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(Root+12,600);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(Root+16,300);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.number(Row+16,115);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.leaf(Picture,Memory::textV);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.leaf(Text,Memory::pictureV);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.leaf(Picture,Memory::barV);assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);m.words[Memory::textV+0x68]=Memory::exe+0x12345;assert(!inspect(m).valid);}
 {auto m=make(1);m.number(Show+0x14,0);auto l=inspect(m);assert(l.valid&&!l.leaves&&!l.textEdgeSide);}
 {auto m=make(1);m.words[Row]=Memory::splitV;m.words[Memory::splitV+0x68]=Memory::exe+0x12345;
  assert(inspect(m).textEdgeSide==0);}
 {auto m=make(1);constexpr uint32_t Node=0x17000,V=Memory::exe+0x54a448;
  m.words[V+0x54]=Memory::exe+0x42c4e0;m.words[V+0x68]=Memory::exe+0xd2ab0;
  m.words[Show+4]=Node;m.words[Node]=V;m.words[Node+4]=Row;m.words[Node+8]=0x99900;
  assert(inspect(m).textEdgeSide==1);m.changingAddress=Node+8;assert(inspect(m).textEdgeSide==0);
 }
 {auto m=make(1);constexpr uint32_t Node=0x17000,V=Memory::exe+0x530088;
  m.words[V+0x54]=Memory::exe+0x42c240;m.words[V+0x68]=Memory::exe+0xd2ab0;
  m.words[Show+4]=Node;m.words[Node]=V;m.words[Node+4]=Row;m.words[Node+8]=0x99900;
  assert(inspect(m).textEdgeSide==0);m.words[Node+8]=0;assert(inspect(m).textEdgeSide==1);
 }
 for(int side:{-1,1}){auto m=make(side);const auto layout=inspect(m);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},Canvas,true);
  TreeLayout manual;manual.valid=true;manual.group.add(-410,190);manual.group.add(-390,190);manual.group.add(-390,290);manual.group.add(-410,290);manual.group.finish(true,true);
  r.enter(2,200,manual,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->blocked);
  r.enter(Root,300,layout,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
 }
 {auto m=make(1);const auto layout=inspect(m);Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},Canvas,true);
  TreeLayout owned;owned.valid=true;owned.group.add(350,190);owned.group.add(390,190);owned.group.add(390,290);owned.group.add(350,290);owned.group.finish(true,true);
  r.enter(2,200,owned,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->owner);
  r.enter(Root,300,layout,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->owner&&!r.top()->ownShift);
 }
 {auto m=make(1);const auto layout=inspect(m);Runtime r;r.width=1600;r.height=900;
  r.enter(1,100,{},Canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,false);
  r.enter(Root,300,layout,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->blocked&&!r.top()->ownShift);
 }
 {auto m=make(1);const auto layout=inspect(m);Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},Canvas,true);
  TreeLayout mixed;mixed.valid=true;mixed.independentSides=true;
  mixed.group.add(-399,180);mixed.group.add(410,180);mixed.group.add(410,290);mixed.group.add(-399,290);mixed.group.finish(true,true);
  r.enter(2,200,mixed,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->sidePartition&&!r.top()->blocked);
  r.enter(Root,300,layout,Canvas,false,Runtime::FrameKind::Transform);assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
 }
}
static void narrow(){
 for(int side:{-1,1})for(float width:{800.f,802.f,804.f,806.f}){
  auto m=make(side);const auto layout=inspect(m);Runtime r;r.width=width;r.height=600;r.enter(1,100,{},Canvas,true);
  r.enter(Root,200,layout,Canvas,false,Runtime::FrameKind::Transform);
  const float edge=float(Bf2oeHudLayout::EdgeDelta(width,600.f));const float shift=edge>2?edge-2:0;
  near(r.top()->ownShift,side*shift);
  if(shift)assert(std::fabs((side>0?layout.group.bounds.right:layout.group.bounds.left)+r.top()->ownShift)<=300.f*width/600.f+.001f);
 }
}
static void context(){
 constexpr uint32_t Frame=0x20000,A=0x21000,B=0x22000;
 auto makeContext=[=](){Memory m;m.words[Frame+0x18]=A;m.words[A]=B;m.words[A+4]=0;m.words[A+0xc]=0x3f800000;
  m.words[B]=0;m.words[B+4]=0;return m;};
 {auto m=makeContext();auto p=hudtextedge::inspectContext(Frame,m);assert(p.clear&&p.count==2);}
 {auto m=makeContext();m.words[A+4]=1;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.words[B+4]=1;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.words[A+0xc]=0x3f000000;
  assert(!hudtextedge::inspectContext(Frame,m).clear);
  assert(hudtextedge::inspectContext(Frame,m,0,true).clear);
  m.words[B+4]=1;assert(!hudtextedge::inspectContext(Frame,m,0,true).clear);}
 for(uint32_t bits:{0x3f800001u,0x7fc00000u,0xbf000000u}){
  auto m=makeContext();m.words[A+0xc]=bits;
  assert(!hudtextedge::inspectContext(Frame,m,0,true).clear);
 }
 {auto m=makeContext();m.words[B]=A;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.words.erase(B+4);assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.words[Frame+0x18]=0;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.changingAddress=A;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {auto m=makeContext();m.changingAddress=A+0xc;assert(!hudtextedge::inspectContext(Frame,m).clear);}
 {Memory m;assert(!hudtextedge::inspectContext(0,m).clear);}
}
int main(){accepted();rejected();narrow();context();std::puts("PASS complete unrotated picture/text minor-edge group, context, mirrors and conservative negatives");return 0;}
