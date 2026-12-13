#pragma once
#include "../src/map_companion.hpp"
#include <map>
#include <array>
#include <cassert>
#include <cstdio>
#include <limits>
namespace mapcompanioncases {
using namespace hudanchor;
constexpr uint32_t exe=0x400000,domain=0x10000,mapBranch=0x11000,mapNode=0x12000,
 candidate=0x13000,frame=0x14000,picture=0x15000,extra=0x16000,extraPicture=0x17000;
static const float parent[5]={-400,-300,800,600,1};
struct Memory {
 std::map<uint32_t,uint32_t> data;unsigned targetReads=0,changeAt=0,reads=0;
 bool operator()(uint32_t address,uint32_t& value)noexcept {
  ++reads;
  auto i=data.find(address);if(i==data.end())return false;value=i->second;
  if(address==mapNode+0x780&&++targetReads==changeAt){float changed=-413;std::memcpy(&value,&changed,4);}return true;
 }
 void real(uint32_t p,float value){std::memcpy(&data[p],&value,4);}
 void name(uint32_t node,const char* s){const uint32_t p=0x800000+node;data[node+12]=p;char bytes[32]{};std::memcpy(bytes,s,std::strlen(s));
  for(unsigned i=0;i<32;i+=4)std::memcpy(&data[p+i],bytes+i,4);}
 void split(uint32_t n,uint32_t child,uint32_t sibling=0){data[n]=exe+0x5377d0;data[n+4]=sibling;data[n+8]=child;name(n,"Passive");}
 void box(uint32_t n,uint32_t leaf,float x,float y,float w,float h,uint32_t sibling=0){data[n]=exe+0x535ec8;data[n+4]=sibling;data[n+8]=leaf;
  real(n+12,x);real(n+16,y);real(n+20,w);real(n+24,h);data[leaf]=exe+0x535128;data[leaf+4]=0;data[leaf+12]=0;}
 void mini(float x,float y,float w,float h){
  real(mapNode+0x780,x);real(mapNode+0x788,x);real(mapNode+0x784,y);real(mapNode+0x78c,y);
  real(mapNode+0x778,w);real(mapNode+0x798,w);real(mapNode+0x77c,h);real(mapNode+0x79c,h);
 }
 Memory(){
  data[exe+0x5377d0+0x54]=exe+0x4358f0;data[exe+0x5377d0+0x68]=exe+0xd2ab0;data[exe+0x535ec8+0x54]=exe+0x42d340;data[exe+0x535ec8+0x68]=exe+0xd2ab0;
  data[exe+0x535128+0x54]=exe+0x42bc60;data[exe+0x535128+0x68]=exe+0x3acab0;
  data[exe+0x530188+0x54]=exe+0x42d340;data[exe+0x530188+0x68]=exe+0x384a80;
  data[exe+0x530088+0x54]=exe+0x42c240;data[exe+0x530088+0x68]=exe+0xd2ab0;
  split(domain,mapBranch);name(domain,"IngameHud");split(mapBranch,mapNode,candidate);split(candidate,frame);
  // Actual escape server frame; no node name supplies a side or membership.
  box(frame,picture,15,414,120,184);data[mapNode]=exe+0x530188;data[mapNode+4]=0;data[mapNode+0x690]=0;mini(-414,130,160,160);
 }
};
static MapCompanionResult probe(Memory& m,float width=1600,float height=900,const float* domainParent=parent,const float* incoming=parent){
 const auto expected=readMiniMapLayout(mapNode,exe,m);return findMiniMapCompanion(domain,mapBranch,expected,domainParent,incoming,exe,width,height,m);
}
static unsigned nativeHeaderCases(){
 constexpr uint32_t manager=0x18000,root=0x20000,blue=0x21000,red=0x22000,
  friendly=0x23000,enemy=0x24000,openSplit=0x25000,show=0x26000,openPic=0x27000,bars=0x28000;
 unsigned count=0;
 auto setup=[&](Memory& m,int side,float alpha){
  m.data[exe+0x610890]=manager;m.data[manager]=exe+0x526130;m.data[manager+0xf8]=mapNode;
  m.mini(side>0?197.f:-394.f,-300,197,197);
  auto leaf=[&](uint32_t n,float x,float y,float w,float h,uint32_t next,uint32_t type){
   m.box(n,n+0x100,side>0?x:800-x-w,y,w,h,next);m.data[n+0x100]=exe+type;
  };
  m.data[exe+0x5360c0+0x54]=m.data[exe+0x538f70+0x54]=exe+0x42bc60;
  m.data[exe+0x5360c0+0x68]=exe+0x3d39b0;m.data[exe+0x538f70+0x68]=exe+0x3d1450;
  // Actual AP TicketInfo SOURCE: four ordinary leaves, plus the seven-leaf
  // open-map branch while its native show alpha remains positive on fade-out.
  // Names deliberately remain unrelated; only complete geometry supplies proof.
  m.split(root,blue);leaf(blue,574,0,81,15,red,0x535128);leaf(red,738,0,81,15,openSplit,0x535128);
  m.split(openSplit,show,friendly);m.data[show]=exe+0x538000;m.data[exe+0x538000+0x54]=exe+0x435df0;
  m.data[show+4]=openPic;m.real(show+0x14,alpha);
  leaf(openPic,570,0,252,17,bars,0x535128);
  for(unsigned i=0;i<6;++i){const uint32_t n=bars+i*0x200;leaf(n,658,6,78,6,i<5?n+0x200:0,0x538f70);}
  leaf(friendly,612,2,27,10,enemy,0x5360c0);leaf(enemy,756,2,27,10,0,0x5360c0);
 };
 auto rect=[](float l,float t,float r,float b){TreeLayout layout;layout.valid=true;layout.leaves=1;
  layout.group.add(l,t);layout.group.add(r,t);layout.group.add(r,b);layout.group.add(l,b);layout.group.finish(true,true);return layout;};
 for(int side:{-1,1})for(float alpha:{0.f,.5f,1.f}){
  Memory m;setup(m,side,alpha);const auto layout=inspectLayout(root,exe,parent,m);
  assert(layout.valid&&layout.leaves==(alpha>0?11u:4u));
  assert(layout.group.bounds.left==(side>0?(alpha>0?170.f:174.f):(alpha>0?-422.f:-419.f)));
  assert(layout.group.bounds.right==(side>0?(alpha>0?422.f:419.f):(alpha>0?-170.f:-174.f)));
  assert(layout.group.bounds.top==-300&&layout.group.bounds.bottom==(alpha>0?-283.f:-285.f));
  assert(choose(layout.group,1600,900).reason==Reason::ManualOrOverscan);
  MiniMapCompanionObservation observation;float offset=999.f;
  const int admitted=nativeMiniMapCompanionSide(layout,parent,exe,m,&offset,&observation);
  assert(admitted==side&&offset==0.f&&observation.manager==manager&&
   observation.roles==uint32_t(MiniMapCompanionRole::Header)&&observation.mini.side==side&&
   sameMiniMap(observation.mini,readMiniMapLayout(mapNode,exe,m)));++count;
  Runtime runtime;runtime.width=1600;runtime.height=900;runtime.enter(domain,100,{},parent,true);
  runtime.enter(root,200,layout,parent,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,0,0,true,admitted);
  const float delta=side*(400.f/3.f);assert(runtime.top()->owner&&!runtime.top()->blocked&&std::fabs(runtime.top()->ownShift-delta)<.001f);
  assert(std::fabs(runtime.shift*1.5f-side*200.f)<.001f);float shifted[5];std::memcpy(shifted,runtime.top()->adjusted,20);
  runtime.enter(blue,300,{},shifted,false,Runtime::FrameKind::Transform);
  assert(runtime.top()->owner&&!runtime.top()->ownShift&&std::fabs(runtime.shift-delta)<.001f);
  runtime.leave(blue,300,Runtime::FrameKind::Transform);
  runtime.enter(openSplit,400,{},shifted,false);assert(runtime.top()->owner&&!runtime.top()->ownShift);
  runtime.enter(openPic,500,{},shifted,false,Runtime::FrameKind::Transform);
  assert(runtime.top()->owner&&!runtime.top()->ownShift&&std::fabs(runtime.shift-delta)<.001f);
  runtime.leave(openPic,500,Runtime::FrameKind::Transform);runtime.leave(openSplit,400);
  runtime.leave(root,200);runtime.leave(domain,100);assert(!runtime.depth&&!runtime.broken);++count;
 }
 // The visible map composition is one placement contract across its native
 // sibling branches: terrain, frame/compass, ticket group and lower CP strip.
 for(const auto& viewport:{std::pair<float,float>{800,600},{1600,900},{2520,1080}}){
  Memory m;setup(m,1,0);Runtime runtime;runtime.width=viewport.first;runtime.height=viewport.second;
  runtime.enter(domain,100,{},parent,true);
  const auto mini=readMiniMapLayout(mapNode,exe,m);TreeLayout barrier;barrier.evidence.reason=TopologyFailure::Map;
  runtime.enter(mapNode,200,barrier,parent,false,Runtime::FrameKind::Map,mini.side);
  const float common=runtime.shift;runtime.leave(mapNode,200,Runtime::FrameKind::Map);
  const TreeLayout members[]={rect(170,-300,406,-90),inspectLayout(root,exe,parent,m),rect(280,-120,388,-89)};
  for(unsigned i=0;i<3;++i){const auto& member=members[i];const int companion=nativeMiniMapCompanionSide(member,parent,exe,m);
   runtime.enter(root+i*0x1000,300+i,member,parent,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,0,0,true,companion);
   assert(std::fabs(runtime.shift-common)<.001f);
   runtime.leave(root+i*0x1000,300+i);assert(!runtime.shift);
  }
  runtime.leave(domain,100);assert(!runtime.depth&&!runtime.broken);++count;
 }
 auto rejected=[&](Memory& m,const TreeLayout& layout,const float* p=parent){assert(!nativeMiniMapCompanionSide(layout,p,exe,m));++count;};
 const auto header=rect(174,-300,419,-285);
 for(const auto& layout:{rect(174,-300,255,-285),rect(338,-300,419,-285), // single-side labels
  rect(198,-300,419,-285),rect(174,-300,393,-285), // does not cover the full mini width
  rect(174,-299,419,-285),rect(174,-301,419,-285), // exact top alignment required
  rect(174,-300,419,-201.5f),rect(174,-300,419,-300), // bottom touches centre / empty height
  rect(174,-300,295.5f,-285),rect(295.5f,-300,419,-285)}){Memory m;setup(m,1,0);rejected(m,layout);}
 for(unsigned failure=0;failure<15;++failure){Memory m;setup(m,1,0);auto layout=header;float changed[5];std::memcpy(changed,parent,20);
  if(failure==0)m.data[mapNode+0x690]=1; // non-mini
  if(failure==1)m.mini(-498,-296,204,204); // RECBZ manual target remains side0
  if(failure==2)m.changeAt=2; // final fresh target changed
  if(failure==3)m.data[manager+0xf8]=mapNode+4;
  if(failure==4)m.data[manager]=exe+0x526134;
  if(failure==5)m.data.erase(mapNode+0x79c);
  if(failure==6)m.data[mapNode]=exe+0x53018c;
  if(failure==7)m.real(mapNode+0x788,198); // target/reset mismatch
  if(failure==8)layout.valid=false;if(failure==9)layout.fullCanvas=true;if(failure==10)layout.flowLeaves=1;
  if(failure==11)layout.group.closed=false;if(failure==12)layout.group.fault=true;if(failure==13)layout.group.mappingEquivalent=false;
  if(failure==14)changed[0]=-399;
  rejected(m,layout,changed);
 }
 for(uint32_t address:{exe+0x610890,manager,manager+0xf8}){Memory m;setup(m,1,0);unsigned hits=0;
  auto changing=[&](uint32_t p,uint32_t& value)noexcept{if(!m(p,value))return false;if(p==address&&++hits==2)value+=4;return true;};
  MiniMapCompanionObservation observation{manager,readMiniMapLayout(mapNode,exe,m),uint32_t(MiniMapCompanionRole::Header)};
  float offset=99.f;
  assert(!nativeMiniMapCompanionSide(header,parent,exe,changing,&offset,&observation));
  assert(!observation.manager&&!observation.mini.node&&!observation.mini.mask&&!observation.roles&&offset==0.f);++count;
 }
 {Memory m;setup(m,1,0);auto invalid=header;invalid.group.bounds.top=std::numeric_limits<float>::quiet_NaN();rejected(m,invalid);}
 std::printf("PASS native mini header: %u cases, actual AP four/eleven leaves and positive fade, mirrored whole-group +/-200px, child single-owner, top/full-width/centre boundaries and fresh identity rejection\n",count);
 return count;
}
static unsigned nativeCases(){
 constexpr uint32_t manager=0x18000;unsigned count=0;
 auto setup=[=](Memory& m){m.data[exe+0x610890]=manager;m.data[manager]=exe+0x526130;m.data[manager+0xf8]=mapNode;m.mini(197,-285,197,197);};
 auto box=[](float left,float top,float right,float bottom){TreeLayout layout;layout.valid=true;layout.leaves=1;
  layout.group.add(left,top);layout.group.add(right,top);layout.group.add(right,bottom);layout.group.add(left,bottom);layout.group.finish(true,true);return layout;};
 const auto right=box(196,-300,406,-70);
 auto rejected=[&](Memory& m,const TreeLayout& layout,const float* p=parent){assert(!nativeMiniMapCompanionSide(layout,p,exe,m));++count;};
 for(float edge:{406.f,419.f}){Memory m;setup(m);const auto layout=box(196,-300,edge,-70);
  assert(choose(layout.group,1600,900).reason==Reason::ManualOrOverscan);
  MiniMapCompanionObservation observation;
  assert(nativeMiniMapCompanionSide(layout,parent,exe,m,nullptr,&observation)==1&&m.reads<=40);
  assert(observation.manager==manager&&observation.roles==uint32_t(MiniMapCompanionRole::Frame)&&
   sameMiniMap(observation.mini,readMiniMapLayout(mapNode,exe,m)));++count;}
 {Memory m;setup(m);m.mini(-395,107,200,175);assert(nativeMiniMapCompanionSide(box(-406,100,-190,290),parent,exe,m)==-1);++count;}
 {Memory m;setup(m);m.mini(-498,-296,204,204);rejected(m,box(-520,-300,-280,-50));} // RECBZ manual mini keeps side0
 {Memory m;setup(m);m.mini(-414,130,160,160);rejected(m,box(-420,100,-200,300));} // existing escape fallback stays separate
 {Memory m;setup(m);m.data[exe+0x610890]=0;rejected(m,right);}
 {Memory m;setup(m);m.data[manager]=exe+0x526134;rejected(m,right);}
 {Memory m;setup(m);m.data[manager+0xf8]=mapNode+4;rejected(m,right);}
 {Memory m;setup(m);m.data[mapNode]=exe+0x53018c;rejected(m,right);}
 {Memory m;setup(m);m.data[mapNode+0x690]=1;rejected(m,right);} // typed non-mini
 {Memory m;setup(m);m.data.erase(mapNode+0x79c);rejected(m,right);}
 {Memory m;setup(m);m.data.erase(manager+0xf8);rejected(m,right);}
 {Memory m;setup(m);m.changeAt=2;rejected(m,right);} // target changes on final fresh read
 for(unsigned kind=0;kind<6;++kind){Memory m;setup(m);auto layout=right;
  if(kind==0)layout.valid=false;if(kind==1)layout.fullCanvas=true;if(kind==2)layout.flowLeaves=1;
  if(kind==3)layout.group.closed=false;if(kind==4)layout.group.mappingEquivalent=false;if(kind==5)layout.group.fault=true;
  rejected(m,layout);}
 {Memory m;setup(m);rejected(m,box(-406,-300,-196,-70));} // opposite side
 {Memory m;setup(m);rejected(m,box(196,-300,295.5f,-70));} // centre touches right
 {Memory m;setup(m);rejected(m,box(295.5f,-300,419,-70));} // centre touches left
 {Memory m;setup(m);rejected(m,box(196,-186.5f,419,-70));} // centre touches top
 {Memory m;setup(m);rejected(m,box(196,-300,419,-186.5f));} // centre touches bottom
 {Memory m;setup(m);rejected(m,box(-10,-300,419,-70));} // mixed/central full group
 {Memory m;setup(m);float changed[5]={-399,-300,800,600,1};rejected(m,right,changed);}
 {Memory m;setup(m);float changed[5]={-400,-300,799,600,1};rejected(m,right,changed);}
 {Memory m;setup(m);float opaque[5]={-400,-300,800,600,.25f};assert(nativeMiniMapCompanionSide(right,opaque,exe,m)==1);++count;}
 {Memory m;setup(m);assert(!nativeMiniMapCompanionSide(right,nullptr,exe,m));assert(!nativeMiniMapCompanionSide(right,parent,UINT32_MAX,m));count+=2;}
 std::printf("PASS native mini companion side: %u cases, fixed fresh reads, whole group/typed mini/standard parent, AP overhang and manual mini preservation\n",count);
 return count;
}
static unsigned nativeFooterCases(){
 constexpr uint32_t manager=0x18000,root=0x20000,first=0x21000,barType=0x538f70;unsigned count=0;
 auto setup=[&](Memory& m,int side){
  m.data[exe+0x610890]=manager;m.data[manager]=exe+0x526130;m.data[manager+0xf8]=mapNode;
  m.mini(side>0?197.f:-394.f,-300,197,197);m.split(root,first);
  m.data[exe+barType+0x54]=exe+0x42bc60;m.data[exe+barType+0x68]=exe+0x3d1450;
  // Actual AP CPInformationItems: six independently bound Bar payloads,
  // all in one native group at [680,180,108,31]. Its source centre334 differs
  // from the typed mini centre295.5. R20 already translated both by133.3333;
  // this replay must verify their relative centre, not just common edge delta.
  for(unsigned i=0;i<6;++i){const uint32_t n=first+i*0x1000;
   m.box(n,n+0x100,side>0?680.f:12.f,180,108,31,i<5?n+0x1000:0);m.data[n+0x100]=exe+barType;
  }
 };
 for(int side:{-1,1})for(const auto& viewport:{std::pair<float,float>{800,600},{1920,1200},{1600,900},{2520,1080}}){
  Memory m;setup(m,side);const auto layout=inspectLayout(root,exe,parent,m);assert(layout.valid&&layout.leaves==6&&layout.barLeaves==6);
  MiniMapCompanionObservation observation;float offset=999;
  const int companion=nativeMiniMapCompanionSide(layout,parent,exe,m,&offset,&observation);
  assert(companion==side&&offset==side*-38.5f);++count;
  const auto mini=readMiniMapLayout(mapNode,exe,m);
  assert(observation.manager==manager&&observation.roles==uint32_t(MiniMapCompanionRole::Footer)&&
   observation.mini.side==side&&sameMiniMap(observation.mini,mini));
  Runtime runtime;runtime.width=viewport.first;runtime.height=viewport.second;
  runtime.enter(domain,100,{},parent,true);runtime.enter(root,200,layout,parent,Runtime::ContainerBoundary::None,
   Runtime::FrameKind::Split,0,0,true,companion,0,offset);
  const float edge=float(Bf2oeHudLayout::EdgeDelta(viewport.first,viewport.second));
  const float expected=edge>0?side*edge+offset:0;
  assert(std::fabs(runtime.shift-expected)<.001f&&runtime.top()->owner==(edge>0));
  const double sourceCenter=(layout.group.bounds.left+layout.group.bounds.right)*.5;
  const double mapCenter=mini.rect[0]+mini.rect[2]*.5;
  if(edge>0)assert(std::fabs((sourceCenter+runtime.shift)-(mapCenter+side*edge))<.001);
  else assert(runtime.shift==0&&std::fabs(sourceCenter-mapCenter)==38.5); // 4:3 is unchanged
  float shifted[5];std::memcpy(shifted,runtime.top()->adjusted,20);
  runtime.enter(first,300,{},shifted,false,Runtime::FrameKind::Transform);
  assert(!runtime.top()->ownShift&&std::fabs(runtime.shift-expected)<.001f);runtime.leave(first,300,Runtime::FrameKind::Transform);
  runtime.leave(root,200);runtime.leave(domain,100);assert(!runtime.depth&&!runtime.broken);++count;
 }
 auto rejected=[&](Memory& m,TreeLayout layout){float offset=999;assert(!nativeMiniMapCompanionSide(layout,parent,exe,m,&offset)&&offset==0);++count;};
 for(unsigned change=0;change<10;++change){Memory m;setup(m,1);auto layout=inspectLayout(root,exe,parent,m);
  if(change==0)--layout.barLeaves; // pictures/text near the same lower edge retain author position
  if(change==1)layout.group.bounds.top=-103; // only touches lower edge
  if(change==2)layout.group.bounds.bottom=-103;
  if(change==3)layout.group.bounds.top=-180; // broad panel, not a narrow footer
  if(change==4)layout.group.bounds.right=600; // oversize strip
  if(change==5){layout.group.bounds.left=390;layout.group.bounds.right=498;} // only a corner overlaps
  if(change==6)m.mini(-498,-296,204,204); // RECBZ/manual mini
  if(change==7)m.data[mapNode+0x690]=1; // maxi/deployment map
  if(change==8)m.changeAt=2; // no stale offset when target changes
  if(change==9)layout.fullCanvas=true;
  rejected(m,layout);
 }
 std::printf("PASS native mini footer: %u cases, AP six-Bar source replay and relative centre, mirrored one-owner placement, 4:3/16:10/16:9/21:9, ordinary labels/manual/mini-mode/freshness rejection\n",count);
 return count;
}
static unsigned run(){unsigned count=0;
 auto rejected=[&](MapCompanionResult r){assert(!r.side&&!r.companion);++count;};
 for(const auto& viewport:{std::pair<float,float>{800,600},{1600,900},{2048,1152},{2520,1080}}){
  Memory m;const auto expected=readMiniMapLayout(mapNode,exe,m);assert(expected.mask==12&&!expected.side);
  const auto r=findMiniMapCompanion(domain,mapBranch,expected,parent,parent,exe,viewport.first,viewport.second,m);
  assert(r.side==(viewport.first>800?-1:0));if(r.side)assert(r.companion==candidate&&r.failure==CompanionFailure::None);
  assert(r.reads<=MapCompanionLimits::Reads&&r.nodes<=MapCompanionLimits::Nodes&&r.links<=MapCompanionLimits::Links);++count;
  Runtime runtime;runtime.width=viewport.first;runtime.height=viewport.second;runtime.enter(domain,100,{},parent,true);
  TreeLayout barrier;barrier.evidence.reason=TopologyFailure::Map;runtime.enter(mapBranch,200,barrier,parent,false);
  runtime.enter(mapNode,300,{},parent,false,Runtime::FrameKind::Map,r.side);const float mapShift=runtime.shift;
  runtime.leave(mapNode,300,Runtime::FrameKind::Map);runtime.leave(mapBranch,200);
  const auto frameLayout=inspectLayout(candidate,exe,parent,m);runtime.enter(candidate,400,frameLayout,parent,false);
  assert(std::fabs(runtime.shift-mapShift)<.001f);runtime.leave(candidate,400);runtime.leave(domain,100);assert(!runtime.depth&&!runtime.broken);++count;
 }
 {Memory m;m.mini(254,130,160,160);m.box(frame,picture,665,414,120,184);auto r=probe(m);assert(r.side==1&&r.companion==candidate);++count;}
 {Memory m;m.mini(-498,-296,204,204);m.box(frame,picture,-89,-789,162,162);rejected(probe(m));} // actual RECBZ final frame/target
 {Memory m;m.mini(294,-296,204,204);m.box(frame,picture,727,-789,162,162);rejected(probe(m));}
 {Memory m;m.data[candidate+8]=0;rejected(probe(m));}
 {Memory m;m.data[candidate+8]=0;m.data[mapNode+8]=frame;rejected(probe(m));} // Map/GridSplit children never companion
 {Memory m;m.box(frame,picture,25,442,18,12,extra);m.box(extra,extraPicture,109,442,18,12);rejected(probe(m));} // tickets alone do not contain map centre
 {Memory m;m.box(extra,extraPicture,365,8,70,10);m.data[frame+4]=extra;assert(probe(m).side==-1);++count;} // complete passive side cluster
 {Memory m;m.box(extra,extraPicture,850,414,20,20);m.data[frame+4]=extra;rejected(probe(m));} // whole manual group, no peeling
 {Memory m;m.box(extra,extraPicture,0,0,800,600);m.data[frame+4]=extra;rejected(probe(m));}
 {Memory m;m.name(candidate,"Chat");assert(probe(m).side==-1);++count;}
 {Memory m;m.split(extra,frame);m.name(extra,"Chat");m.data[candidate+8]=extra;assert(probe(m).side==-1);++count;}
 {Memory m;m.data[exe+0x535ec8+0x68]=exe+0x1234;rejected(probe(m));}
 {Memory m;m.box(frame,picture,6,414,60,184);rejected(probe(m));} // centre touches right border
 {Memory m;m.box(frame,picture,6,414,60.01f,184);assert(probe(m).side==-1);++count;}
 {Memory m;m.mini(254,130,160,160);m.box(frame,picture,734,414,60,184);rejected(probe(m));} // mirrored centre touches left
 {Memory m;m.box(frame,picture,15,510,120,60);rejected(probe(m));} // centre touches top border
 for(uint32_t flag:{1u,0x100u,0x10000u}){Memory m;m.data[mapNode+0x690]=flag;rejected(probe(m));}
 {Memory m;m.data[mapNode+0x690]=0xff000000;assert(probe(m).side==-1);++count;} // unrelated fourth byte
 for(uint32_t offset:{0x788u,0x78cu,0x798u,0x79cu}){Memory m;m.real(mapNode+offset,42);rejected(probe(m));}
 {Memory m;m.data[mapNode]=exe+0x53018c;rejected(probe(m));}
 {Memory m;m.data[exe+0x530188+0x68]=exe+0x384a84;rejected(probe(m));}
 {Memory m;m.name(domain,"Menu");assert(probe(m).side==-1);++count;} // caller owns current scene; spelling has no authority
 {Memory m;const uint32_t showV=exe+0x538000;
  m.data[domain+8]=extra;m.data[extra]=showV;m.data[extra+4]=mapBranch;m.data[showV+0x54]=exe+0x435df0;
  m.real(extra+0x14,.5f);assert(probe(m).side==-1);++count;
  const auto expected=readMiniMapLayout(mapNode,exe,m);unsigned alphaReads=0;
  auto changed=[&](uint32_t address,uint32_t& value)noexcept {
   if(!m(address,value))return false;
   if(address==extra+0x14&&++alphaReads==2)value=0x3f800000;
   return true;
  };
  assert(findMiniMapCompanion(domain,mapBranch,expected,parent,parent,exe,1600,900,changed).failure==CompanionFailure::Changed);++count;
  m.real(extra+0x14,0);assert(probe(m).failure==CompanionFailure::Identity);++count;
  m.real(extra+0x14,std::numeric_limits<float>::infinity());assert(probe(m).failure==CompanionFailure::Geometry);++count;
  m.data.erase(extra+0x14);assert(probe(m).failure==CompanionFailure::Read);++count;
 }
 {Memory m; // The legacy scan skips a forwarding wrapper without consulting its effect slot.
  m.data[domain+8]=extra;m.data[extra]=exe+0x530088;m.data[extra+4]=mapBranch;
  assert(probe(m).side==-1);++count;
  m.data[extra+8]=0xdeadbeef;assert(probe(m).side==-1);++count;
 }
 {Memory m; // An unrelated unreadable callback is irrelevant to an unknown sibling's layout.
  const uint32_t v=0x700000;m.data[candidate+4]=extra;m.data[extra]=v;m.data[extra+4]=0;m.data[v+0x54]=exe+0x123456;
  assert(probe(m).side==-1);++count;
 }
 {Memory m;m.changeAt=3;rejected(probe(m));} // final mini reread changed
 for(const auto address:{frame+12,domain+8,candidate+4,mapBranch+8}){
  Memory m;const auto expected=readMiniMapLayout(mapNode,exe,m);unsigned hits=0;
  auto changing=[&](uint32_t p,uint32_t& bits)noexcept {
   if(!m(p,bits))return false;
   const unsigned changeAt=address==candidate+4?4u:2u;
   if(p==address&&++hits==changeAt)bits=address==candidate+4?extra:0;
   return true;
  };
  const auto r=findMiniMapCompanion(domain,mapBranch,expected,parent,parent,exe,1600,900,changing);
  assert(r.failure==CompanionFailure::Changed&&!r.side&&!r.companion);++count;
 }
 {Memory m;m.data[candidate+4]=mapBranch;assert(probe(m).failure==CompanionFailure::Cycle);++count;}
 {Memory m;m.data[picture+4]=frame;assert(probe(m).failure==CompanionFailure::Cycle);++count;}
 {Memory m;m.data[candidate+4]=extra;m.split(extra,0xdeadbeef);assert(probe(m).failure==CompanionFailure::Read);++count;} // fault after good candidate
 {Memory m;m.data[candidate+4]=0x200000;
  for(unsigned i=0;i<MapCompanionLimits::Links;++i){const uint32_t n=0x200000+i*0x20;m.data[n]=exe+0x530088;m.data[n+4]=i+1<MapCompanionLimits::Links?n+0x20:0;}
  assert(probe(m).failure==CompanionFailure::Limit);++count;
 }
 {Memory m;m.data[candidate+4]=0x200000;
  for(unsigned b=0;b<6;++b){const uint32_t n=0x200000+b*0x20000;m.split(n,n+0x100,b<5?n+0x20000:0);
   for(unsigned i=0;i<100;++i)m.box(n+0x100+i*0x100,n+0x140+i*0x100,200,200,1,1,i<99?n+0x200+i*0x100:0);}
  assert(probe(m).failure==CompanionFailure::Limit);++count;
 }
 {Memory m;CompanionRead<Memory> read{m};read.reads=MapCompanionLimits::Reads;uint32_t word=0;assert(!read(domain,word)&&read.limited);++count;}
 {Memory m;float translated[5]={-399,-300,800,600,1};rejected(probe(m,1600,900,parent,translated));rejected(probe(m,1600,900,translated,translated));}
 {Memory m;float resized[5]={-400,-300,799,600,1};rejected(probe(m,1600,900,resized,resized));}
 for(const auto& rect:{std::array<float,4>{197,-300,197,197},{-395,107,200,175}}){Memory m;m.mini(rect[0],rect[1],rect[2],rect[3]);const auto value=readMiniMapLayout(mapNode,exe,m);assert(value.side==(rect[0]>0?1:-1));++count;}
 {Runtime r;TreeLayout empty,barrier;barrier.evidence.reason=TopologyFailure::Map;r.enter(domain,1,empty,parent,true);r.enter(mapBranch,2,barrier,parent,false);uint32_t branch=0;
  assert(r.companionDomain(mapNode,branch)==r.frames&&branch==mapBranch);++count;
  r.top()->barrierReason=TopologyFailure::Callback;assert(!r.companionDomain(mapNode,branch));++count;
  r.top()->barrierReason=TopologyFailure::Map;r.top()->owner=true;assert(!r.companionDomain(mapNode,branch));++count;
  r.top()->owner=false;r.top()->argument=0x123;assert(!r.companionDomain(mapNode,branch));++count;
  r.top()->argument=0;r.enter(extra,3,empty,parent,true);assert(!r.companionDomain(mapNode,branch));++count;
 }
 {Runtime r;TreeLayout empty,barrier;barrier.evidence.reason=TopologyFailure::Map;r.enter(domain,1,empty,parent,true);r.enter(extra,2,empty,parent,true);r.enter(mapBranch,3,barrier,parent,false);uint32_t branch=0;
  assert(r.companionDomain(mapNode,branch)==r.frames+1&&branch==mapBranch);++count;r.broken=true;assert(!r.companionDomain(mapNode,branch));++count;
 }
 {Memory m;const uint32_t nativeFrame=0x90000,storage=0x91000;m.data[nativeFrame+16]=storage;for(unsigned i=0;i<5;++i)m.real(storage+4*i,parent[i]);float copied[5]{};
  assert(hudnative::readOriginalHudParent(nativeFrame,storage,parent,copied,m));++count;
  m.data[nativeFrame+16]=storage+0x100;assert(!hudnative::readOriginalHudParent(nativeFrame,storage,parent,copied,m));++count;
  m.data[nativeFrame+16]=storage;m.real(storage,-399);assert(!hudnative::readOriginalHudParent(nativeFrame,storage,parent,copied,m));++count;
  m.real(storage,parent[0]);m.real(storage+16,.5f);assert(!hudnative::sameOriginalHudParent(nativeFrame,storage,parent,m));++count;
 }
 count+=nativeCases();count+=nativeHeaderCases();count+=nativeFooterCases();
 std::printf("PASS fresh map companion: %u cases, actual server/client/bf2/RECBZ geometry, single delta, strict containment, typed identity/mode, same-parent/domain, manual/unknown/fullcanvas/Map barriers, fault/cycle/budgets\n",count);return count;
}
}
