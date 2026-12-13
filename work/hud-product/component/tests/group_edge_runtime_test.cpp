#include "../src/group_edge_runtime.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <limits>
#include "map_companion_cases.hpp"
#include "weapon_gui_tree_cases.hpp"
using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,splitV=0x9377d0,transformV=0x935ec8,pictureV=0x935128,textV=0x9360c0,baseTextV=0x939a70,barV=0x938f70,compassV=0x938b10,
  contextV=0x930088,baseContextV=0x94a1d0,effectContextV=0x94a448,occupiedV=0x9369e8;
 std::map<uint32_t,uint32_t> words;
 Memory(){words[splitV+0x54]=exe+0x4358f0;words[splitV+0x68]=exe+0xd2ab0;words[transformV+0x54]=exe+0x42d340;words[transformV+0x68]=exe+0xd2ab0;
  for(auto v:{pictureV,textV,baseTextV,barV,compassV,occupiedV})words[v+0x54]=exe+0x42bc60;
  words[pictureV+0x68]=exe+0x3acab0;words[textV+0x68]=words[baseTextV+0x68]=exe+0x3d39b0;words[barV+0x68]=exe+0x3d1450;words[compassV+0x68]=exe+0x3d0230;
  words[occupiedV+0x68]=exe+0x3c8d10;
  for(auto v:{contextV,baseContextV,effectContextV}){words[v+0x54]=exe+(v==effectContextV?0x42c4e0:0x42c240);words[v+0x68]=exe+0xd2ab0;}
 }
 bool operator()(uint32_t a,uint32_t& v){auto i=words.find(a);if(i==words.end())return false;v=i->second;return true;}
 void value(uint32_t a,float v){std::memcpy(&words[a],&v,4);}
 void split(uint32_t p,uint32_t child,uint32_t sibling=0){words[p]=splitV;words[p+4]=sibling;words[p+8]=child;}
 void transform(uint32_t p,uint32_t child,float x,float y,float w,float h,uint32_t sibling=0){words[p]=transformV;words[p+4]=sibling;words[p+8]=child;
  value(p+12,x);value(p+16,y);value(p+20,w);value(p+24,h);}
 void leaf(uint32_t p,uint32_t v=pictureV,uint32_t sibling=0){words[p]=v;words[p+4]=sibling;
  if(v==pictureV||v==barV){words[p+12]=0;words[p+0x1c]=p+0x20;value(p+0x24,0);words[p+0x18]=0xdeadbeef;}
  if(v==occupiedV){words[p+8]=1;words[p+0x1c]=p+0x30;words[p+0x20]=p+0x34;words[p+0x30]=words[p+0x34]=0;value(p+0x24,16);value(p+0x28,19);}}
 void context(uint32_t p,uint32_t v,uint32_t next){words[p]=v;words[p+4]=next;words[p+8]=0xdeadbeef;}
 TreeLayout inspect(uint32_t p,const float* parent){return inspectLayout(p,exe,parent,*this);}
};
static const float authoredParent[5]={-400,-300,800,600,1};
static TreeLayout box(float l,float t,float r,float b){TreeLayout v;v.group.add(l,t);v.group.add(r,t);v.group.add(r,b);v.group.add(l,b);v.group.finish(true,true);v.valid=true;v.signature=1;return v;}
static void near(float a,float b){if(!(std::fabs(a-b)<.001f))std::fprintf(stderr,"near actual=%g expected=%g\n",double(a),double(b));assert(std::fabs(a-b)<.001f);}
static uint32_t floatWord(float v){uint32_t word=0;std::memcpy(&word,&v,4);return word;}
static void pictureClusterAdmission(){
 // Side hints are ephemeral results of the fresh structural scanner, not names.
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  TreeLayout l=side<0?box(-306,-45,-285,-17):box(285,-45,306,-17);l.pictureClusterSide=side;
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},authoredParent,true);
  r.enter(2,200,l,authoredParent,false,Runtime::FrameKind::Transform);
  const float delta=float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));near(r.top()->ownShift,side*delta);
  assert(r.top()->owner==(delta!=0));r.leave(2,200,Runtime::FrameKind::Transform);r.leave(1,100);
  Runtime disabled;disabled.width=size.first;disabled.height=size.second;
  disabled.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,false);
  disabled.enter(2,200,l,authoredParent,false,Runtime::FrameKind::Transform);assert(disabled.top()->blocked&&!disabled.top()->ownShift);
 }
 TreeLayout l=box(285,-45,306,-17);l.pictureClusterSide=1;
 Runtime owned;owned.width=1600;owned.height=900;owned.enter(1,100,{},authoredParent,true);
 owned.enter(2,200,box(350,-50,390,-20),authoredParent,false);assert(owned.top()->owner);
 owned.enter(3,300,l,authoredParent,false,Runtime::FrameKind::Transform);assert(!owned.top()->ownShift&&owned.top()->owner);
 for(int invalid:{0,2,-2}){l.pictureClusterSide=invalid;Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(2,200,l,authoredParent,false,Runtime::FrameKind::Transform);assert(!r.top()->ownShift);}
 std::puts("PASS unnamed cluster hints: both sides, 4:3/wide, owner, disabled and invalid gates");
}
static void miniMapAuthoredAdmission(){
 // Side admission and actual Runtime entry must agree. An in-canvas center
 // alone cannot distinguish a manually placed map from an uncorrected one.
 struct Mini {float x,y,w,h;int side;};
 const Mini cases[]={{-498,-296,204,204,0},{294,-296,204,204,0},
  {-414,130,160,160,0},{-395,107,200,175,-1},{197,-300,197,197,1}};
 const float viewports[][2]={{800,600},{1600,900},{2520,1080}}; // 4:3, 16:9, 21:9
 TreeLayout barrier;barrier.evidence.reason=TopologyFailure::Map;
 for(const auto& viewport:viewports)for(const auto& map:cases){
  const int side=miniMapSide(map.x,map.y,map.w,map.h);assert(side==map.side);
  Runtime r;r.width=viewport[0];r.height=viewport[1];
  r.enter(1,100,{},authoredParent,true);r.enter(2,200,barrier,authoredParent,false);
  r.enter(3,300,{},authoredParent,false,Runtime::FrameKind::Map,side);
  const float delta=float(Bf2oeHudLayout::EdgeDelta(double(r.width),double(r.height)));
  near(r.top()->ownShift,side*delta);assert(r.top()->owner==(side!=0&&delta>0));
  if(!side){assert(!r.top()->argument&&!r.hasBorrowedParent());near(r.top()->adjusted[0],authoredParent[0]);}
  const float shift=r.shift;float inherited[5];std::memcpy(inherited,r.top()->adjusted,20);
  r.enter(4,400,{},inherited,false);assert(!r.top()->ownShift);near(r.shift,shift);
  r.leave(4,400);r.leave(3,300,Runtime::FrameKind::Map);r.leave(2,200);r.leave(1,100);
  assert(!r.depth&&!r.hasBorrowedParent()&&!r.broken);
 }
 std::puts("PASS mini map authored admission: RECBZ/manual overscan preserved; bf2/escape in-canvas sides, 4:3/16:9/21:9, single inherited owner");
}
static void typedButtonDoesNotPoisonSeparateMapBranch(){
 // R45 diagnostic evidence: a stock Button under IngameHud was the first
 // unsupported Callback, while a separate MapSplit drew a typed mini map.
 // The Split may partition around this exact button; the button-containing
 // Transform and unknown callbacks must remain blocked.
 const uint32_t buttonV=Memory::exe+0x538c88,mapV=Memory::exe+0x530188;
 Memory m;m.words[buttonV+0x54]=Memory::exe+0x42bc60;m.words[buttonV+0x68]=Memory::exe+0x3d0d20;
 m.words[mapV+0x54]=Memory::exe+0x42d340;m.words[mapV+0x68]=Memory::exe+0x384a80;
 m.split(0x10000,0x11000);m.leaf(0x11000,buttonV,0x12000);m.split(0x12000,0x13000);m.leaf(0x13000,mapV);
 auto mixed=m.inspect(0x10000,authoredParent);assert(!mixed.valid&&mixed.evidence.reason==TopologyFailure::Callback&&mixed.partitionable);
 auto mapBranch=m.inspect(0x12000,authoredParent);assert(!mapBranch.valid&&mapBranch.evidence.reason==TopologyFailure::Map&&mapBranch.partitionable);
 for(const auto& viewport:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  Runtime r;r.width=viewport.first;r.height=viewport.second;
  r.enter(1,100,{},authoredParent,true);r.enter(0x10000,200,mixed,authoredParent,false);
  assert(r.top()->domain&&!r.top()->blocked&&!r.top()->ownShift);
  r.enter(0x12000,300,mapBranch,authoredParent,false);assert(r.top()->domain&&!r.top()->blocked&&!r.top()->ownShift);
  r.enter(0x13000,400,{},authoredParent,false,Runtime::FrameKind::Map,1);
  near(r.top()->ownShift,float(Bf2oeHudLayout::EdgeDelta(viewport.first,viewport.second)));
  r.leave(0x13000,400,Runtime::FrameKind::Map);r.leave(0x12000,300);r.leave(0x10000,200);r.leave(1,100);assert(!r.depth&&!r.broken);
 }
 m.words[buttonV+0x68]=Memory::exe+0x399999;auto unknown=m.inspect(0x10000,authoredParent);
 assert(!unknown.valid&&unknown.evidence.reason==TopologyFailure::Callback&&!unknown.partitionable);
 m.words[buttonV+0x68]=Memory::exe+0x3d0d20;m.transform(0x14000,0x11000,0,0,100,100);
 auto buttonParent=m.inspect(0x14000,authoredParent);assert(!buttonParent.valid&&buttonParent.evidence.reason==TopologyFailure::Callback&&!buttonParent.partitionable);
 // A known button does not grant map movement through an interactive-scene
 // gate or a parent that was already invalidated by a write/restore failure.
 Runtime interactive;interactive.width=1600;interactive.height=900;
 interactive.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,false);
 interactive.enter(0x10000,200,mixed,authoredParent,false);interactive.enter(0x12000,300,mapBranch,authoredParent,false);
 interactive.enter(0x13000,400,{},authoredParent,false,Runtime::FrameKind::Map,1);
 assert(!interactive.top()->owner&&!interactive.top()->ownShift&&interactive.top()->barrierReason==TopologyFailure::InteractionScene);
 std::puts("PASS typed button sibling partition: BF2 map restored; unknown callback and button parent remain blocked");
}
struct AuthoredLeaf {float x,y,w,h;uint32_t v=Memory::pictureV;};
// The live log failed at930088/82C240 and94A448/82C4E0. Keep their real
// vptr/callback chain around each authored Transform, rather than substituting
// a bare leaf. Poisoned context+8 must never be read as a child.
static void wrappedGroup(Memory& m,uint32_t root,const AuthoredLeaf* leaves,unsigned count){
 m.split(root,root+0x100,0xdeadbeef);m.context(root+0x100,Memory::baseContextV,root+0x200);
 m.context(root+0x200,Memory::effectContextV,count?root+0x1000:0);
 for(unsigned i=0;i<count;++i){const auto& a=leaves[i];const uint32_t node=root+0x1000*(i+1);
  m.transform(node,node+0x100,a.x,a.y,a.w,a.h,i+1<count?node+0x1000:0);
  m.context(node+0x100,Memory::contextV,node+0x200);m.context(node+0x200,Memory::effectContextV,node+0x300);m.leaf(node+0x300,a.v);
 }
}
static void occupiedVehicleGroup(){
 const uint32_t root=0x90000,first=root+0x1000;const float vehicleParent[5]={-398,261,400,39,1};
 // AP BottomLeftSecondaryHealth SOURCE: the icon, armor picture/bar, and
 // six Occupied dots remain one branch. Dot coordinate bindings are pointers
 // to live int32 data; width/height are the renderer's own float fields.
 const AuthoredLeaf leaves[]={{149,1,80,35},{233,12,100,6},{250,7,79,8,Memory::barV},
  {149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},
  {149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV}};
 Memory m;wrappedGroup(m,root,leaves,9);const auto layout=m.inspect(root,vehicleParent);
 assert(layout.valid&&layout.leaves==9&&layout.barLeaves==1&&!layout.fullCanvas);
 near(layout.group.bounds.left,-249);near(layout.group.bounds.right,-65);near(layout.group.bounds.top,262);near(layout.group.bounds.bottom,297);
 assert(!authoredSide(layout.group)&&authoredSide(layout.group,0)==-1); // the old100-unit centre exclusion rejected the whole vehicle group
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  TreeLayout mirror=layout;if(side>0){mirror.group={};mirror.group.add(65,262);mirror.group.add(249,262);mirror.group.add(249,297);mirror.group.add(65,297);mirror.group.finish(true,true);}
  float liveParent[5];std::memcpy(liveParent,vehicleParent,20);if(side>0)liveParent[0]=-2;
  Runtime runtime;runtime.width=size.first;runtime.height=size.second;
  runtime.enter(1,100,{},liveParent,Runtime::ContainerBoundary::ObservedCanvas);
  runtime.enter(root,200,mirror,liveParent,false);const float delta=side*float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));
  near(runtime.shift,delta);assert(runtime.top()->owner==(delta!=0)&&!runtime.top()->blocked);float shifted[5];std::memcpy(shifted,runtime.top()->adjusted,20);
  runtime.enter(first,300,{},shifted,false,Runtime::FrameKind::Transform);near(runtime.shift,delta);assert(!runtime.top()->ownShift);
  runtime.leave(first,300,Runtime::FrameKind::Transform);runtime.leave(root,200);runtime.leave(1,100);assert(!runtime.depth&&!runtime.broken);
 }
 // The actual live corner canvas grants the same half-plane placement without
 // any declared native area role.
 Runtime ordinary;ordinary.width=1600;ordinary.height=900;ordinary.enter(1,100,{},vehicleParent,true);ordinary.enter(root,200,layout,vehicleParent,false);
 assert(ordinary.top()->owner);near(ordinary.top()->ownShift,-400.f/3);
 for(int side:{-1,1}){auto cross=layout;cross.group=box(-249,262,65,297).group;Runtime runtime;runtime.width=1600;runtime.height=900;
  runtime.enter(1,100,{},vehicleParent,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,side);
  runtime.enter(root,200,cross,vehicleParent,false);assert(!runtime.top()->owner&&!runtime.top()->ownShift);}
 const uint32_t seat=root+0x4000+0x300;
 // Integer bindings may lie beyond the creation wrapper. Read the pointee,
 // include that live footprint, and do not reinterpret the pointer as X/Y.
 m.words[seat+0x30]=uint32_t(-30);m.words[seat+0x34]=uint32_t(-10);auto moved=m.inspect(root,vehicleParent);
 assert(moved.valid&&moved.leaves==9);near(moved.group.bounds.left,-279);near(moved.group.bounds.top,252);
 m.words[seat+0x30]=m.words[seat+0x34]=0;
 for(uint32_t field:{seat+0x1c,seat+0x20,seat+0x24,seat+0x28,seat+0x30,seat+0x34}){
  Memory fault=m;fault.words.erase(field);assert(fault.inspect(root,vehicleParent).evidence.reason==TopologyFailure::PayloadRead);
 }
 {Memory fault=m;fault.value(seat+0x28,-1);assert(fault.inspect(root,vehicleParent).evidence.reason==TopologyFailure::PayloadRead);}
 {Memory fault=m;fault.value(seat+0x24,std::numeric_limits<float>::quiet_NaN());assert(!fault.inspect(root,vehicleParent).valid);}
 {Memory hidden=m;hidden.words[seat+8]=0;hidden.words.erase(seat+0x1c);hidden.words.erase(seat+0x24);
  auto quiet=hidden.inspect(root,vehicleParent);assert(quiet.valid&&quiet.leaves==8);}
 {Memory unknown=m;unknown.words[Memory::occupiedV+0x68]=Memory::exe+0x3c8d14;
  const auto rejected=unknown.inspect(root,vehicleParent);assert(!rejected.valid&&rejected.evidence.reason==TopologyFailure::Callback);
  Runtime runtime;runtime.width=1600;runtime.height=900;runtime.enter(1,100,{},vehicleParent,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,-1);
  runtime.enter(root,200,rejected,vehicleParent,false);assert(runtime.top()->blocked&&!runtime.top()->owner);
  runtime.enter(first,300,layout,vehicleParent,false,Runtime::FrameKind::Transform);assert(runtime.top()->blocked&&!runtime.top()->owner);}
 std::puts("PASS Occupied vehicle group: actual AP icon/armor/six-seat SOURCE replay, pointee int coordinates and own dimensions, live corner-canvas half-plane/mirror/three aspects, single owner, hidden/fault/unknown/cross-centre rejection");
}
static void offscreenOccupiedCornerCarrier(){
 // AP-style lower-left carrier with an ordinary icon and armor bar plus a
 // visible seat and a second seat whose current bound Y is far offscreen.
 constexpr uint32_t carrier=0x140000,root=0x150000,seat=root+0x4000+0x300,absent=root+0x5000+0x300;
 constexpr uint32_t farX=0x646463,farY=0x207c0080;
 const AuthoredLeaf leaves[]={{149,1,80,35},{233,12,100,6},{250,7,79,8,Memory::barV},
                            {149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV}};
 Memory m;wrappedGroup(m,root,leaves,5);m.words[root+4]=0;
 m.transform(carrier,root,-1,563,400,64);
 m.words[root+0x108]=m.words[root+0x208]=0;
 for(unsigned i=1;i<=5;++i){
  const auto branch=root+0x1000*i;
  m.words[branch+0x108]=m.words[branch+0x208]=0;
 }
 for(auto node:{seat,absent}){m.value(node+0x24,8);m.value(node+0x28,8);}
 m.words[absent+0x30]=farX;
 m.words[absent+0x34]=farY;
 auto inspect=[carrier](Memory& memory,bool verifiedContext){
  return inspectLayout<Memory>(carrier,Memory::exe,authoredParent,memory,nullptr,false,0,nullptr,nullptr,
                               0,0,true,nullptr,nullptr,nullptr,verifiedContext);
 };
 auto place=[carrier](const TreeLayout& layout){
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(carrier,200,layout,authoredParent,false,Runtime::FrameKind::Transform);
  assert(r.top()->owner==(r.top()->ownShift!=0));
  return r.top()->ownShift;
 };
 const auto before=m.words;
 const auto ordinary=inspect(m,false);
 assert(ordinary.valid&&ordinary.leaves==5&&ordinary.group.bounds.right>400&&ordinary.group.bounds.bottom>1.e8f);
 near(place(ordinary),0);
 const auto bounded=inspect(m,true);
 assert(bounded.valid&&bounded.leaves==4&&bounded.rootCornerSide==-1);
 near(bounded.group.bounds.left,-252);near(bounded.group.bounds.right,-68);
 near(bounded.group.bounds.top,264);near(bounded.group.bounds.bottom,299);
 near(place(bounded),-400.f/3.f);
 assert(m.words==before);
 // A deployment scene can separately admit its proved passive native corner,
 // even though the outer full canvas is blocked and supplies no area side.
 const float leftCorner[5]={-401,263,400,64,1};
 const auto passiveSplit=inspectLayout<Memory>(root,Memory::exe,leftCorner,m,nullptr,false,0,nullptr,nullptr,
                                             0,0,true,nullptr,nullptr,nullptr,true);
 assert(passiveSplit.valid&&passiveSplit.nativeSplit&&passiveSplit.leaves==4);
 Runtime deployment;deployment.width=1600;deployment.height=900;
 deployment.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,false);
 assert(deployment.top()->blocked&&deployment.top()->barrierReason==TopologyFailure::InteractionScene&&!deployment.top()->areaSide);
 deployment.enter(root,200,passiveSplit,leftCorner,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,0,0,false,0,0,0,true);
 assert(deployment.top()->deploymentCorner&&deployment.top()->passiveAllowed&&deployment.top()->areaSide==-1);
 assert(!deployment.top()->blocked&&deployment.top()->owner);near(deployment.top()->ownShift,-400.f/3.f);
 deployment.leave(root,200);
 deployment.enter(root+4,300,passiveSplit,leftCorner,false);
 assert(!deployment.top()->deploymentCorner&&!deployment.top()->owner&&!deployment.top()->ownShift);
 assert(deployment.top()->blocked&&deployment.top()->barrierReason==TopologyFailure::InteractionScene);
 deployment.leave(root+4,300);deployment.leave(1,100);assert(!deployment.depth&&!deployment.broken);
 // A proved corner may itself be the first observed native Split, without an
 // enclosing runtime frame. Its complete group still owns one translation;
 // descendants inherit it rather than individually moving Picture/Text/Bar.
 {Runtime rootCorner;rootCorner.width=1600;rootCorner.height=900;
  rootCorner.enter(root,200,passiveSplit,leftCorner,Runtime::ContainerBoundary::ObservedCanvas,
                   Runtime::FrameKind::Split,0,0,false,0,0,0,true);
  assert(rootCorner.top()->domain&&rootCorner.top()->deploymentCorner&&rootCorner.top()->passiveAllowed);
  assert(!rootCorner.top()->blocked&&rootCorner.top()->owner);near(rootCorner.top()->ownShift,-400.f/3.f);
  float inherited[5];std::memcpy(inherited,rootCorner.top()->adjusted,sizeof inherited);
  const auto childLayout=box(-395,264,-262,299);
  rootCorner.enter(root+0x1000,300,childLayout,inherited,false,Runtime::FrameKind::Transform);
  assert(rootCorner.top()->owner&&!rootCorner.top()->ownShift);near(rootCorner.top()->shift,-400.f/3.f);
  rootCorner.leave(root+0x1000,300,Runtime::FrameKind::Transform);rootCorner.leave(root,200);
  assert(!rootCorner.depth&&!rootCorner.broken);
 }
 // A root without the fresh deployment-corner proof stays fully blocked.
 {Runtime unproved;unproved.width=1600;unproved.height=900;
  unproved.enter(root,200,passiveSplit,leftCorner,Runtime::ContainerBoundary::ObservedCanvas,
                 Runtime::FrameKind::Split,0,0,false);
  assert(unproved.top()->blocked&&unproved.top()->barrierReason==TopologyFailure::InteractionScene);
  assert(!unproved.top()->owner&&!unproved.top()->ownShift);
  unproved.leave(root,200);assert(!unproved.depth&&!unproved.broken);
 }
 {Memory live=m;live.words[absent+0x30]=uint32_t(-20);live.words[absent+0x34]=1;
  const auto layout=inspect(live,true);
  assert(layout.valid&&layout.leaves==5);near(layout.group.bounds.left,-272);}
 {Memory invalid=m;invalid.words.erase(absent+0x34);
  const auto layout=inspect(invalid,true);assert(!layout.valid&&layout.evidence.reason==TopologyFailure::PayloadRead);}
 {Memory large=m;large.value(absent+0x24,80);
  const auto layout=inspect(large,true);assert(layout.valid&&layout.leaves==5&&layout.group.bounds.bottom>1.e8f);}
 {Memory nearEdge=m;nearEdge.words[absent+0x30]=0;nearEdge.words[absent+0x34]=40;
  const auto layout=inspect(nearEdge,true);assert(layout.valid&&layout.leaves==5);near(layout.group.bounds.bottom,312);}
 {Memory unknownEffect=m;unknownEffect.words[root+0x5108]=0xdeadbeef;
  const auto layout=inspect(unknownEffect,true);
  assert(layout.valid&&layout.leaves==5&&layout.group.bounds.bottom>1.e8f);near(place(layout),0);}
 std::puts("PASS AP-style corner carrier: contextual offscreen seat footprint exclusion and unchanged native bindings");
}
static void bottomCornerTolerance(){
 // Observed 400x64 parent ending one unit outside the original canvas;
 // the complete branch is deliberately inset from the edge.
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  float parent[5]={side<0?-401.f:1.f,263,400,64,1};
  // Complete bar/text footprint spans [261,406] at the right. It crosses
  // the old 400 boundary, so the parent corner is essential for ownership.
  auto inset=side<0?box(-406,264,-261,298):box(261,264,406,298);
  for(bool passive:{false,true}){
   Runtime r;r.width=size.first;r.height=size.second;
   r.enter(1,100,{},parent,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,passive);
   r.enter(2,200,inset,parent,false);
   const float delta=passive?side*float(Bf2oeHudLayout::EdgeDelta(size.first,size.second)):0;
   near(r.top()->ownShift,delta);assert(r.top()->owner==(delta!=0));
   if(!passive)assert(r.top()->blocked);
   r.leave(2,200);r.leave(1,100);assert(!r.depth&&!r.broken);
  }
 }
 {const float outside[5]={3,263,400,64,1};auto branch=box(261,264,406,298);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},outside,true);r.enter(2,200,branch,outside,false);
  assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);}
 // Real AP-style wide 400x39 decoration, independent of the static icons.
 // Model each as a complete passive branch and reject inherited unsafe barriers.
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  auto decor=side<0?box(-449,261,-49,300):box(49,261,449,300);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},authoredParent,true);
  r.enter(2,200,decor,authoredParent,false);
  const float delta=side*float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));
  near(r.top()->ownShift,delta);assert(r.top()->owner==(delta!=0));
  const auto adjusted=r.top()->adjusted; // descendants inherit one owner
  r.enter(3,300,decor,adjusted,false);assert(!r.top()->ownShift);
  r.leave(3,300);r.leave(2,200);r.leave(1,100);
  Runtime blocked;blocked.width=size.first;blocked.height=size.second;
  blocked.enter(1,100,{},authoredParent,true);TreeLayout unsafe;unsafe.evidence.reason=TopologyFailure::Callback;
  blocked.enter(2,200,unsafe,authoredParent,false);blocked.enter(3,300,decor,authoredParent,false);
  assert(blocked.top()->blocked&&!blocked.top()->owner&&!blocked.top()->ownShift);
 }
 std::puts("PASS bottom corner tolerance: symmetric 401-unit carrier, AP-style decoration, three aspects and interaction/unknown barriers");
}
static void independentSideSplits(){
 // Structural reconstruction of the observed zcf bounds and two two-leaf
 // native Split children. The exact right-leaf coordinates and complete
 // runtime wrapper chain were not captured; these are representative inputs.
 // No asset name participates in the production decision.
 auto make=[](int corner){
  Memory m;const uint32_t baseV=0x94aeb0;
  m.words[baseV+0x54]=Memory::exe+0x42d340;m.words[baseV+0x68]=Memory::exe+0xd2ab0;
  m.transform(0x10000,0x11000,corner>0?401.f:-1.f,563,400,64);m.words[0x10000]=baseV;
  m.split(0x11000,0x11100);m.context(0x11100,Memory::baseContextV,0x11200);
  m.context(0x11200,Memory::effectContextV,0x12000);
  m.split(0x12000,0x12100,0x13000);
  m.transform(0x12100,0x12180,corner>0?-400.f:741.f,-8,37,42,0x12200);m.leaf(0x12180);
  m.transform(0x12200,0x12280,corner>0?-370.f:770.f,25,29,16);m.leaf(0x12280,Memory::textV);
  m.split(0x13000,0x13100);m.transform(0x13100,0x13180,corner>0?321.f:-9.f,90,88,8,0x13200);m.leaf(0x13180,Memory::textV);
  m.transform(0x13200,0x13280,corner>0?335.f:5.f,90,20,8);m.leaf(0x13280,Memory::textV);
  return m;
 };
 using K=Runtime::FrameKind;
 for(int corner:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  Memory m=make(corner);float inner[5]={corner>0?1.f:-401.f,263,400,64,1};
  const auto root=m.inspect(0x10000,authoredParent),mixed=m.inspect(0x11000,inner);
  const auto health=m.inspect(0x12000,inner),other=m.inspect(0x13000,inner);
  assert(root.valid&&root.independentSides&&root.leaves==4&&mixed.valid&&mixed.independentSides);
  assert(health.valid&&!health.independentSides&&other.valid&&!other.independentSides);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,root,authoredParent,false,K::Transform);
  const float delta=float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));
  if(!delta){assert(r.top()->blocked&&!r.top()->sidePartition&&!r.top()->ownShift);}
  else {
   assert(r.top()->sidePartition&&!r.top()->blocked&&!r.top()->owner&&r.top()->areaSide==0);
   r.enter(0x11000,300,mixed,inner,false);assert(r.top()->sidePartition&&!r.top()->blocked&&!r.top()->owner&&r.top()->areaSide==0);
   r.enter(0x12000,400,health,inner,false);assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,-corner*delta);
   assert(r.armRestore(0x9100,floatWord(inner[0]),Runtime::RestoreMode::ArgumentPointer));r.restored();r.leave(0x12000,400);
   // The opposite authored branch exceeds the old canvas. Its independent
   // manual placement remains protected rather than being forced outward.
   r.enter(0x13000,500,other,inner,false);assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);r.leave(0x13000,500);
   r.leave(0x11000,300);
  }
  r.leave(0x10000,200,K::Transform);r.leave(1,100);assert(!r.depth&&!r.broken&&!r.hasBorrowedParent());
  Runtime scene;scene.width=size.first;scene.height=size.second;
  scene.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,K::Split,0,0,false);
  scene.enter(0x10000,200,root,authoredParent,false,K::Transform);assert(scene.top()->blocked&&!scene.top()->sidePartition&&!scene.top()->ownShift);
  Runtime unsafe;unsafe.width=size.first;unsafe.height=size.second;unsafe.enter(1,100,{},authoredParent,true);
  TreeLayout bad;bad.evidence.reason=TopologyFailure::Callback;unsafe.enter(2,200,bad,authoredParent,false);
  unsafe.enter(0x10000,300,root,authoredParent,false,K::Transform);assert(unsafe.top()->blocked&&!unsafe.top()->sidePartition&&!unsafe.top()->ownShift);
  Runtime owned;owned.width=1600;owned.height=900;owned.enter(1,100,{},authoredParent,true);
  owned.enter(2,200,box(350,200,390,240),authoredParent,false);assert(owned.top()->owner);
  owned.enter(0x10000,300,root,authoredParent,false,K::Transform);assert(owned.top()->owner&&!owned.top()->sidePartition&&!owned.top()->ownShift);
 }
 // Both sides in a single native Split are not independent branches.
 {Memory m=make(1);m.words[0x12004]=0;m.words[0x12204]=0x13100;const auto mixed=m.inspect(0x10000,authoredParent);
  assert(mixed.valid&&!mixed.independentSides);Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,mixed,authoredParent,false,K::Transform);assert(r.top()->blocked&&!r.top()->ownShift);}
 // A nested opposite-side Split is still owned by its outer Split, which
 // directly owns the other side; the two are not independently movable.
 {Memory m=make(1);m.words[0x12004]=0;m.words[0x12204]=0x13000;
  const auto mixed=m.inspect(0x10000,authoredParent);assert(mixed.valid&&!mixed.independentSides);}
 // Different depths alone are safe: this additional right Split belongs to
 // the right sibling branch, never to the Split owning the left leaves.
 {Memory m=make(1);m.split(0x13400,0x13100);m.words[0x13008]=0x13400;
  const auto mixed=m.inspect(0x10000,authoredParent);assert(mixed.valid&&mixed.independentSides);}
 // A centred leaf, an unknown callback or an unreadable branch rejects the
 // entire fresh proof; it never peels known children from an unsafe tree.
 {Memory m=make(1);m.transform(0x13100,0x13180,-1,90,88,8);assert(m.inspect(0x10000,authoredParent).valid&&!m.inspect(0x10000,authoredParent).independentSides);}
 {Memory m=make(1);m.words[Memory::pictureV+0x68]=Memory::exe+0x399999;const auto x=m.inspect(0x10000,authoredParent);assert(!x.valid&&!x.independentSides);}
 {Memory m=make(1);m.words.erase(0x13008);const auto x=m.inspect(0x10000,authoredParent);assert(!x.valid&&!x.independentSides);}
 // A different native Split vtable may share the exact Draw and empty
 // callback contract. It must work symmetrically without a class whitelist.
 // An unreadable or non-empty callback can draw outside the child tree and
 // is never authorized to partition, even for the standard Split vtable.
 for(int corner:{-1,1}){
  const uint32_t derived=0x94df58;
  Memory m=make(corner);m.words[0x12000]=derived;m.words[derived+0x54]=Memory::exe+0x4358f0;m.words[derived+0x68]=Memory::exe+0xd2ab0;
  hudfirstblock::SideProof proof;const auto admitted=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(admitted.valid&&admitted.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::None);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,admitted,authoredParent,false,K::Transform);assert(r.top()->sidePartition&&!r.top()->blocked);
  m.words.erase(derived+0x68);const auto missing=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(missing.valid&&!missing.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::SplitCallbackUnreadable&&proof.vptr==derived&&!proof.splitCallbackReadable);
  m.words[derived+0x68]=Memory::exe+0x123456;const auto painted=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(painted.valid&&!painted.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::SplitCallbackNotEmpty&&proof.vptr==derived&&proof.splitCallbackReadable&&proof.splitCallback==Memory::exe+0x123456);
  m=make(corner);m.words[0x12000]=derived;m.words[derived+0x54]=Memory::exe+0x4358f0;m.words[derived+0x68]=Memory::exe+0xd2ab0;
  m.transform(0x12100,0x12180,corner>0?-120.f:480.f,-8,37,42,0x12200);
  const auto crossing=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(crossing.valid&&!crossing.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::Crossing&&proof.splitNode==0x12000&&proof.splitVptr==derived);
  m=make(corner);m.words[Memory::splitV+0x68]=Memory::exe+0x123456;
  const auto standardPainted=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(standardPainted.valid&&!standardPainted.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::SplitCallbackNotEmpty);
 }
 // An empty derived dispatcher preceding independent side siblings is still
 // a real native call. The first R55 rejection used this derived vtable;
 // this sibling/empty shape exercises the contract, not a complete replay of
 // the unavailable live tree. Its callback must be empty even with no child.
 {Memory m=make(1);const uint32_t derived=0x94df58,empty=0x10f00;
  m.split(empty,0,0x11000);m.words[empty]=derived;m.words[derived+0x54]=Memory::exe+0x4358f0;m.words[derived+0x68]=Memory::exe+0xd2ab0;
  m.words[0x10008]=empty;hudfirstblock::SideProof proof;
  const auto root=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  const float inner[5]={1,263,400,64,1};const auto mixed=m.inspect(0x11000,inner),left=m.inspect(0x12000,inner);
  assert(root.valid&&root.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::None&&mixed.independentSides);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,root,authoredParent,false,K::Transform);assert(r.top()->sidePartition&&!r.top()->blocked);
  r.enter(0x11000,300,mixed,inner,false);assert(r.top()->sidePartition&&!r.top()->blocked);
  r.enter(0x12000,400,left,inner,false);assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,-400.f/3.f);
  m.words[derived+0x68]=Memory::exe+0x123456;
  const auto painted=inspectLayout(0x10000,Memory::exe,authoredParent,m,nullptr,false,0,&proof);
  assert(painted.valid&&!painted.independentSides&&proof.firstFailure==hudfirstblock::SideFailure::SplitCallbackNotEmpty&&proof.node==empty);
 }
 // A complete independently split subtree can still be intentionally manual.
 // Even an overscan shape that elsewhere has its own legacy route must not be
 // peeled out of this newly opened partition and moved a second time.
 {Memory m=make(1);m.transform(0x12100,0x12180,-450,-8,210,42,0x12200);
  const float inner[5]={1,263,400,64,1};const auto root=m.inspect(0x10000,authoredParent);
  const auto mixed=m.inspect(0x11000,inner),manual=m.inspect(0x12000,inner);
  assert(root.valid&&root.independentSides&&mixed.independentSides&&overscanComponentSide(manual.group)==-1);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,root,authoredParent,false,K::Transform);r.enter(0x11000,300,mixed,inner,false);
  r.enter(0x12000,400,manual,inner,false);assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);}
 // The rotation envelope, not only an unrotated rectangle, must stay away
 // from centre. A tall left Picture can sweep across the centre when rotated.
 {Memory m=make(1);m.transform(0x12100,0x12180,-400,-8,37,600,0x12200);const auto x=m.inspect(0x10000,authoredParent);assert(x.valid&&!x.independentSides);}
 // An explicit absolute-centre Picture is already rejected by the ordinary
 // topology reader and cannot authorize a mixed partition.
 {Memory m=make(1);m.words[0x12180+12]=1;const auto x=m.inspect(0x10000,authoredParent);assert(!x.valid&&!x.independentSides);}
 std::puts("PASS independent native side Splits: ZCF-shaped current tree, mirrors/aspects, barriers, manual opposite branch and rotation envelope");
}
static void independentSideMapCompanion(){
 // Fresh typed mini proof is independent of the mixed passive parent. The
 // complete companion may legitimately overhang the original 800 canvas.
 using namespace mapcompanioncases;using K=Runtime::FrameKind;
 constexpr uint32_t manager=0x18000,root=0x30000,right=0x31000,rightBox=0x32000,rightPic=0x32100,left=0x33000,leftBox=0x34000,leftPic=0x34100;
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{1600,900},{2520,1080}}){
  mapcompanioncases::Memory m;m.data[exe+0x610890]=manager;m.data[manager]=exe+0x526130;m.data[manager+0xf8]=mapNode;
  m.mini(side>0?197.f:-394.f,-285,197,197);
  m.split(root,right);m.split(right,rightBox,left);m.split(left,leftBox);
  m.box(rightBox,rightPic,side>0?596.f:-6.f,0,210,230);
  m.box(leftBox,leftPic,side>0?0.f:770.f,500,30,30);
  const auto all=inspectLayout(root,exe,parent,m),comp=inspectLayout(right,exe,parent,m),other=inspectLayout(left,exe,parent,m);
  assert(all.valid&&all.independentSides&&comp.valid&&other.valid);
  float offset=99;const int fresh=nativeMiniMapCompanionSide(comp,parent,exe,m,&offset);assert(fresh==side&&offset==0);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},parent,true);
  r.enter(root,200,all,parent,false);assert(r.top()->sidePartition&&!r.top()->blocked);
  r.enter(right,300,comp,parent,Runtime::ContainerBoundary::None,K::Split,0,0,true,fresh,0,offset);
  const float delta=float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));
  assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,side*delta);r.leave(right,300);
  r.enter(left,400,other,parent,false);assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,-side*delta);r.leave(left,400);
  r.leave(root,200);r.leave(1,100);assert(!r.depth&&!r.broken);
  // A target changing during the fresh helper read gives no companion right;
  // the original manual overhang barrier then blocks the branch.
  m.targetReads=0;m.changeAt=2;const int stale=nativeMiniMapCompanionSide(comp,parent,exe,m);assert(!stale);
  Runtime reject;reject.width=size.first;reject.height=size.second;reject.enter(1,100,{},parent,true);
  reject.enter(root,200,all,parent,false);reject.enter(right,300,comp,parent,Runtime::ContainerBoundary::None,K::Split,0,0,true,stale);
  assert(reject.top()->blocked&&!reject.top()->owner&&!reject.top()->ownShift);
 }
 std::puts("PASS mixed side partition: fresh typed mini companion and changing target, mirrored wide viewports");
}
static void cornerTransformOutput(){
 // Replays the observed base Transform -> Split -> two drawable Transforms.
 // The incoming canvas is full-screen but the root produces the 400x64
 // corner carrier. Include the text past x=400 so the old manual/overscan
 // barrier fires unless the complete root itself owns the corner translation.
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  Memory m;const uint32_t baseV=0x94aeb0;
  m.words[baseV+0x54]=Memory::exe+0x42d340;m.words[baseV+0x68]=Memory::exe+0xd2ab0;
  m.transform(0x10000,0x11000,side>0?401.f:-1.f,563,400,64);m.words[0x10000]=baseV;
  m.split(0x11000,0x12000);
  m.transform(0x12000,0x12100,side>0?261.f:60.f,1,79,5,0x13000);m.leaf(0x12100,Memory::barV);
  m.transform(0x13000,0x13100,side>0?376.f:-6.f,8,30,16);m.leaf(0x13100,Memory::textV);
  const auto layout=m.inspect(0x10000,authoredParent);
  assert(layout.valid&&layout.leaves==2&&layout.rootCornerSide==side);
  near(layout.group.bounds.left,side>0?262.f:-407.f);near(layout.group.bounds.right,side>0?407.f:-262.f);
  assert(choose(layout.group,1600,900).reason==Reason::ManualOrOverscan);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,layout,authoredParent,false,Runtime::FrameKind::Transform);
  const float delta=side*float(Bf2oeHudLayout::EdgeDelta(size.first,size.second));
  near(r.top()->ownShift,delta);assert(r.top()->owner==(delta!=0));
  if(delta){assert(!r.top()->blocked&&r.top()->areaSide==side);
   const float childParent[5]={side>0?1.f:-401.f,263,400,64,1};
   auto child=m.inspect(0x11000,childParent);assert(child.valid);
   r.enter(0x11000,300,child,childParent,false);near(r.shift,delta);assert(!r.top()->ownShift);
   r.leave(0x11000,300);
  }
  r.leave(0x10000,200,Runtime::FrameKind::Transform);r.leave(1,100);assert(!r.depth&&!r.broken);
  Runtime scene;scene.width=size.first;scene.height=size.second;
  scene.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,false);
  scene.enter(0x10000,200,layout,authoredParent,false,Runtime::FrameKind::Transform);assert(scene.top()->blocked&&!scene.top()->ownShift);
  Runtime unsafe;unsafe.width=size.first;unsafe.height=size.second;unsafe.enter(1,100,{},authoredParent,true);
  TreeLayout bad;bad.evidence.reason=TopologyFailure::Callback;unsafe.enter(2,200,bad,authoredParent,false);
  unsafe.enter(0x10000,300,layout,authoredParent,false,Runtime::FrameKind::Transform);assert(unsafe.top()->blocked&&!unsafe.top()->ownShift);
  Runtime manualBarrier;manualBarrier.width=size.first;manualBarrier.height=size.second;manualBarrier.enter(1,100,{},authoredParent,true);
  manualBarrier.enter(2,200,box(-450,200,-420,250),authoredParent,false);
  assert(manualBarrier.top()->blocked&&manualBarrier.top()->barrierReason==TopologyFailure::None);
  manualBarrier.enter(0x10000,300,layout,authoredParent,false,Runtime::FrameKind::Transform);
  assert(manualBarrier.top()->blocked&&!manualBarrier.top()->ownShift);
  Runtime owned;owned.width=1600;owned.height=900;owned.enter(1,100,{},authoredParent,true);
  owned.enter(2,200,box(350,200,390,240),authoredParent,false);assert(owned.top()->owner);
  owned.enter(0x10000,300,layout,authoredParent,false,Runtime::FrameKind::Transform);assert(owned.top()->owner&&!owned.top()->ownShift);
  Memory badCallback=m;badCallback.words[baseV+0x68]=Memory::exe+0x123456;const auto invalid=badCallback.inspect(0x10000,authoredParent);
  assert(!invalid.valid&&invalid.evidence.reason==TopologyFailure::Callback&&!invalid.rootCornerSide);
  Memory notCorner=m;notCorner.value(0x10000+12,side>0?403.f:-3.f);
  const auto manual=notCorner.inspect(0x10000,authoredParent);assert(manual.valid&&!manual.rootCornerSide);
  Runtime preserve;preserve.width=1600;preserve.height=900;preserve.enter(1,100,{},authoredParent,true);
  preserve.enter(0x10000,200,manual,authoredParent,false,Runtime::FrameKind::Transform);assert(preserve.top()->blocked&&!preserve.top()->ownShift);
  Memory across=m;across.value(0x12000+12,side>0?-15.f:385.f);
  const auto crossing=across.inspect(0x10000,authoredParent);assert(crossing.valid&&crossing.rootCornerSide==side&&!authoredSide(crossing.group,0));
  Runtime center;center.width=1600;center.height=900;center.enter(1,100,{},authoredParent,true);
  center.enter(0x10000,200,crossing,authoredParent,false,Runtime::FrameKind::Transform);assert(center.top()->blocked&&!center.top()->ownShift);
 }
 std::puts("PASS base Transform corner output: real split and bar/text tree, mirrors, viewport, scene and overscan barriers");
}
static void outboardCornerTransform(){
 // Complete synthetic native tree with battl333 CON geometry. The observed
 // off-state screenshot supports the parent translation, but is not a live
 // capture of this group's root or shader.
 for(int side:{-1,1})for(const auto& size:{std::pair<float,float>{800,600},{1280,800},{1600,900},{2520,1080}}){
  Memory m;const uint32_t baseV=0x94aeb0;
  m.words[baseV+0x54]=Memory::exe+0x42d340;m.words[baseV+0x68]=Memory::exe+0xd2ab0;
  m.transform(0x10000,0x11000,side>0?400.f:0.f,563,400,64);m.words[0x10000]=baseV;
  m.split(0x11000,0x12000);
  m.transform(0x12000,0x12100,side>0?400.f:-105.f,-42,105,66,0x13000);m.leaf(0x12100);
  m.transform(0x13000,0x13100,side>0?371.f:-91.f,-37,120,33);m.leaf(0x13100,Memory::textV);
  const auto layout=m.inspect(0x10000,authoredParent);
  assert(layout.valid&&layout.rootCornerSide==side&&layout.leaves==2);
  near(layout.group.bounds.left,side>0?371.f:-505.f);near(layout.group.bounds.right,side>0?505.f:-371.f);
  Runtime r;r.width=size.first;r.height=size.second;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,layout,authoredParent,false,Runtime::FrameKind::Transform);
  assert(!r.top()->owner&&!r.top()->ownShift);
  if(size.first/size.second>4.f/3.f)assert(r.top()->blocked);
  auto child=box(side>0?380.f:-395.f,220,side>0?395.f:-380.f,245);
  r.enter(0x11000,300,child,authoredParent,false);assert(!r.top()->ownShift);
  r.leave(0x11000,300);r.leave(0x10000,200,Runtime::FrameKind::Transform);r.leave(1,100);
  assert(!r.depth&&!r.broken);
 }
 // Independent Map companion authority must beat the visibility veto, even
 // when the same frame also resembles a newly inferred root corner.
 {
  Memory tree;const uint32_t baseV=0x94aeb0;
  tree.words[baseV+0x54]=Memory::exe+0x42d340;tree.words[baseV+0x68]=Memory::exe+0xd2ab0;
  tree.transform(0x10000,0x11000,401,563,400,64);tree.words[0x10000]=baseV;
  tree.split(0x11000,0x12000);tree.transform(0x12000,0x12100,370,1,134,28);tree.leaf(0x12100);
  const auto layout=tree.inspect(0x10000,authoredParent);
  assert(layout.valid&&layout.rootCornerSide==1);near(layout.group.bounds.left,371);near(layout.group.bounds.right,505);
  mapcompanioncases::Memory map;const uint32_t manager=0x18000;
  map.data[mapcompanioncases::exe+0x610890]=manager;map.data[manager]=mapcompanioncases::exe+0x526130;
  map.data[manager+0xf8]=mapcompanioncases::mapNode;map.mini(350,260,50,20);
  const int companion=nativeMiniMapCompanionSide(layout,authoredParent,Memory::exe,map);
  assert(companion==1);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(0x10000,200,layout,authoredParent,Runtime::ContainerBoundary::None,Runtime::FrameKind::Transform,0,0,true,companion);
  assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,400.f/3.f);
  r.leave(0x10000,200,Runtime::FrameKind::Transform);r.leave(1,100);
  map.mini(350,260,51,20);assert(!nativeMiniMapCompanionSide(layout,authoredParent,Memory::exe,map));
  Runtime rejected;rejected.width=1600;rejected.height=900;rejected.enter(1,100,{},authoredParent,true);
  rejected.enter(0x10000,200,layout,authoredParent,false,Runtime::FrameKind::Transform);
  assert(rejected.top()->blocked&&!rejected.top()->ownShift);
 }
 // An independently supported broad overscan group retains its old move.
 {auto broad=box(371,264,600,292);broad.rootCornerSide=1;
  assert(overscanComponentSide(broad.group)==1);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(2,200,broad,authoredParent,false,Runtime::FrameKind::Transform);
  assert(r.top()->owner&&!r.top()->blocked);near(r.top()->ownShift,400.f/3.f);}
 std::puts("PASS corner Transform visibility veto: real authored geometry, mirrored cases, independent live Map companion and legacy overscan");
}
static void authoredInfantryPanelsKeepTheirPosition(){
 using K=Runtime::FrameKind;
 constexpr uint32_t root=0x10000,split=0x11000,picture=0x13100;
 for(const int side:{-1,1}){
  const bool right=side>0;
  // RECBZ_RUSH asset geometry composed with the observed native carrier.
  // HudRotation puts the entire panel on a custom Y; only X is corrected.
  Memory m;
  m.transform(root,split,right?401.f:-1.f,563,400,64);
  m.split(split,0x12000);
  m.transform(0x12000,0x13000,right?280.f:-93.f,-800.f+(right?-80.f:-55.f),180,60);
  m.transform(0x13000,picture,right?30.f:2.f,right?40.f:22.f,180,right?60.f:40.f,0x14000);
  m.leaf(picture);
  m.transform(0x14000,0x14100,right?45.f:143.f,right?46.f:23.f,35,12);
  m.leaf(0x14100,Memory::textV);
  const auto layout=m.inspect(root,authoredParent);
  assert(layout.valid&&layout.rootCornerSide==side&&layout.leaves==2&&layout.pictureLeaves==1);
  near(layout.pictureBounds.left,right?311.f:-492.f);
  near(layout.pictureBounds.right,right?491.f:-312.f);
  near(layout.pictureBounds.top,right?-577.f:-570.f);
  near(layout.pictureBounds.left,layout.group.bounds.left);
  near(layout.pictureBounds.right,layout.group.bounds.right);
  const float carrier[]={right?1.f:-401.f,263,400,64,1};
  const auto child=m.inspect(split,carrier);
  Runtime r;r.width=1600;r.height=900;
  for(const bool deployment:{false,true,false}){
   r.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,K::Split,0,0,!deployment);
   r.enter(root,200,layout,authoredParent,false,K::Transform);
   assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
   assert(r.top()->authoredCornerVeto==!deployment);
   r.enter(split,300,child,carrier,false);
   assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
   r.leave(split,300);
   r.leave(root,200,K::Transform);
   r.leave(1,100);
  }
  assert(!r.depth&&!r.broken);
 }
 std::puts("PASS authored infantry plates: native Picture bounds, mirrored sides and stable open/close deployment");
}
static void authoredPeripheralTransforms(){
 using K=Runtime::FrameKind;
 struct Geometry {float x,y,w,h,leafX,leafY,leafW,leafH;uint32_t type;};
 // Geometry from the BOH roster in two visibility states, control points,
 // and chat plate. The game shader remaps the negative authored Y values.
 const Geometry panels[]={
  {-415,-610,294,116,-394,-570,269,64,Memory::textV},
  {-415,-610,294,116,-415,-570,290,76,Memory::textV},
  {-530,-300,800,600,-570,-678,220,32,Memory::barV},
  {-530,-300,260,248,-530,-300,260,248,Memory::pictureV},
 };
 constexpr uint32_t root=0x10000,child=0x11000,leaf=0x12000;
 for(const int side:{-1,1}){
  const auto inspect=[&](const Geometry& g,const float* parent){
   const float x=side<0?g.x:-g.x-g.w;
   const float leafX=side<0?g.leafX:-g.leafX-g.leafW;
   Memory m;
   m.transform(root,child,x-parent[0],g.y-parent[1],g.w,g.h);
   m.transform(child,leaf,leafX-x,g.leafY-g.y,g.leafW,g.leafH);
   m.leaf(leaf,g.type);
   return m.inspect(root,parent);
  };
  const float chatParent[]={-400,-300,1280,960,1};
  for(const auto& panel:panels){
   const auto* parent=panel.type==Memory::pictureV?chatParent:authoredParent;
   const auto layout=inspect(panel,parent);
   assert(layout.valid&&layout.leaves==1&&!layout.rootCornerSide);
   Runtime r;r.width=1600;r.height=900;
   for(const bool deployment:{false,true,false}){
    r.enter(1,100,{},authoredParent,Runtime::ContainerBoundary::ObservedCanvas,K::Split,0,0,!deployment);
    r.enter(root,200,layout,parent,false,K::Transform);
    assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
    assert(r.top()->authoredCornerVeto==!deployment);
    r.leave(root,200,K::Transform);
    r.leave(1,100);
   }
   // The same leaves still receive the previous edge correction without
   // an independently authored outboard Transform.
   auto inset=layout;inset.rootTransformBounds={};
   r.enter(1,100,{},authoredParent,true);
   r.enter(root,200,inset,parent,false,K::Transform);
   near(r.top()->ownShift,side*400.f/3.f);
   r.leave(root,200,K::Transform);
   r.leave(1,100);
   assert(!r.depth&&!r.broken);
  }
  // The offset of an ordinary full-width wrapper is insufficient proof
  // for keeping its otherwise visible, entirely in-canvas corner content.
  const auto ordinary=inspect({-415,-300,800,600,-395,192,24,24,Memory::pictureV},authoredParent);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
  r.enter(root,200,ordinary,authoredParent,false,K::Transform);
  assert(r.top()->owner&&!r.top()->authoredCornerVeto);
  near(r.top()->ownShift,side*400.f/3.f);
 }
 std::puts("PASS authored peripheral Transforms: roster, control points, chat, both scenes and ordinary broad wrapper");
}
static void atomicManualGroup(){
 // Exact bf2 CON coordinates: background, weapon line, ammo bar, reserve text,
 // fire-mode icon, then the nested ammo-count background/text Split. A common
 // native translation of (-63,197) closes all five X positions in the supplied
 // 2048x1152 image. This is a SOURCE replay, not a native-memory capture.
 const AuthoredLeaf leaves[]={{301,64,400,39},{321,78,133,6},{325,73,79,8,Memory::barV},
  {449,65,30,16,Memory::textV},{449,90,5,7}};
 const AuthoredLeaf count[]={{412,71,34,10},{414,70,34,10,Memory::textV}};
 const uint32_t root=0xd0000,countRoot=0xe0000;
 const float parent[5]={-63,197,800,600,1};
 Memory m;wrappedGroup(m,root,leaves,5);wrappedGroup(m,countRoot,count,2);m.words[root+0x5004]=countRoot;m.words[countRoot+4]=0;
 const auto whole=m.inspect(root,parent),numbers=m.inspect(countRoot,parent);
 assert(whole.valid&&whole.leaves==7&&!whole.fullCanvas);near(whole.group.bounds.left,238);near(whole.group.bounds.right,638);
 assert(choose(whole.group,2048,1152).reason==Reason::ManualOrOverscan);
 auto line=m.inspect(root+0x2000,parent),bar=m.inspect(root+0x3000,parent),reserve=m.inspect(root+0x4000,parent),mode=m.inspect(root+0x5000,parent);
 assert(choose(line.group,2048,1152).side==1&&!choose(bar.group,2048,1152).side);
 assert(!choose(reserve.group,2048,1152).side&&choose(numbers.group,2048,1152).side==1&&choose(mode.group,2048,1152).side==1);
 auto pixel=[](float x,int side){return 1024+(x+side*400.f/3)*1.92f;};
 near(pixel(bar.group.bounds.left,0),1527.04f);near(pixel(bar.group.bounds.right,0),1678.72f);
 near(pixel(line.group.bounds.left,1),1775.36f);near(pixel(line.group.bounds.right,1),2030.72f);
 near(pixel(numbers.group.bounds.left,1),1950.08f);near(pixel(reserve.group.bounds.left,0),1765.12f);near(pixel(mode.group.bounds.left,1),2021.12f);
 const float viewports[][2]={{800,600},{1600,900},{2520,1080}};
 for(const auto& viewport:viewports){
  Runtime r;r.width=viewport[0];r.height=viewport[1];r.enter(1,100,{},parent,true);
  const float rawDelta=float(Bf2oeHudLayout::EdgeDelta(double(r.width),double(r.height))),delta=rawDelta>0?rawDelta:0;
  r.enter(root,200,whole,parent,false);near(r.top()->ownShift,delta);assert(r.top()->owner==(delta>0));
  float shiftedWhole[5];std::memcpy(shiftedWhole,r.top()->adjusted,20);
  for(unsigned i=0;i<5;++i){const uint32_t node=root+0x1000*(i+1);const auto child=m.inspect(node,parent);
   r.enter(node,300,child,shiftedWhole,false,Runtime::FrameKind::Transform);assert(r.top()->owner==(delta>0));assert(!r.top()->ownShift);near(r.shift,delta);r.leave(node,300,Runtime::FrameKind::Transform);}
  r.enter(countRoot,400,numbers,shiftedWhole,false);assert(r.top()->owner==(delta>0));assert(!r.top()->ownShift);
  const auto digit=m.inspect(countRoot+0x2000,parent);r.enter(countRoot+0x2000,500,digit,shiftedWhole,false,Runtime::FrameKind::Transform);
  assert(r.top()->owner==(delta>0));assert(!r.top()->ownShift);r.leave(countRoot+0x2000,500,Runtime::FrameKind::Transform);r.leave(countRoot,400);
  r.leave(root,200);assert(!r.top()->blocked);
  // Complete broad overscan now owns its actual side without a role name.
  // A normal sibling can still own one
  // delta, and its nested child inherits that owner without a second delta.
  auto normal=box(380,260,396,280);r.enter(2,600,normal,parent,false);
  near(r.top()->ownShift,delta);
  float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);r.enter(3,700,normal,shifted,false,Runtime::FrameKind::Transform);assert(!r.top()->ownShift);near(r.shift,delta);
  r.leave(3,700,Runtime::FrameKind::Transform);r.leave(2,600);r.leave(1,100);assert(!r.depth&&!r.hasBorrowedParent()&&!r.broken);
  // A parent's side-cluster permission cannot override a small authored
  // manual offset. Broad decoration and a small hand-offset stay distinct.
  auto permission=box(-390,0,396,40);permission.right=normal.group;
  Runtime inherited;inherited.width=viewport[0];inherited.height=viewport[1];inherited.enter(1,100,{},parent,true);inherited.enter(2,200,permission,parent,false);
  inherited.enter(root,300,box(385,130,430,170),parent,false);assert(inherited.top()->blocked&&!inherited.top()->owner&&!inherited.top()->ownShift&&!inherited.top()->sidePermissions);
  inherited.leave(root,300);inherited.leave(2,200);inherited.leave(1,100);assert(!inherited.depth&&!inherited.broken);
 }
 std::puts("PASS atomic geometry group: actual bf2 ammo SOURCE replay, five image X positions, no descendant split shifts, small manual overscan preserved, sibling/single-owner across three aspects");
}
static void realContextGroups(){
 // Complete server BlackPanel geometry, including the vehicle-only artwork
 // and its secondary child Split. Hidden branches are not silently omitted.
 const AuthoredLeaf panelLeaves[]={{654,495,140,102},{728,523,66,42},{659,501,69,15,Memory::textV},{654,495,140,102},
  {510,495,140,102},{510,495,140,102},{510,495,140,102},{515,501,130,15,Memory::textV},{533,581,43,14,Memory::textV},
  {776,499,14,21},{689,583,7,7}};
 const AuthoredLeaf secondary[]={{654,495,140,102},{654,495,140,102},{654,495,140,102},{659,501,130,15,Memory::textV},{677,581,43,14,Memory::textV}};
 Memory panel;wrappedGroup(panel,0x20000,panelLeaves,11);wrappedGroup(panel,0x30000,secondary,5);
 panel.words[0x2b004]=0x30000;panel.words[0x30004]=0;
 const float parent[5]={-400,-300,800,600,1};float saved[5];std::memcpy(saved,parent,20);
 auto p=panel.inspect(0x20000,parent);assert(p.valid&&p.leaves==16&&choose(p.group,1600,900).side==1);
 near(p.group.bounds.left,110);near(p.group.bounds.right,394);near(p.group.bounds.bottom,297);assert(!std::memcmp(parent,saved,20));
 // A callback-empty context produces no geometry or shift on its own. Root
 // sibling stays excluded; wrapper +8 can be absent as well as poisoned.
 Memory empty;wrappedGroup(empty,0x40000,nullptr,0);empty.words.erase(0x40108);empty.words.erase(0x40208);
 auto e=empty.inspect(0x40000,parent);assert(e.valid&&!e.leaves&&!choose(e.group,1600,900).side);assert(!std::memcmp(parent,saved,20));
 for(auto v:{Memory::contextV,Memory::baseContextV,Memory::effectContextV}){
  panel.words[v+0x68]=Memory::exe+0x399999;assert(panel.inspect(0x20000,parent).evidence.reason==TopologyFailure::Callback);
  panel.words[v+0x68]=Memory::exe+0xd2ab0;
 }
 // Server MinSizeAlpha frame and live rotating compass, through both real
 // context methods. The external angle binding is deliberately unreadable.
 const AuthoredLeaf frame[]={{15,414,120,184},{15,460,120,120}};Memory alpha;wrappedGroup(alpha,0x50000,frame,2);alpha.words[0x5231c]=0xbeef0000;
 auto a=alpha.inspect(0x50000,parent);assert(a.valid&&a.leaves==2&&choose(a.group,1600,900).side==-1);near(a.group.bounds.left,-385);near(a.group.bounds.right,-265);
 // Server MinSizeMap -> TeamFlags and CPInformationItems: all eight authored
 // leaves, including the six overlapping CP bars and both nested Splits.
 const AuthoredLeaf flags[]={{24,429,18,12},{109,429,18,12}};
 const AuthoredLeaf bars[]={{19,402,108,31,Memory::barV},{19,402,108,31,Memory::barV},{19,402,108,31,Memory::barV},
  {19,402,108,31,Memory::barV},{19,402,108,31,Memory::barV},{19,402,108,31,Memory::barV}};
 Memory mini;wrappedGroup(mini,0x60000,nullptr,0);wrappedGroup(mini,0x61000,flags,2);wrappedGroup(mini,0x65000,bars,6);
 mini.words[0x60204]=0x61000;mini.words[0x61004]=0x65000;mini.words[0x65004]=0;
 auto m=mini.inspect(0x60000,parent);assert(m.valid&&m.leaves==8&&choose(m.group,1600,900).side==-1);near(m.group.bounds.left,-381);near(m.group.bounds.right,-273);
 // Client TicketInfo is a complete left group. Preserve server's extra
 // TimeItems branch below: a central clock makes that authored group mixed.
 const AuthoredLeaf tickets[]={{35,412,50,16,Memory::textV},{124,412,50,16,Memory::textV}};
 Memory ticket;wrappedGroup(ticket,0x80000,tickets,2);auto t=ticket.inspect(0x80000,parent);
 assert(t.valid&&t.leaves==2&&choose(t.group,1600,900).side==-1);near(t.group.bounds.left,-365);near(t.group.bounds.right,-226);
 const AuthoredLeaf serverTickets[]={{25,442,18,12,Memory::textV},{109,442,18,12,Memory::textV}};
 const AuthoredLeaf clock[]={{365,8,70,10,Memory::textV}};
 Memory mixed;wrappedGroup(mixed,0x90000,serverTickets,2);wrappedGroup(mixed,0x94000,clock,1);mixed.words[0x92004]=0x94000;mixed.words[0x94004]=0;
 auto s=mixed.inspect(0x90000,parent);assert(s.valid&&s.leaves==3&&!choose(s.group,1600,900).side);near(s.group.bounds.top,-292);near(s.group.bounds.right,35);
 std::puts("PASS native context chains: complete BlackPanel, MinSizeAlpha, MinSizeMap, client TicketInfo; mixed server clock preserved; unknown callback/root sibling/context+8 barriers");
}
static void unifiedOwnerStack(){
 using Kind=Runtime::FrameKind;using Restore=Runtime::RestoreMode;
 const AuthoredLeaf tickets[]={{25,442,18,12,Memory::textV},{109,442,18,12,Memory::textV}};
 const AuthoredLeaf time[]={{365,8,70,10,Memory::textV}};
 Memory live;wrappedGroup(live,0x90000,tickets,2);wrappedGroup(live,0x94000,time,1);live.words[0x92004]=0x94000;live.words[0x94004]=0;
 const auto visible=live.inspect(0x90000,authoredParent);
 assert(visible.valid&&!choose(visible.group,1600,900).side&&chooseSideCluster(visible,-1,1600,900).side==-1);
 Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);
 r.enter(0x90000,200,visible,authoredParent,false);assert(!r.top()->owner&&(r.top()->sidePermissions&Runtime::AllowLeft));
 for(uint32_t node:{0x91000u,0x92000u}){
  // Transform inspection starts from its original incoming parent. Its own
  // native local rect is already composed at EBP-14 and gets one X delta.
  const auto child=live.inspect(node,authoredParent);const float originalX=node==0x91000?-375.f:-291.f;
  near(child.group.bounds.left,originalX);if(node==0x92000)assert(!choose(child.group,1600,900).side);
  r.enter(node,node+100,child,authoredParent,false,Kind::Transform);
  assert(r.top()->kind==Kind::Transform&&r.top()->owner);near(r.top()->ownShift,-400.f/3);
  assert(!r.armRestore(node+80,floatWord(originalX),Restore::ArgumentPointer));
  assert(r.armRestore(node+80,floatWord(originalX),Restore::ComposedX));
  float localX=originalX+r.top()->ownShift;near(localX,originalX-400.f/3);
  const float localParent[5]={localX,142,18,12,1};r.enter(node+1,node+101,{},localParent,false);
  assert(r.top()->owner&&!r.top()->ownShift&&r.hasBorrowedParent()&&r.argument==node+80);
  r.enter(node+2,node+102,{},localParent,false,Kind::Transform);assert(!r.top()->ownShift);
  r.leave(node+2,node+102,Kind::Transform);r.leave(node+1,node+101);
  std::memcpy(&localX,&r.top()->savedWord,4);near(localX,originalX);assert(r.top()->restoreMode==Restore::ComposedX);
  r.restored();r.leave(node,node+100,Kind::Transform);assert(!r.hasBorrowedParent()&&!r.top()->owner&&r.shift==0);
 }
 const auto clock=live.inspect(0x94000,authoredParent);r.enter(0x94000,300,clock,authoredParent,false);
 const auto hour=live.inspect(0x95000,authoredParent);r.enter(0x95000,400,hour,authoredParent,false,Kind::Transform);
 assert(!r.top()->owner&&!r.top()->ownShift);r.leave(0x95000,400,Kind::Transform);r.leave(0x94000,300);r.leave(0x90000,200);r.leave(1,100);assert(!r.depth&&!r.broken);
 // TimeItems hidden by the canonical show wrapper: the complete parent now
 // owns both tickets; their Transform entries inherit, never add another shift.
 live.words[0x94204]=0xb0000;live.words[0xb0000]=0x9386c8;live.words[0x93871c]=Memory::exe+0x435df0;live.words[0xb0004]=0x95000;live.words[0xb0008]=0xdeadbeef;live.value(0xb0014,0);
 const auto hidden=live.inspect(0x90000,authoredParent);assert(hidden.valid&&hidden.leaves==2&&choose(hidden.group,1600,900).side==-1);
 r.enter(1,100,{},authoredParent,true);r.enter(0x90000,200,hidden,authoredParent,false);near(r.top()->ownShift,-400.f/3);
 assert(r.armRestore(0x7000,0x7100,Restore::ArgumentPointer));const float moved[5]={-400-400.f/3,-300,800,600,1};
 r.enter(0x92000,300,{},moved,false,Kind::Transform);assert(r.top()->owner&&!r.top()->ownShift&&r.hasBorrowedParent());
 r.leave(0x92000,300,Kind::Transform);r.restored();r.leave(0x90000,200);r.leave(1,100);assert(!r.depth&&!r.broken);
 // A restore failure retains both the native target word and the stop guard.
 Runtime unwind;unwind.width=1600;unwind.height=900;unwind.enter(1,100,{},authoredParent,true);unwind.enter(2,200,hidden,authoredParent,false,Kind::Transform);
 assert(unwind.armRestore(0x8000,floatWord(-375),Restore::ComposedX));unwind.leave(2,200,Kind::Transform);
 assert(unwind.broken&&unwind.depth==2&&unwind.hasBorrowedParent()&&unwind.top()->savedWord==floatWord(-375));
 unwind.restored();unwind.leave(2,200,Kind::Transform);unwind.leave(1,100);assert(!unwind.depth&&!unwind.hasBorrowedParent());
 // Kind matching prevents a shared native exit address from popping another
 // class's frame; a no-child exit which never entered remains harmless.
 Runtime kinds;kinds.enter(1,100,{},authoredParent,true);kinds.enter(2,200,{},authoredParent,false,Kind::Transform);kinds.leave(3,300,Kind::Map);assert(kinds.depth==2&&!kinds.broken);kinds.leave(2,200);assert(kinds.broken&&kinds.depth==2);
 // Typed Map may cross ONLY an accumulated Map barrier and uses the same
 // composed-X restore contract. Non-mini / unknown / fullcanvas stays put.
 TreeLayout mapBarrier;mapBarrier.evidence.reason=TopologyFailure::Map;
 for(auto why:{TopologyFailure::Disabled,TopologyFailure::Screen,TopologyFailure::Callback}){
  Runtime unavailable;unavailable.width=1600;unavailable.height=900;TreeLayout invalidMap;invalidMap.evidence.reason=why;
  unavailable.enter(1,100,{},authoredParent,true);unavailable.enter(2,200,invalidMap,authoredParent,false,Kind::Map,-1);
  assert(!unavailable.top()->owner&&unavailable.top()->barrierReason==why);
  unavailable.enter(3,300,{},authoredParent,false,Kind::Map,-1);assert(!unavailable.top()->owner);
 }
 Runtime maps;maps.width=1600;maps.height=900;maps.enter(1,100,{},authoredParent,true);maps.enter(2,200,mapBarrier,authoredParent,false);
 assert(maps.top()->blocked&&maps.top()->barrierReason==TopologyFailure::Map);
 maps.enter(3,300,{},authoredParent,false,Kind::Map,-1);near(maps.top()->ownShift,-400.f/3);assert(maps.top()->owner);
 assert(maps.armRestore(0x9000,floatWord(-395),Restore::ComposedX));maps.enter(4,400,{},moved,false);assert(maps.top()->owner&&!maps.top()->ownShift&&maps.hasBorrowedParent());maps.leave(4,400);maps.restored();maps.leave(3,300,Kind::Map);
 maps.enter(5,500,{},authoredParent,false,Kind::Map,0);assert(!maps.top()->owner&&!maps.top()->ownShift);maps.leave(5,500,Kind::Map);maps.leave(2,200);maps.leave(1,100);assert(!maps.depth&&!maps.broken);
 for(unsigned bad=0;bad<3;++bad){Runtime denied;denied.width=1600;denied.height=900;TreeLayout barrier=visible;if(bad==0){barrier.valid=false;barrier.evidence.reason=TopologyFailure::Callback;}else if(bad==1)barrier.fullCanvas=true;else{barrier=mapBarrier;barrier.fullCanvas=true;}
  denied.enter(1,100,{},authoredParent,true);denied.enter(2,200,barrier,authoredParent,false);denied.enter(3,300,{},authoredParent,false,Kind::Map,1);assert(!denied.top()->owner&&!denied.top()->ownShift);}
 for(int side:{-1,1}){Runtime handed;handed.width=1600;handed.height=900;handed.enter(1,100,{},authoredParent,true);handed.enter(2,200,mapBarrier,authoredParent,false);handed.enter(3,300,{},authoredParent,false,Kind::Map,side);near(handed.top()->ownShift,side*400.f/3);}
 Runtime escalated;escalated.width=1600;escalated.height=900;TreeLayout unknown;unknown.evidence.reason=TopologyFailure::UnknownDraw;
 escalated.enter(1,100,{},authoredParent,true);escalated.enter(2,200,mapBarrier,authoredParent,false);escalated.enter(3,300,unknown,authoredParent,false);assert(escalated.top()->barrierReason==TopologyFailure::UnknownDraw);escalated.enter(4,400,{},authoredParent,false,Kind::Map,-1);assert(!escalated.top()->owner);
 // Actual receipt6 ancestry: MapSplit -> named 0,0,800,600 Transform -> Map.
 // The bridge must inspect this carrier even under an existing Map barrier.
 Memory carrier;carrier.split(0xc0000,0xc1000);carrier.transform(0xc1000,0xc2000,0,0,800,600);
 carrier.words[0xc2000]=Memory::exe+0x530188;carrier.words[0xc2004]=0;carrier.words[Memory::exe+0x530188+0x54]=Memory::exe+0x42d340;carrier.words[Memory::exe+0x530188+0x68]=Memory::exe+0x384a80;
 const auto mapRoot=carrier.inspect(0xc0000,authoredParent),mapCarrier=carrier.inspect(0xc1000,authoredParent);
 assert(mapRoot.evidence.reason==TopologyFailure::Map&&mapCarrier.evidence.reason==TopologyFailure::Map);
 Runtime chain;chain.width=1600;chain.height=900;chain.enter(1,100,{},authoredParent,true);chain.enter(0xc0000,200,mapRoot,authoredParent,false);
 chain.enter(0xc1000,300,mapCarrier,authoredParent,false,Kind::Transform);assert(chain.top()->barrierReason==TopologyFailure::Map&&!chain.top()->owner);
 chain.enter(0xc2000,400,{},authoredParent,false,Kind::Map,-1);near(chain.top()->ownShift,-400.f/3);assert(chain.armRestore(0x9100,floatWord(-395),Restore::ComposedX));
 // Owned Map descendants may be deliberately uninspected or stop-disabled.
 // Their stronger blocked reason cannot revoke the inherited owner or add X.
 chain.enter(0xc3000,500,{},moved,false);assert(chain.top()->owner&&!chain.top()->ownShift&&chain.top()->barrierReason==TopologyFailure::None);
 TreeLayout disabled;disabled.evidence.reason=TopologyFailure::Disabled;chain.enter(0xc4000,600,disabled,moved,false,Kind::Transform);assert(chain.top()->owner&&!chain.top()->ownShift&&chain.hasBorrowedParent());near(chain.shift,-400.f/3);
 chain.leave(0xc4000,600,Kind::Transform);chain.leave(0xc3000,500);assert(chain.top()->savedWord==floatWord(-395));chain.restored();chain.leave(0xc2000,400,Kind::Map);chain.leave(0xc1000,300,Kind::Transform);chain.leave(0xc0000,200);chain.leave(1,100);assert(!chain.depth&&!chain.hasBorrowedParent()&&!chain.broken);
 // If the same carrier now has an unknown callback, a fresh bridge inspection
 // strengthens the previously observed Map reason and refuses special Map.
 carrier.words[Memory::transformV+0x68]=Memory::exe+0x399999;const auto badCarrier=carrier.inspect(0xc1000,authoredParent);assert(badCarrier.evidence.reason==TopologyFailure::Callback);
 Runtime unsafe;unsafe.width=1600;unsafe.height=900;unsafe.enter(1,100,{},authoredParent,true);unsafe.enter(0xc0000,200,mapRoot,authoredParent,false);unsafe.enter(0xc1000,300,badCarrier,authoredParent,false,Kind::Transform);assert(unsafe.top()->barrierReason==TopologyFailure::Callback);unsafe.enter(0xc2000,400,{},authoredParent,false,Kind::Map,-1);assert(!unsafe.top()->owner&&!unsafe.top()->ownShift);
 Runtime owned;owned.width=1600;owned.height=900;owned.enter(1,100,{},authoredParent,true);owned.enter(2,200,hidden,authoredParent,false);owned.enter(3,300,{},moved,false,Kind::Map,-1);assert(owned.top()->owner&&!owned.top()->ownShift);near(owned.shift,-400.f/3);
 Runtime writeFault;writeFault.width=1600;writeFault.height=900;writeFault.enter(1,100,{},authoredParent,true);writeFault.enter(2,200,mapBarrier,authoredParent,false);writeFault.enter(3,300,{},authoredParent,false,Kind::Map,-1);writeFault.cancelShift();writeFault.enter(4,400,{},authoredParent,false,Kind::Map,-1);assert(!writeFault.top()->owner);
 std::puts("PASS unified Split/Transform/Map owner stack: visible/hidden server clock, left ticket cluster permission, inset child reuse, no double composition, exact restore words, stop/unwind, Map-only barrier");
}
int main(){
 pictureClusterAdmission();
 independentSideSplits();
 independentSideMapCompanion();
 std::setvbuf(stdout,nullptr,_IONBF,0);
 typedButtonDoesNotPoisonSeparateMapBranch();
 mapcompanioncases::run();
 occupiedVehicleGroup();offscreenOccupiedCornerCarrier();
 bottomCornerTolerance();
 cornerTransformOutput();
 miniMapAuthoredAdmission();
 outboardCornerTransform();
 authoredInfantryPanelsKeepTheirPosition();
 authoredPeripheralTransforms();
 atomicManualGroup();
 realContextGroups();
 unifiedOwnerStack();
 float rows[4][4]={{.001875f,0,0,0},{0,-1.f/300.f,0,0},{0,0,1,0},{0,0,0,1}};
 assert(centeredRows(rows,1600,900));rows[0][0]*=-1;assert(!centeredRows(rows,1600,900));
 Memory m;m.split(0x1000,0x1100,0xdeadbeef);m.words[0x100c]=0x9000;m.words[0x9000]=0x61676e49;m.words[0x9004]=0x7548656d;m.words[0x9008]=0x64;
 assert(isNativeHudSplit(0x1000,Memory::exe,m));m.words[0x9008]=0x7864;assert(isNativeHudSplit(0x1000,Memory::exe,m));m.words[0x9008]=0x64;
 m.words[0x1000]=0x990000;m.words[0x990054]=Memory::exe+0x4358f0;assert(isNativeHudSplit(0x1000,Memory::exe,m));m.words[0x1000]=Memory::splitV;
 // Escape's actual BlackPanel -> Skin: [654,495,140,102] relative to the
 // centered 800x600 authoredParent. Arbitrary Split depth and empty full-size wrapper.
 m.split(0x1100,0x1200);m.transform(0x1200,0x1300,0,0,800,600);m.split(0x1300,0x1400);m.transform(0x1400,0x1500,654,495,140,102);m.leaf(0x1500);
 auto panel=m.inspect(0x1100,authoredParent);assert(panel.valid&&panel.leaves==1&&!panel.fullCanvas);near(panel.group.bounds.left,254);near(panel.group.bounds.right,394);near(panel.group.bounds.bottom,297);
 assert(choose(panel.group,1600,900).side==1); // first live entry, no vertex history
 // Root sibling is excluded even when unreadable. Transform siblings use the
 // original parent, not the preceding Transform's local width/height.
 m.words[0x1104]=0xdeadbeef;m.words[0x1404]=0x1600;m.transform(0x1600,0x1700,4,490,90,90);m.leaf(0x1700);
 auto both=m.inspect(0x1100,authoredParent);assert(both.valid);near(both.group.bounds.left,-396);near(both.group.bounds.right,394);assert(!choose(both.group,1600,900).side);
 m.words[0x1404]=0;
 // Equivalent leaves accept their exact callback only; their +8 payload is
 // never mistaken for a child. Picture's resource handle +18 is nonzero.
 m.words[0x1508]=0xdeadbeef;
 for(auto v:{Memory::pictureV,Memory::barV,Memory::textV,Memory::baseTextV,Memory::compassV}){m.leaf(0x1500,v);auto leaf=m.inspect(0x1100,authoredParent);assert(leaf.valid);near(leaf.group.bounds.left,254);near(leaf.group.bounds.top,195.f);}
 for(auto v:{Memory::pictureV,Memory::barV}){
  m.leaf(0x1500,v);m.words[0x151c]=0xbeef0000;m.value(0x1524,1);
  auto rotating=m.inspect(0x1100,authoredParent);assert(rotating.valid);near(rotating.group.bounds.left,254);near(rotating.group.bounds.right,394);
  // Layout admission does not follow an angle binding or depend on its value.
  m.words.erase(0x151c);m.words.erase(0x1524);assert(m.inspect(0x1100,authoredParent).valid);
  m.words[0x150c]=1;assert(m.inspect(0x1100,authoredParent).evidence.reason==TopologyFailure::Callback);
 }
 m.leaf(0x1500);
 // Text's conditional one-unit Y adjustment is deliberately not simulated:
 // layout uses authored wrappers and does not invoke its binding callbacks.
 m.leaf(0x1500,Memory::textV,0x1800);m.leaf(0x1800);auto textSibling=m.inspect(0x1100,authoredParent);assert(textSibling.valid);near(textSibling.group.bounds.top,195);near(textSibling.group.bounds.bottom,297);
 m.leaf(0x1500);
 // Alpha/show +4 forwards; +8 remains a value binding and can be unreadable.
 m.words[0x1408]=0x1900;m.words[0x1900]=0x9386c8;m.words[0x93871c]=Memory::exe+0x435df0;m.words[0x1904]=0x1500;m.words[0x1908]=0xdeadbeef;m.value(0x1914,1);
 assert(m.inspect(0x1100,authoredParent).valid);m.words[0x1408]=0x1500;
 // Fullcanvas drawable plus nested corner is a branch barrier, not a reason
 // to discover and move just that corner through a narrower child Split.
 m.transform(0x1400,0x1500,0,0,800,600,0x1600);m.transform(0x1600,0x1700,654,495,140,102);auto full=m.inspect(0x1100,authoredParent);assert(full.valid&&full.fullCanvas);
 m.transform(0x1400,0x1500,654,495,140,102);m.words[0x1404]=0;
 // Unknown interactive callback / Map / faults / cycles reject complete subtree.
 m.words[Memory::pictureV+0x68]=Memory::exe+0x3aaef0;assert(m.inspect(0x1100,authoredParent).evidence.reason==TopologyFailure::Callback);m.words[Memory::pictureV+0x68]=Memory::exe+0x3acab0;
 m.words[0x1500]=Memory::exe+0x530188;m.words[Memory::exe+0x530188+0x54]=Memory::exe+0x42d340;assert(m.inspect(0x1100,authoredParent).evidence.reason==TopologyFailure::Map);m.leaf(0x1500);
 m.words.erase(0x150c);assert(m.inspect(0x1100,authoredParent).evidence.reason==TopologyFailure::PayloadRead);m.leaf(0x1500);
 m.words[0x1504]=0x1100;assert(m.inspect(0x1100,authoredParent).evidence.reason==TopologyFailure::Cycle);m.words[0x1504]=0;
 m.value(0x1414,std::numeric_limits<float>::quiet_NaN());assert(!m.inspect(0x1100,authoredParent).valid);m.value(0x1414,140);
 assert(!inspectLayout(0x1100,Memory::exe,nullptr,m).valid);
 // Real client frame / server flags authored near-side insets. Their geometry
 // needs the same left delta as the minimap, retaining the authored 32/24 inset.
 Memory variants;variants.split(0x3000,0x3100);variants.transform(0x3100,0x3200,32,397,144,171);variants.leaf(0x3200);
 auto clientFrame=variants.inspect(0x3000,authoredParent);assert(clientFrame.valid&&choose(clientFrame.group,1600,900).side==-1);near(clientFrame.group.bounds.left,-368);
 variants.transform(0x3100,0x3200,24,429,18,12,0x3300);variants.transform(0x3300,0x3400,109,429,18,12);variants.leaf(0x3400);
 auto serverFlags=variants.inspect(0x3000,authoredParent);assert(serverFlags.valid&&choose(serverFlags.group,1600,900).side==-1);near(serverFlags.group.bounds.left,-376);near(serverFlags.group.bounds.right,-273);
 // An unknown shared-Draw callback still rejects the complete group.
 variants.words[0x3400]=0x991000;variants.words[0x991054]=Memory::exe+0x42bc60;variants.words[0x991068]=Memory::exe+0x399999;assert(!variants.inspect(0x3000,authoredParent).valid);
 // Escape server MinSizeAlpha: static [15,414,120,184] frame plus Picture
 // compass [15,460,120,120] rotated by live MinimapDelayedMapAngle. The whole
 // group is admitted and anchors left without reading or caching that binding.
 Memory server;server.split(0x4000,0x4100);server.transform(0x4100,0x4200,15,414,120,184,0x4300);server.leaf(0x4200);
 server.transform(0x4300,0x4400,15,460,120,120);server.leaf(0x4400);server.words[0x441c]=0xbeef0000;
 auto serverAlpha=server.inspect(0x4000,authoredParent);assert(serverAlpha.valid&&serverAlpha.leaves==2&&choose(serverAlpha.group,1600,900).side==-1);
 near(serverAlpha.group.bounds.left,-385);near(serverAlpha.group.bounds.right,-265);near(serverAlpha.group.bounds.bottom,298);
 server.words[0x440c]=1;assert(!server.inspect(0x4000,authoredParent).valid);server.words[0x440c]=0;
 // Escape client MinSizeAlpha: static [32,397,144,171] frame and the actual
 // CompassNode wrapper [35,539,138,119]. All leaves are recognized; its authored
 // Y overscan is retained rather than inventing a shorter compass rectangle.
 Memory client;client.split(0x5000,0x5100);client.transform(0x5100,0x5200,32,397,144,171,0x5300);client.leaf(0x5200);
 client.transform(0x5300,0x5400,35,539,138,119);client.leaf(0x5400,Memory::compassV);
 auto clientAlpha=client.inspect(0x5000,authoredParent);assert(clientAlpha.valid&&clientAlpha.leaves==2&&choose(clientAlpha.group,1600,900).side==-1);
 near(clientAlpha.group.bounds.left,-368);near(clientAlpha.group.bounds.right,-224);near(clientAlpha.group.bounds.bottom,358);
 client.words[Memory::compassV+0x68]=Memory::exe+0x399999;assert(!client.inspect(0x5000,authoredParent).valid);
 Memory deep;for(unsigned i=0;i<33;++i)deep.split(0x10000+i*0x100,0x10000+(i+1)*0x100);assert(deep.inspect(0x10000,authoredParent).evidence.reason==TopologyFailure::Limit);
 // Scope, owner inheritance, arbitrary depth and sibling unwinding. The whole
 // outer compact panel moves once; a later sibling makes its own decision.
 Runtime r;r.width=1600;r.height=900;auto center=box(-10,-10,10,10);auto left=box(-396,180,-250,250);
 r.enter(1,100,center,authoredParent,false);r.enter(2,200,panel,authoredParent,false);assert(!r.top()->owner);r.leave(2,200);r.leave(1,100);
 r.enter(1,100,{},authoredParent,false);r.enter(2,200,{},authoredParent,true);r.enter(3,300,center,authoredParent,false);assert(!r.top()->owner&&!r.top()->blocked);
 r.enter(4,400,panel,authoredParent,false);near(r.top()->ownShift,400.f/3);assert(r.top()->owner);float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);
 r.top()->savedParent=0x7000;r.top()->argument=0x7010;r.refresh();assert(r.hasBorrowedParent());
 r.enter(5,500,panel,shifted,false);assert(r.top()->owner&&r.top()->ownShift==0);assert(r.argument==0x7010&&r.hasBorrowedParent());near(r.shift,400.f/3);r.leave(5,500);
 assert(r.top()->argument==0x7010);r.top()->argument=0;r.leave(4,400);assert(!r.top()->owner&&r.shift==0);r.leave(3,300);
 r.enter(6,600,left,authoredParent,false);near(r.top()->ownShift,-400.f/3);r.leave(6,600);r.leave(2,200);r.leave(1,100);assert(!r.depth&&!r.active&&!r.broken);
 // Root's unknown descendants do not veto its independent child branches;
 // unknown/fullcanvas child branches do veto all of their own descendants.
 for(bool coverage:{false,true}){Runtime blocked;blocked.width=1600;blocked.height=900;TreeLayout barrier=full;barrier.partitionable=false;if(!coverage)barrier.valid=false;
  blocked.enter(1,100,{},authoredParent,true);blocked.enter(2,200,barrier,authoredParent,false);blocked.enter(3,300,panel,authoredParent,false);assert(blocked.top()->blocked&&!blocked.top()->owner);blocked.leave(3,300);blocked.leave(2,200);
  blocked.enter(4,400,panel,authoredParent,false);assert(blocked.top()->ownShift>0);blocked.leave(4,400);blocked.leave(1,100);assert(!blocked.broken);}
 Runtime noRestore;noRestore.width=1600;noRestore.height=900;noRestore.enter(1,100,{},authoredParent,true);noRestore.enter(2,200,panel,authoredParent,false);noRestore.top()->argument=123;noRestore.leave(2,200);assert(noRestore.broken);
 Runtime failedWrite;failedWrite.width=1600;failedWrite.height=900;failedWrite.enter(1,100,{},authoredParent,true);failedWrite.enter(2,200,panel,authoredParent,false);failedWrite.cancelShift();assert(!failedWrite.top()->owner&&failedWrite.top()->ownShift==0&&failedWrite.top()->blocked);failedWrite.enter(3,300,panel,authoredParent,false);assert(!failedWrite.top()->owner);
 Runtime limits;for(unsigned i=0;i<Runtime::Capacity+1;++i)limits.enter(i+1,i+100,{},authoredParent,i==0);assert(limits.broken&&limits.depth==Runtime::Capacity);
 Runtime mismatch;mismatch.enter(1,100,{},authoredParent,true);mismatch.enter(2,200,panel,authoredParent,false);mismatch.leave(9,900);assert(!mismatch.broken&&mismatch.depth==2);mismatch.leave(1,100);assert(mismatch.broken);
 for(float w:{800.f,960.f,1066.666667f,1400.f}){Runtime aspect;aspect.width=w;aspect.height=600;aspect.enter(1,100,{},authoredParent,true);aspect.enter(2,200,panel,authoredParent,false);near(aspect.top()->ownShift,(w-800)/2);}
 weaponguitreecases::run();
 std::puts("PASS live authored tree bounds: escape BlackPanel and complete server/client MinSizeAlpha, Picture/Text/Bar/Compass, relative rotation bindings, absolute-center rejection, unknown/interactive/map/fullcanvas barriers, single owner and restore faults");
}
