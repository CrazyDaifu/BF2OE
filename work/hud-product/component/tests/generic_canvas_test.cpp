#include "../src/group_edge_runtime.hpp"
#include "../src/map_companion.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>
#include <limits>
using namespace hudanchor;
static const float parent[5]={-400,-300,800,600,1};
struct Memory {
 static constexpr uint32_t exe=0x400000,split=exe+0x5377d0,transform=exe+0x535ec8,
  picture=exe+0x535128,map=exe+0x530188,list=exe+0x538418;
 std::map<uint32_t,uint32_t> words;std::vector<uint32_t> reads;
 Memory(){words[split+0x54]=exe+0x4358f0;words[transform+0x54]=exe+0x42d340;words[transform+0x68]=exe+0xd2ab0;
  words[picture+0x54]=words[list+0x54]=exe+0x42bc60;words[picture+0x68]=exe+0x3acab0;words[list+0x68]=exe+0x3c5c80;}
 bool operator()(uint32_t p,uint32_t& v){reads.push_back(p);auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}
 void real(uint32_t p,float v){std::memcpy(&words[p],&v,4);}
 void group(uint32_t p,uint32_t child,uint32_t next=0){words[p]=split;words[p+4]=next;words[p+8]=child;}
 void box(uint32_t p,float x,float y,float w,float h,uint32_t next=0){words[p]=transform;words[p+4]=next;words[p+8]=p+0x100;
  real(p+12,x);real(p+16,y);real(p+20,w);real(p+24,h);words[p+0x100]=picture;words[p+0x104]=0;words[p+0x10c]=0;}
 TreeLayout inspect(uint32_t node){return inspectLayout(node,exe,parent,*this);}
};
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
static TreeLayout rect(float l,float t,float r,float b){TreeLayout out;out.valid=true;out.leaves=1;
 out.group.add(l,t);out.group.add(r,t);out.group.add(r,b);out.group.add(l,b);out.group.finish(true,true);return out;}
using Boundary=Runtime::ContainerBoundary;using Kind=Runtime::FrameKind;
static void structuralIdentity(){
 Memory m;m.group(0x10000,0);assert(isNativeHudSplit(0x10000,Memory::exe,m));
 assert(m.reads.size()==2&&m.reads[0]==0x10000&&m.reads[1]==Memory::split+0x54);
 // A name extension is absent, poisoned, or arbitrary without changing the
 // native structural contract. A different vtable with that Draw is valid.
 m.words[0x1000c]=0xfffffff0;assert(isNativeHudSplit(0x10000,Memory::exe,m));
 m.words[0x10000]=0x990000;m.words[0x990054]=Memory::exe+0x4358f0;assert(isNativeHudSplit(0x10000,Memory::exe,m));
 m.words[0x990054]++;assert(!isNativeHudSplit(0x10000,Memory::exe,m));
 m.words.erase(0x990054);assert(!isNativeHudSplit(0x10000,Memory::exe,m));
 assert(!isNativeHudSplit(0xfffffffcu,Memory::exe,m));
}
static void mixedNativeBranches(){
 Memory m;m.group(0x10000,0x20000);m.words[0x20000]=Memory::map;m.words[Memory::map+0x54]=Memory::exe+0x42d340;
 m.words[0x20004]=0x30000;m.box(0x30000,654,495,140,102);
 const auto mixed=m.inspect(0x10000);assert(!mixed.valid&&mixed.partitionable&&mixed.evidence.reason==TopologyFailure::Map);
 const auto right=m.inspect(0x30000);assert(right.valid&&!right.partitionable);
 Runtime runtime;runtime.width=1600;runtime.height=900;runtime.enter(1,1,{},parent,Boundary::ObservedCanvas);
 runtime.enter(0x10000,2,mixed,parent,Boundary::None);assert(runtime.top()->domain&&!runtime.top()->blocked);
 runtime.enter(0x20000,3,{},parent,Boundary::None,Kind::Map,1);near(runtime.shift,400.f/3);runtime.leave(0x20000,3,Kind::Map);
 runtime.enter(0x30000,4,right,parent,Boundary::None);near(runtime.shift,400.f/3);assert(runtime.top()->owner);
 runtime.leave(0x30000,4);runtime.leave(0x10000,2);runtime.leave(1,1);assert(!runtime.depth&&!runtime.broken);
 // Unknown descendants of an actual Split partition; the unknown node itself
 // cannot authorize a boundary, and unknown Transform subtrees stay blocked.
 m.words[0x20000]=0x990000;m.words[0x990054]=Memory::exe+0x1234;
 assert(m.inspect(0x10000).partitionable);assert(!m.inspect(0x20000).partitionable);
 m.words[0x30008]=0x20000;assert(!m.inspect(0x30000).partitionable);
}
static void barriers(){
 Memory m;m.group(0x10000,0x20000);m.words[0x20000]=Memory::list;m.words[0x20004]=0x30000;
 m.box(0x30000,654,495,140,102);
 const auto interactive=m.inspect(0x10000);assert(!interactive.valid&&!interactive.partitionable&&interactive.evidence.reason==TopologyFailure::Callback);
 Runtime r;r.width=1600;r.height=900;r.enter(1,1,{},parent,Boundary::ObservedCanvas);
 r.enter(0x10000,2,interactive,parent,Boundary::None);assert(r.top()->blocked);
 r.enter(0x30000,3,m.inspect(0x30000),parent,Boundary::None);assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
 r.leave(0x30000,3);r.leave(0x10000,2);r.leave(1,1);
 for(unsigned failure=0;failure<3;++failure){Memory bad;bad.group(0x10000,0x20000);bad.group(0x20000,0);
  if(failure==0)bad.words.erase(0x20008);if(failure==1)bad.words[0x20008]=0x10000;
  if(failure==2){bad.words[0x20000]=0xfffffff0;}
  const auto layout=bad.inspect(0x10000);assert(!layout.valid&&!layout.partitionable);
 }
 TreeLayout partition;partition.partitionable=true;partition.evidence.reason=TopologyFailure::Map;
 for(auto failure:{TopologyFailure::Callback,TopologyFailure::Parent,TopologyFailure::Screen,TopologyFailure::Disabled}){
  Runtime denied;denied.width=1600;denied.height=900;denied.enter(1,1,{},parent,Boundary::ObservedCanvas);
  TreeLayout blocked;blocked.evidence.reason=failure;denied.enter(2,2,blocked,parent,Boundary::None);
  denied.enter(3,3,partition,parent,Boundary::None);assert(denied.top()->blocked&&!denied.top()->domain);
 }
 Runtime outside;outside.width=1600;outside.height=900;outside.enter(1,1,{},parent,Boundary::ObservedCanvas,Kind::Split,0,0,false);
 outside.enter(2,2,partition,parent,Boundary::None);outside.enter(3,3,rect(254,195,394,297),parent,Boundary::None);
 assert(outside.top()->blocked&&!outside.top()->ownShift&&outside.top()->barrierReason==TopologyFailure::InteractionScene);
}
static void boundedFrontier(){
 Memory m;constexpr uint32_t root=0x10000,first=0x20000;
 m.group(root,first);
 for(unsigned i=0;i<90;++i){const uint32_t node=first+i*0x1000;
  m.group(node,node+0x200,i<89?node+0x1000:0);m.box(node+0x200,654,495,140,102);}
 const auto whole=m.inspect(root);assert(!whole.valid&&whole.partitionable&&whole.evidence.reason==TopologyFailure::Limit);
 assert(whole.group.fault); // Its visited prefix never grants a placement.
 Runtime r;r.width=1600;r.height=900;r.enter(1,1,{},parent,Boundary::ObservedCanvas);r.enter(root,2,whole,parent,Boundary::None);
 assert(r.top()->domain&&!r.top()->owner&&!r.top()->ownShift);
 for(unsigned i=0;i<90;++i){const uint32_t node=first+i*0x1000;const auto component=m.inspect(node);
  assert(component.valid&&!component.partitionable&&component.leaves==1);
  r.enter(node,3,component,parent,Boundary::None);near(r.shift,400.f/3);assert(r.top()->owner);
  float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);r.enter(node+0x200,4,{},shifted,Boundary::None,Kind::Transform);
  assert(r.top()->owner&&!r.top()->ownShift);near(r.shift,400.f/3);r.leave(node+0x200,4,Kind::Transform);r.leave(node,3);
 }
 r.leave(root,2);r.leave(1,1);assert(!r.depth&&!r.broken&&!r.hasBorrowedParent());
 // An independent input child rejects as a complete component; its passive
 // sibling can use the outer frontier, but the child's own labels cannot.
 Memory input;input.group(root,first);input.group(first,first+0x200,0x40000);
 input.words[first+0x200]=Memory::list;input.words[first+0x204]=first+0x400;input.box(first+0x400,654,495,140,102);
 input.box(0x40000,4,495,140,102);
 const auto outer=input.inspect(root),component=input.inspect(first);
 assert(outer.partitionable&&outer.evidence.reason==TopologyFailure::Callback);
 assert(!component.valid&&!component.partitionable&&component.evidence.reason==TopologyFailure::Callback);
 Runtime grouped;grouped.width=1600;grouped.height=900;grouped.enter(1,1,{},parent,Boundary::ObservedCanvas);
 grouped.enter(root,2,outer,parent,Boundary::None);assert(grouped.top()->domain&&!grouped.top()->blocked);
 grouped.enter(first,3,component,parent,Boundary::None);assert(grouped.top()->blocked);
 grouped.enter(first+0x400,4,input.inspect(first+0x400),parent,Boundary::None,Kind::Transform);
 assert(grouped.top()->blocked&&!grouped.top()->ownShift);grouped.leave(first+0x400,4,Kind::Transform);grouped.leave(first,3);
 grouped.enter(0x40000,5,input.inspect(0x40000),parent,Boundary::None,Kind::Transform);near(grouped.shift,-400.f/3);
 grouped.leave(0x40000,5,Kind::Transform);grouped.leave(root,2);grouped.leave(1,1);assert(!grouped.depth&&!grouped.broken);
 input.words[first+0x200]=0x990000;input.words[0x990054]=Memory::exe+0x42bc60;input.words[0x990068]=Memory::exe+0x1234;
 assert(input.inspect(root).partitionable&&!input.inspect(first).partitionable&&!input.inspect(first+0x200).partitionable);
}
static void distinctCanvasPolicies(){
 Memory m;m.group(0x10000,0x20000);m.box(0x20000,0,0,800,600,0x30000);m.box(0x30000,654,495,140,102);
 const auto combined=m.inspect(0x10000),overlay=m.inspect(0x20000),corner=m.inspect(0x30000);
 assert(combined.valid&&combined.fullCanvas&&combined.partitionable&&combined.leaves==2);
 assert(overlay.valid&&overlay.fullCanvas&&!overlay.partitionable);
 const float viewports[][2]={{800,600},{1280,1024},{1600,900},{1920,1200},{2520,1080},{3840,1080}};
 for(const auto& viewport:viewports){Runtime r;r.width=viewport[0];r.height=viewport[1];r.enter(1,1,{},parent,Boundary::ObservedCanvas);
  r.enter(0x10000,2,combined,parent,Boundary::None);assert(r.top()->domain&&!r.top()->blocked);
  r.enter(0x20000,3,overlay,parent,Boundary::None,Kind::Transform);assert(r.top()->blocked&&!r.top()->ownShift);r.leave(0x20000,3,Kind::Transform);
  r.enter(0x30000,4,corner,parent,Boundary::None,Kind::Transform);
  const float raw=float(Bf2oeHudLayout::EdgeDelta(viewport[0],viewport[1])),delta=raw>0?raw:0;near(r.top()->ownShift,delta);
  if(delta){assert(r.armRestore(0x90000,0x12345678,Runtime::RestoreMode::ComposedX));assert(r.hasBorrowedParent());r.restored();}
  r.leave(0x30000,4,Kind::Transform);r.enter(0x40000,5,rect(-10,-10,10,10),parent,Boundary::None);
  assert(!r.top()->ownShift&&!r.top()->owner);r.leave(0x40000,5);r.leave(0x10000,2);r.leave(1,1);
  assert(!r.depth&&!r.broken&&!r.viewportScoped&&!r.hasBorrowedParent());
 }
}
static void geometryOwnedOverscan(){
 const auto ammo=rect(238,262,638,301),manual=rect(-430,130,-385,170),outside=rect(430,130,630,170);
 assert(overscanComponentSide(ammo.group)==1&&!overscanComponentSide(manual.group)&&!overscanComponentSide(outside.group));
 assert(!overscanComponentSide(rect(-30,-20,430,20).group));
 for(int side:{-1,1}){Runtime r;r.width=1600;r.height=900;r.enter(1,1,{},parent,Boundary::ObservedCanvas);
  const auto component=side>0?ammo:rect(-638,262,-238,301);r.enter(2,2,component,parent,Boundary::None);near(r.top()->ownShift,side*400.f/3);
  float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);r.enter(3,3,component,shifted,Boundary::None);assert(r.top()->owner&&!r.top()->ownShift);
  r.leave(3,3);r.leave(2,2);r.enter(4,4,manual,parent,Boundary::None);assert(r.top()->blocked&&!r.top()->ownShift);r.leave(4,4);
  r.enter(5,5,outside,parent,Boundary::None);assert(r.top()->blocked&&!r.top()->ownShift);r.leave(5,5);r.leave(1,1);
 }
 const float leftCanvas[5]={-398,261,400,39,1},rightCanvas[5]={-2,261,400,39,1};
 assert(cornerCanvasSide(leftCanvas)==-1&&cornerCanvasSide(rightCanvas)==1&&!cornerCanvasSide(parent));
 for(unsigned field=0;field<4;++field){float invalid[5];std::memcpy(invalid,leftCanvas,20);invalid[field]=std::numeric_limits<float>::quiet_NaN();assert(!cornerCanvasSide(invalid));}
 for(const auto& invalid:{rect(-430,261,-30,300),rect(-398,100,2,139),rect(-398,261,3,300)}){
  const float geometry[5]={invalid.group.bounds.left,invalid.group.bounds.top,
   invalid.group.bounds.right-invalid.group.bounds.left,invalid.group.bounds.bottom-invalid.group.bounds.top,1};assert(!cornerCanvasSide(geometry));
 }
 Runtime corner;corner.width=1600;corner.height=900;corner.enter(1,1,{},leftCanvas,Boundary::ObservedCanvas);
 corner.enter(2,2,rect(-249,262,-65,297),leftCanvas,Boundary::None);near(corner.shift,-400.f/3);
 corner.leave(2,2);corner.leave(1,1);assert(!corner.depth&&!corner.broken);
}
static void nestedCornerCarrier(){
 for(int side:{-1,1}){
  Memory memory;memory.group(0x10000,0x20000);memory.box(0x20000,side<0?149.f:67.f,1,184,35);
  const float currentParent[5]={side<0?-398.f:-2.f,261,400,39,1};
  const auto component=inspectLayout(0x10000,Memory::exe,currentParent,memory);
  assert(component.valid&&component.nativeSplit&&!component.partitionable);
  assert(authoredSide(component.group,0)==side&&!choose(component.group,1600,900).side);
  Runtime r;r.width=1600;r.height=900;r.enter(1,1,{},parent,Boundary::ObservedCanvas);
  r.enter(2,2,component,parent,Boundary::None,Kind::Transform);assert(!r.top()->owner&&!r.top()->areaSide);
  r.enter(0x10000,3,component,currentParent,Boundary::None);assert(!r.top()->domain&&r.top()->areaSide==side);
  near(r.shift,side*400.f/3);assert(r.top()->owner);
  float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);
  r.enter(0x20000,4,component,shifted,Boundary::None,Kind::Transform);near(r.shift,side*400.f/3);assert(!r.top()->ownShift);
  r.leave(0x20000,4,Kind::Transform);r.leave(0x10000,3);r.leave(2,2,Kind::Transform);r.leave(1,1);
  assert(!r.depth&&!r.broken&&!r.viewportScoped);
  Runtime blocked;blocked.width=1600;blocked.height=900;blocked.enter(1,1,{},parent,Boundary::ObservedCanvas);
  TreeLayout callback;callback.evidence.reason=TopologyFailure::Callback;blocked.enter(2,2,callback,parent,Boundary::None,Kind::Transform);
  blocked.enter(0x10000,3,component,currentParent,Boundary::None);assert(blocked.top()->blocked&&!blocked.top()->areaSide&&!blocked.top()->ownShift);
  auto notSplit=component;notSplit.nativeSplit=false;
  Runtime unknown;unknown.width=1600;unknown.height=900;unknown.enter(1,1,{},parent,Boundary::ObservedCanvas);
  unknown.enter(0x10000,3,notSplit,currentParent,Boundary::None);assert(!unknown.top()->areaSide&&!unknown.top()->ownShift);
 }
}
int main(){structuralIdentity();mixedNativeBranches();barriers();boundedFrontier();distinctCanvasPolicies();geometryOwnedOverscan();nestedCornerCarrier();
 std::puts("PASS generic observed canvas: name-free native Split, mixed topology partitions, interactive/read/identity barriers, atomic geometry overscan, full-screen/corner/reticle distinction, six aspects and scoped restore");}
