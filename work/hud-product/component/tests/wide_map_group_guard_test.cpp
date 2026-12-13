#include "../src/wide_map_group_guard.hpp"
#include "../src/group_edge_runtime.hpp"
#include "../src/wide_map_runtime_bridge.hpp"
#include "weapon_gui_tree_cases.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <limits>
#include <vector>
using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,splitV=exe+0x5377d0,transformV=exe+0x535ec8,pictureV=exe+0x535128,barV=exe+0x538f70,
  miniV=exe+0x530188,managerV=exe+0x526130,showV=exe+0x535d00;
 static constexpr uint32_t domain=0x10000,mapBranch=0x12000,candidate=0x14000,mapNode=0x18000,manager=0x20000;
 static constexpr uint32_t model=0x60000,selector=model+0xa0;
 std::map<uint32_t,uint32_t> words;std::vector<uint32_t> trace;unsigned managerReads=0,changeAt=0,reads=0,branchReads=0,detachAt=0,domainReads=0,changeDomainAt=0,callbackReads=0,changeCallbackAt=0,codeReads=0;
 uint32_t flipAddress=0,flipValue=0;unsigned flipAt=0,flipReads=0;
 bool operator()(uint32_t p,uint32_t& x){++reads;trace.push_back(p);using namespace widepicture::nativecode;
  if((p>=exe+BarDrawRva&&p<exe+BarDrawRva+sizeof BarDrawBytes)||(p>=exe+BarJumpRva&&p<exe+BarJumpRva+sizeof BarJumpBytes))++codeReads;
  auto it=words.find(p);if(it==words.end())return false;x=it->second;
  if(p==exe+0x610890&&changeAt&&++managerReads>=changeAt)x=manager+4;
  if(p==mapBranch+8&&detachAt&&++branchReads>=detachAt)x=0;
  if(p==domain&&changeDomainAt&&++domainReads>=changeDomainAt)x=transformV;
  if(p==splitV+0x68&&changeCallbackAt&&++callbackReads>=changeCallbackAt)x=exe+0xd2ac0;
  if(p==flipAddress&&flipAt&&++flipReads>=flipAt)x=flipValue;
  return true;}
 void value(uint32_t p,float f){std::memcpy(&words[p],&f,4);}
 void split(uint32_t p,uint32_t c,uint32_t s=0){words[p]=splitV;words[p+4]=s;words[p+8]=c;}
 void map(float x,float y,float w,float h){words[exe+0x610890]=manager;words[manager]=managerV;words[manager+0xf8]=mapNode;
  words[miniV+0x54]=exe+0x42d340;words[miniV+0x68]=exe+0x384a80;words[mapNode]=miniV;words[mapNode+4]=0;words[mapNode+0x690]=0;
  value(mapNode+0x780,x);value(mapNode+0x784,y);value(mapNode+0x788,x);value(mapNode+0x78c,y);
  value(mapNode+0x778,w);value(mapNode+0x77c,h);value(mapNode+0x798,w);value(mapNode+0x79c,h);}
 Memory(){words[splitV+0x54]=exe+0x4358f0;words[splitV+0x68]=exe+0xd2ab0;words[transformV+0x54]=exe+0x42d340;words[transformV+0x68]=exe+0xd2ab0;
  words[pictureV+0x54]=exe+0x42bc60;words[pictureV+0x68]=exe+0x3acab0;
  words[barV+0x54]=exe+0x42bc60;words[barV+0x68]=exe+0x3d1450;
  words[showV+0x54]=exe+0x435df0;words[showV+0x68]=exe+0xd2ab0;
  split(domain,mapBranch);split(mapBranch,mapNode,candidate);split(candidate,0x15000);
  words[0x15000]=transformV;words[0x15004]=0;words[0x15008]=0x16000;
  value(0x1500c,-135);value(0x15010,435);value(0x15014,371);value(0x15018,157);
  words[0x16000]=pictureV;words[0x16004]=0;words[0x1600c]=0;
  words[0x1601c]=0x16020;value(0x16024,0);words[0x1603c]=0;
  words[0x16064]=words[0x16068]=words[0x1606c]=words[0x16070]=0;
  words[0x16074]=1;words[0x1608c]=2;words[0x16088]=0x16300;value(0x16300,.5f);
  map(-507,157,127,128);
  words[manager+0x130]=model;words[model]=exe+0x531c18;words[exe+0x531c18+4]=exe+0x389480;words[selector]=53;
 }
};
template<std::size_t N,std::size_t R> static void installRange(Memory& m,uint32_t rva,const uint8_t (&bytes)[N],const uint16_t (&relocs)[R],unsigned count){
 uint8_t image[N];std::memcpy(image,bytes,N);assert(count<=R);
 for(unsigned k=0;k<count;++k){uint32_t value=0;std::memcpy(&value,image+relocs[k],4);assert(value>=0x400000);value=Memory::exe+(value-0x400000);std::memcpy(image+relocs[k],&value,4);}
 auto put=[&](std::size_t at){uint32_t value=0;std::memcpy(&value,image+at,4);m.words[Memory::exe+rva+uint32_t(at)]=value;};
 std::size_t i=0;for(;i+4<=N;i+=4)put(i);if(i<N)put(N-4);
}
static void installBarCode(Memory& m){using namespace widepicture::nativecode;
 installRange(m,BarDrawRva,BarDrawBytes,BarDrawRelocs,BarDrawRelocCount);
 installRange(m,BarJumpRva,BarJumpBytes,BarJumpRelocs,BarJumpRelocCount);
}
static const float p[5]={-400,-300,800,600,1};
static bool guard(Memory& m,const TreeLayout& l,float shift=-400.f/3.f,uint32_t domain=Memory::domain,uint32_t candidate=Memory::candidate,const float* cp=p){
 return preserveWideMapCompanion(domain,candidate,l,p,cp,Memory::exe,1600,900,shift,m);
}
static void authoredFrameFallbackOnlyAfterOuterChain() {
 enum class Case {
  AuthoredFrame, Denied, SceneChanged, DomainParentChanged, CandidateParentChanged,
  EntryContextChanged, BadMapGeometry, NativeStructure, ObservedMap
 };
 struct Scenario {
  Case kind;
  WideMapStatus expectedStatus;
  bool preserved;
  bool callAuthoredFrame;
 };
 const Scenario scenarios[] = {
  {Case::AuthoredFrame, WideMapStatus::AuthoredFrameGeometry, true, true},
  {Case::Denied, WideMapStatus::OuterChain, false, true},
  {Case::SceneChanged, WideMapStatus::StateChanged, false, true},
  {Case::DomainParentChanged, WideMapStatus::ParentChanged, false, true},
  {Case::CandidateParentChanged, WideMapStatus::ParentChanged, false, true},
  {Case::EntryContextChanged, WideMapStatus::EntryContext, false, true},
  {Case::BadMapGeometry, WideMapStatus::MapGeometry, false, false},
  {Case::NativeStructure, WideMapStatus::None, true, false},
  {Case::ObservedMap, WideMapStatus::ObservedMapGeometry, true, false},
 };
 for (const auto& scenario : scenarios) {
  Memory live;
  constexpr uint32_t domainFrame=0x21000,candidateFrame=0x22000;
  constexpr uint32_t domainRect=0x50000,candidateRect=0x50100,context=0x51000;
  constexpr uint32_t foreignTail=0x30000,foreignVtable=0x700000;
  if (scenario.kind!=Case::NativeStructure) {
   // A foreign sibling follows both the Map branch and the candidate. A
   // complete candidate does not establish the rest of the outer chain.
   live.words[Memory::candidate+4]=foreignTail;
   live.words[foreignTail]=foreignVtable;
   live.words[foreignTail+4]=0;
   live.words[foreignVtable+0x54]=Memory::exe+0x123456;
   live.words[foreignVtable+0x68]=Memory::exe+0xd2ab0;
  }
  if (scenario.kind==Case::BadMapGeometry)live.map(-507,157,400,128);
  const auto layout=inspectLayout(Memory::candidate,Memory::exe,p,live,nullptr,false,Memory::selector);
  assert(layout.valid&&layout.leaves==1);
  Runtime runtime;
  runtime.width=1600;
  runtime.height=900;
  runtime.enter(Memory::domain,domainFrame,{},p,Runtime::ContainerBoundary::CanonicalHud,
                Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  runtime.top()->sourceParent=domainRect;
  runtime.enter(Memory::candidate,candidateFrame,layout,p,false);
  runtime.top()->sourceParent=candidateRect;
  live.words[domainFrame+0x10]=domainRect;
  live.words[candidateFrame+0x10]=candidateRect;
  live.words[candidateFrame+0x18]=context;
  live.words[context]=live.words[context+4]=0;
  live.value(context+0xc,1.f);
  for (unsigned i=0;i<5;++i) {
   live.value(domainRect+4*i,p[i]);
   live.value(candidateRect+4*i,p[i]);
  }
  assert(runtime.top()->owner&&runtime.top()->ownShift<0&&!runtime.top()->argument);
  unsigned validationCalls=0;
  const auto fresh=[&] {
   ++validationCalls;
   return scenario.kind!=Case::SceneChanged||validationCalls==1;
  };
  unsigned observedCalls=0;
  const auto observed=[&](const Runtime::Frame&,const Runtime::Frame&,const float*,const float*) {
   ++observedCalls;
   return scenario.kind==Case::ObservedMap;
  };
  unsigned authoredCalls=0;
  const auto authored=[&](const Runtime::Frame& domain,const Runtime::Frame& candidate,
                           const float* domainParent,const float* candidateParent) {
   ++authoredCalls;
   assert(domain.node==Memory::domain&&domain.sourceParent==domainRect);
   assert(candidate.node==Memory::candidate&&candidate.sourceParent==candidateRect&&!candidate.argument);
   assert(!std::memcmp(domainParent,p,sizeof p)&&!std::memcmp(candidateParent,p,sizeof p));
   if (scenario.kind==Case::DomainParentChanged)live.words[domainFrame+0x10]=domainRect+0x80;
   if (scenario.kind==Case::CandidateParentChanged)live.value(candidateRect+0x10,2.f);
   if (scenario.kind==Case::EntryContextChanged)live.words[context+4]=0x52000;
   return scenario.kind!=Case::Denied;
  };
  const bool preserved=preserveCurrentWideMap(runtime,0,Memory::exe,live,fresh,observed,authored);
  assert(observedCalls==1&&authoredCalls==unsigned(scenario.callAuthoredFrame));
  assert(preserved==scenario.preserved&&runtime.top()->wideMapVeto==preserved);
  assert(runtime.top()->wideMapEvidence.reason==scenario.expectedStatus);
  if (scenario.kind==Case::Denied)assert(runtime.top()->wideMapEvidence.node==foreignTail);
  assert(runtime.top()->owner==!preserved);
  assert(preserved?runtime.top()->ownShift==0:runtime.top()->ownShift<0);
  if (preserved||scenario.kind==Case::SceneChanged)assert(validationCalls==2);
 }
}
static void keepInsetPictureBesideStationaryMap(){
 // Native picture group and currently active mini from the observed BOH
 // layout, with its mirrored equivalent and ordinary map/no-overlap cases.
 for(const int side:{-1,1})for(unsigned mode=0;mode<5;++mode){
  Memory m;
  const float x=side<0?-395.f:295.f;
  m.value(0x1500c,x+400);
  m.value(0x15010,mode==2?420.f:502.f);
  m.value(0x15014,100);
  m.value(0x15018,20);
  m.value(0x16024,180);
  const float mapX=mode==1?(side<0?-397.f:238.f):(side<0?-540.f:381.f);
  m.map(mapX,145,159,159);
  m.words[0x21010]=0x50000;
  m.words[0x22010]=0x50100;
  m.words[0x22018]=0x51000;
  m.words[0x51000]=0;m.words[0x51004]=0;m.value(0x5100c,.75f);
  for(unsigned i=0;i<5;++i){m.value(0x50000+4*i,p[i]);m.value(0x50100+4*i,p[i]);}
  const auto layout=inspectLayout(Memory::candidate,Memory::exe,p,m,nullptr,false,Memory::selector);
  Runtime r;r.width=1600;r.height=900;
  r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.top()->sourceParent=0x50000;
  r.enter(Memory::candidate,0x22000,layout,p,false);
  r.top()->sourceParent=0x50100;
  assert(r.top()->owner&&r.top()->ownShift*side>0);
  unsigned checks=0;
  const bool kept=preserveCurrentWideMap(r,mode==4?side:0,Memory::exe,m,[&](){
   if(++checks==2&&mode==3)m.map(mapX+1,145,159,159);
   return true;
  });
  assert(kept==(mode==0));
  if(kept){
   assert(r.top()->wideMapEvidence.reason==WideMapStatus::InsetPictureOverlap);
   assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
  }else assert(r.top()->owner&&r.top()->ownShift*side>0);
 }
 const Bounds inside{-500,202,-440,222};
 assert(!shiftCoversInsetPicture(inside,MiniMapGeometry{-540,145,159,159},1600.0/3.0,-10));
 std::puts("PASS stationary mini-map: prevent anchoring an inset Picture underneath it");
}
int main(){
 keepInsetPictureBesideStationaryMap();
 authoredFrameFallbackOnlyAfterOuterChain();
 Memory m;auto l=inspectLayout(Memory::candidate,Memory::exe,p,m);assert(l.valid&&l.leaves==1);
 assert(l.group.bounds.left==-535&&l.group.bounds.right==-164);assert(guard(m,l)&&m.codeReads==0);
 // Failure-stage observations must not change short-circuit reads or turn a
 // failed same-domain proof into an authorization.
 {
  Memory observed,plain;observed.map(-507,157,400,128);plain.map(-507,157,400,128);
  WideMapEvidence evidence{};
  const bool a=preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,observed,0,&evidence);
  const bool b=preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,plain);
  assert(!a&&!b&&evidence.reason==WideMapStatus::MapGeometry&&observed.trace==plain.trace);
 }
 {
  Memory observed,plain;observed.split(Memory::domain,Memory::candidate);plain.split(Memory::domain,Memory::candidate);
  WideMapEvidence evidence{};
  const bool a=preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,observed,0,&evidence);
  const bool b=preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,plain);
  assert(!a&&!b&&evidence.reason==WideMapStatus::MapBranch&&observed.trace==plain.trace);
 }
 // The same already-wide authored layout is protected at other wide ratios:
 // the full edge translation would crop it even when its starting bounds do
 // not yet touch the physical edge. A small non-cropping move is not proof.
 assert(wideMapOutwardClip(l,2100,900,-300.f));
 assert(preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,2100,900,-300.f,m));
 assert(!wideMapOutwardClip(l,2100,900,-1.f));
 assert(!wideMapOutwardClip(l,800,600,-100.f));
 // The genuine Runtime first calculates its ordinary Split placement. The
 // live proof runs before any native stack borrowing and preserves exactly
 // that complete group; descendants inherit the barrier, siblings do not.
 {
  Runtime r;r.width=1600;r.height=900;
  r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.enter(Memory::candidate,0x22000,l,p,false);
  assert(r.top()->owner&&r.top()->ownShift<0&&r.candidateGroups==1&&r.stableGroups==1);
  unsigned proofs=0;
  assert(r.preserveWideMapPlacement(0,[&](const Runtime::Frame& domain,const Runtime::Frame& candidate){
   ++proofs;assert(domain.node==Memory::domain&&candidate.node==Memory::candidate&&!candidate.argument);
   return guard(m,candidate.layout,candidate.ownShift,domain.node,candidate.node,candidate.observed.parent);
  }));
  assert(proofs==1&&r.top()->wideMapVeto&&r.top()->blocked&&!r.top()->owner&&r.top()->ownShift==0&&r.top()->shift==0);
  assert(r.candidateGroups==0&&r.stableGroups==0&&r.shiftedGroups==0);
  auto child=inspectLayout(0x15000,Memory::exe,p,m);assert(child.valid);
  r.enter(0x15000,0x23000,child,p,false,Runtime::FrameKind::Transform);
  assert(r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
  r.leave(0x15000,0x23000,Runtime::FrameKind::Transform);
  r.leave(Memory::candidate,0x22000,Runtime::FrameKind::Split);
  TreeLayout sibling{};sibling.valid=true;sibling.nativeSplit=true;
  sibling.group.add(-400,260);sibling.group.add(-380,260);sibling.group.add(-380,280);sibling.group.add(-400,280);sibling.group.finish(true,true);
  r.enter(0x29000,0x24000,sibling,p,false);assert(r.top()->owner&&r.top()->ownShift<0);
 }
 // No planned placement, wrong direct branch, a typed-map companion or a
 // failed live proof must retain the original behavior without a tree scan.
 {
  Runtime r;r.width=1600;r.height=900;r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  unsigned proofs=0;auto deny=[&](const Runtime::Frame&,const Runtime::Frame&){++proofs;return false;};
  assert(!r.preserveWideMapPlacement(0,deny)&&proofs==0);
  r.enter(Memory::candidate,0x22000,l,p,false);
  assert(!r.preserveWideMapPlacement(1,deny)&&proofs==0&&r.top()->ownShift<0);
  assert(!r.preserveWideMapPlacement(0,deny)&&proofs==1&&r.top()->owner&&r.top()->ownShift<0);
 }
 {
  Runtime r;r.width=1600;r.height=900;r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  TreeLayout intermediate{};intermediate.valid=true;intermediate.nativeSplit=true;
  r.enter(0x28000,0x22500,intermediate,p,false);
  r.enter(Memory::candidate,0x22000,l,p,false);
  unsigned proofs=0;assert(!r.preserveWideMapPlacement(0,[&](const Runtime::Frame&,const Runtime::Frame&){++proofs;return true;}));
  assert(!proofs&&r.top()->owner&&r.top()->ownShift<0);
 }
 // The production bridge verifies both live five-word parent arguments and
 // resolves the current weapon selector before and after the same proof.
 {
  Memory live;const auto current=inspectLayout(Memory::candidate,Memory::exe,p,live,nullptr,false,Memory::selector);
  Runtime r;r.width=1600;r.height=900;
  r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.top()->sourceParent=0x50000;live.words[0x21010]=0x50000;
  for(unsigned i=0;i<5;++i)live.value(0x50000+i*4,p[i]);
  r.enter(Memory::candidate,0x22000,current,p,false);r.top()->sourceParent=0x50100;live.words[0x22010]=0x50100;
  live.words[0x22018]=0x51000;live.words[0x51000]=0;live.words[0x51004]=0;live.value(0x5100c,1.f);
  for(unsigned i=0;i<5;++i)live.value(0x50100+i*4,p[i]);
  unsigned freshCalls=0;assert(preserveCurrentWideMap(r,0,Memory::exe,live,[&](){++freshCalls;return true;}));
  assert(freshCalls==2&&r.top()->wideMapVeto&&r.top()->blocked&&!r.top()->owner);
 }
 // A stale native argument or changing gameplay/viewport state cannot turn
 // the same-tree relation into an authorization, and does not undo the
 // ordinary placement already selected by the current Runtime.
 for(unsigned mode=0;mode<3;++mode){
  Memory live;const auto current=inspectLayout(Memory::candidate,Memory::exe,p,live,nullptr,false,Memory::selector);
  Runtime r;r.width=1600;r.height=900;
  r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.top()->sourceParent=0x50000;live.words[0x21010]=0x50000;
  for(unsigned i=0;i<5;++i)live.value(0x50000+i*4,p[i]);
  r.enter(Memory::candidate,0x22000,current,p,false);r.top()->sourceParent=0x50100;live.words[0x22010]=0x50100;
  live.words[0x22018]=0x51000;live.words[0x51000]=0;live.words[0x51004]=0;live.value(0x5100c,1.f);
  for(unsigned i=0;i<5;++i)live.value(0x50100+i*4,p[i]);
  if(mode==0)live.words[0x22010]=0x50200;
  unsigned calls=0;const bool ok=preserveCurrentWideMap(r,0,Memory::exe,live,[&](){++calls;return mode==0||(mode==2&&calls==1);});
  assert(!ok&&!r.top()->wideMapVeto&&r.top()->owner&&r.top()->ownShift<0);
  assert(calls==(mode==2?2u:1u));
 }
 {
  Memory live;const auto current=inspectLayout(Memory::candidate,Memory::exe,p,live,nullptr,false,Memory::selector);
  Runtime r;r.width=1600;r.height=900;
  r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.top()->sourceParent=0x50000;live.words[0x21010]=0x50000;
  for(unsigned i=0;i<5;++i)live.value(0x50000+i*4,p[i]);
  r.enter(Memory::candidate,0x22000,current,p,false);r.top()->sourceParent=0x50100;live.words[0x22010]=0x50100;
  for(unsigned i=0;i<5;++i)live.value(0x50100+i*4,p[i]);
  live.words[0x22018]=0x51000;live.words[0x51000]=0;live.words[0x51004]=0x52000;live.value(0x5100c,1.f);
  assert(!preserveCurrentWideMap(r,0,Memory::exe,live,[](){return true;}));
  assert(r.top()->wideMapEvidence.reason==WideMapStatus::EntryContext&&r.top()->owner&&r.top()->ownShift<0);
 }
 // Without an authenticated selector, a candidate is not proof that no
 // mixed weapon-GUI descendants exist; no outer-tree scan is attempted.
 {
  Runtime r;r.width=1600;r.height=900;r.enter(Memory::domain,0x21000,{},p,true);r.enter(Memory::candidate,0x22000,l,p,false);
  unsigned proofs=0;assert(!r.preserveWideMapPlacement(0,[&](const Runtime::Frame&,const Runtime::Frame&){++proofs;return true;}));
  assert(!proofs&&r.top()->wideMapSelectorUnknown&&r.top()->owner&&r.top()->ownShift<0);
 }
 // A real reader must detect a mixed weapon-controlled branch even though
 // `weaponGui` (all leaves controlled) remains false for the whole group.
 {
  weaponguitreecases::Memory mixedMemory;for(const auto& item:m.words)mixedMemory.words[item.first]=item.second;
  mixedMemory.words[Memory::exe+0x610890]=weaponguitreecases::Memory::manager;
  mixedMemory.words[weaponguitreecases::Memory::manager]=Memory::managerV;
  mixedMemory.words[weaponguitreecases::Memory::manager+0xf8]=Memory::mapNode;
  mixedMemory.words[weaponguitreecases::Memory::manager+0x130]=weaponguitreecases::Memory::model;
  const uint32_t branch=0x31000,show=0x32000,controlled=0x33000,ordinary=0x35000;
  mixedMemory.split(Memory::candidate,branch);mixedMemory.split(branch,show,ordinary);
  mixedMemory.condition(show,controlled,1);mixedMemory.picture(controlled,-135,435,371,157);mixedMemory.picture(ordinary,-130,435,360,157);
  const uint32_t selector=weaponguitreecases::Memory::model+0xa0;
  const auto mixed=inspectLayout(Memory::candidate,Memory::exe,p,mixedMemory,nullptr,false,selector);
  assert(mixed.valid&&mixed.leaves==2&&!mixed.weaponGui&&mixed.anyWeaponGui);
  // The closed re-scan must detect a weapon role introduced after the
  // initial placement, even if leaf count and bounds remain identical.
  mixedMemory.words[show+8]=0;
  const auto before=inspectLayout(Memory::candidate,Memory::exe,p,mixedMemory,nullptr,false,selector);
  assert(before.valid&&before.leaves==2&&!before.anyWeaponGui);
  mixedMemory.words[show+8]=weaponguitreecases::Memory::predicate;
  assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,before,p,p,Memory::exe,1600,900,-400.f/3.f,mixedMemory,selector));
  Runtime r;r.width=1600;r.height=900;r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,selector);
  r.enter(Memory::candidate,0x22000,mixed,p,false);unsigned proofs=0;
  assert(r.top()->owner&&r.top()->ownShift<0);
  assert(!r.preserveWideMapPlacement(0,[&](const Runtime::Frame&,const Runtime::Frame&){++proofs;return true;}));
  assert(!proofs&&!r.top()->wideMapVeto&&r.top()->owner);
 }
 // Stock/legacy 4:3 placement stays governed by the original policy.
 {auto a=m;a.value(0x1500c,638);a.value(0x15010,561);a.value(0x15014,400);a.value(0x15018,39);
  auto stock=inspectLayout(Memory::candidate,Memory::exe,p,a);assert(stock.valid&&stock.group.bounds.left==238&&stock.group.bounds.right==638);
  a.map(197,107,200,175);assert(!guard(a,stock,400.f/3.f));}
 // Symmetric complete wide layout is covered by the same geometry rule.
 {auto a=m;a.value(0x1500c,564);a.map(380,157,127,128);auto mirror=inspectLayout(Memory::candidate,Memory::exe,p,a);
  assert(mirror.valid&&mirror.group.bounds.left==164&&mirror.group.bounds.right==535);assert(guard(a,mirror,400.f/3.f));
  assert(wideMapOutwardClip(mirror,2100,900,300.f));
  assert(preserveWideMapCompanion(Memory::domain,Memory::candidate,mirror,p,p,Memory::exe,2100,900,300.f,a));}
 // Exact map belongs to a different domain, or candidate is a descendant.
 {auto a=m;a.split(0x30000,Memory::candidate);assert(!guard(a,l,-400.f/3.f,0x30000));}
 {auto a=m;assert(!guard(a,l,-400.f/3.f,Memory::domain,0x15000));}
 // Hidden native Show gates all following siblings, regardless of proximity.
 {auto a=m;a.split(Memory::domain,0x30000);a.words[0x30000]=Memory::showV;a.words[0x30004]=Memory::mapBranch;a.value(0x30014,0);assert(!guard(a,l));
  a.value(0x30014,.5f);assert(guard(a,l));
  const auto reject=[&](Memory& f,WideMapStatus reason){
   WideMapEvidence e{};assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,f,0,&e));
   assert(e.reason==reason&&e.node==0x30000);
  };
  auto changed=a;changed.flipAddress=0x30014;changed.flipAt=2;changed.flipValue=0x3f800000;reject(changed,WideMapStatus::DomainRecheck);
  a.value(0x30014,std::numeric_limits<float>::infinity());reject(a,WideMapStatus::OuterChain);
  a.words.erase(0x30014);reject(a,WideMapStatus::OuterChain);
 }
 // Cycles, unreadable structure, stale identity and shifted parent fail closed.
 {auto a=m;a.words[Memory::candidate+4]=Memory::mapBranch;assert(!guard(a,l));}
 {auto a=m;a.words.erase(Memory::mapBranch+8);assert(!guard(a,l));}
 {auto a=m;a.changeAt=2;assert(!guard(a,l));}
 {auto a=m;a.detachAt=3;assert(!guard(a,l));}
 {auto a=m;a.changeDomainAt=2;assert(!guard(a,l));}
 {auto a=m;a.words[Memory::splitV+0x68]=Memory::exe+0xd2ac0;assert(!guard(a,l));}
 {auto a=m;const uint32_t v=0x700000;a.words[v+0x54]=Memory::exe+0x4358f0;a.words[v+0x68]=Memory::exe+0xd2ac0;
  a.words[Memory::candidate]=v;assert(!guard(a,l));}
 {auto a=m;a.changeCallbackAt=4;assert(!guard(a,l));}
 {auto a=m;a.words[0x1500c]=0;assert(!guard(a,l));}
 {auto a=m;float p2[5]={-399,-300,800,600,1};assert(!guard(a,l,-400.f/3.f,Memory::domain,Memory::candidate,p2));}
 {auto a=m;float p2[5]={-400,-300,800,600,2};assert(!guard(a,l,-400.f/3.f,Memory::domain,Memory::candidate,p2));}
 // An ordinary native Transform in the Map path must preserve the actual
 // composed 5-word parent; a displaced carrier cannot borrow the map proof.
 {auto a=m;a.words[Memory::mapBranch+8]=0x30000;a.words[0x30000]=Memory::transformV;a.words[0x30004]=0;a.words[0x30008]=Memory::mapNode;
  a.value(0x3000c,0);a.value(0x30010,0);a.value(0x30014,800);a.value(0x30018,600);assert(guard(a,l));
  a.value(0x3000c,1);assert(!guard(a,l));}
 // A default-callback context wrapper is still unsafe when its active effect
 // can transform geometry. Neither branch may borrow the Map relation then.
 {auto a=m;const uint32_t wrapper=0x30000,v=0x700000;a.words[Memory::mapBranch+8]=wrapper;
  a.words[wrapper]=v;a.words[wrapper+4]=Memory::mapNode;a.words[wrapper+8]=0;
  a.words[v+0x54]=Memory::exe+0x42c240;a.words[v+0x68]=Memory::exe+0xd2ab0;
  assert(guard(a,l));a.words[wrapper+8]=0xabcde;
  WideMapEvidence e{};assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,a,0,&e));
  assert(e.reason==WideMapStatus::MapPathEffect&&e.node==wrapper&&e.readable);}
 {auto a=m;const uint32_t wrapper=0x30000,v=0x700000;a.words[Memory::candidate+8]=wrapper;
  a.words[wrapper]=v;a.words[wrapper+4]=0x15000;a.words[wrapper+8]=0;
  a.words[v+0x54]=Memory::exe+0x42c240;a.words[v+0x68]=Memory::exe+0xd2ab0;
  const auto current=inspectLayout(Memory::candidate,Memory::exe,p,a);assert(current.valid&&guard(a,current));
  a.words[wrapper+8]=0xabcde;WideMapEvidence e{};
  assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,current,p,p,Memory::exe,1600,900,-400.f/3.f,a,0,&e));
  assert(e.reason==WideMapStatus::CandidateEffect&&e.node==wrapper&&e.readable);}
 // A forwarding wrapper preceding either sibling is itself part of the live
 // domain chain; an effect or a changing/missing effect cannot be ignored.
 {auto a=m;const uint32_t wrapper=0x30000,v=0x700000;a.words[Memory::domain+8]=wrapper;
  a.words[wrapper]=v;a.words[wrapper+4]=Memory::mapBranch;a.words[wrapper+8]=0;
  a.words[v+0x54]=Memory::exe+0x42c240;a.words[v+0x68]=Memory::exe+0xd2ab0;
  assert(guard(a,l));a.words[wrapper+8]=0xabcde;WideMapEvidence e{};
  assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,a,Memory::selector,&e));
  assert(e.reason==WideMapStatus::OuterEffect&&e.node==wrapper&&e.readable);
  a.words.erase(wrapper+8);e={};assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,1600,900,-400.f/3.f,a,Memory::selector,&e));
  assert(e.reason==WideMapStatus::OuterEffect&&!e.readable);
  a.words[wrapper+8]=0;a.flipAddress=wrapper+8;a.flipAt=2;a.flipValue=1;assert(!guard(a,l));}
 // The containing bbox is an authored rectangle, so either Picture or Bar
 // must have native no-rotation geometry throughout this particular proof.
 for(uint32_t type:{Memory::pictureV,Memory::barV}){
  auto a=m;a.words[0x16000]=type;if(type==Memory::barV)installBarCode(a);auto current=inspectLayout(Memory::candidate,Memory::exe,p,a);
  assert(current.valid&&guard(a,current));
  auto centered=a;centered.words[0x1600c]=1;assert(!guard(centered,current));
  auto bound=a;bound.words[0x1601c]=0x16100;assert(!guard(bound,current));
  auto rotated=a;rotated.value(0x16024,1);assert(!guard(rotated,current));
  auto extra=a;extra.words[0x1603c]=1;assert(!guard(extra,current));
  auto missing=a;missing.words.erase(0x16024);assert(!guard(missing,current));
  auto changed=a;changed.flipAddress=0x16024;changed.flipAt=2;changed.flipValue=0x3f800000;assert(!guard(changed,current));
 }
 // Bar's signed borders, segmentation, orientation and live value affect the
 // inner rectangle. Only a finite integral parent with nonnegative contained
 // borders and unit segmentation can establish bounds; all inputs recheck.
 {auto a=m;a.words[0x16000]=Memory::barV;installBarCode(a);const auto current=inspectLayout(Memory::candidate,Memory::exe,p,a);assert(current.valid&&guard(a,current));
  const auto rejectedBar=[&](Memory& fixture,uint32_t observed,bool readable){
   WideMapEvidence evidence{};
   assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,current,p,p,Memory::exe,
     1600,900,-400.f/3.f,fixture,Memory::selector,&evidence));
   assert(evidence.reason==WideMapStatus::CandidateBarGeometry&&evidence.node==0x16000&&
          evidence.observed==observed&&evidence.readable==readable);
  };
  // Bar instructions and its 4-entry jump table are checked once per proof;
  // the Picture-only case above performs no code reads at all.
  assert(a.codeReads==236);
  // 7D1450 uses MSVCR71 floor/ceil with this unit step. With integral parent
  // and contained borders, either rounding remains inside for every native
  // orientation and for values on either side of the native [0,1] clamp.
  for(uint32_t direction=0;direction<4;++direction)for(uint32_t rounding:{0u,1u})for(float amount:{-1.f,0.f,.5f,1.f,2.f}){
   auto admitted=a;admitted.words[0x16064]=3;admitted.words[0x16068]=3;admitted.words[0x1606c]=0;admitted.words[0x16070]=97;
   admitted.words[0x1608c]=direction;admitted.words[0x16078]=rounding;admitted.value(0x16300,amount);assert(guard(admitted,current));}
  for(uint32_t offset:{0x64u,0x68u,0x6cu,0x70u}){auto negative=a;negative.words[0x16000+offset]=0xffffffffu;assert(!guard(negative,current));
   auto missing=a;missing.words.erase(0x16000+offset);assert(!guard(missing,current));
   auto changed=a;changed.flipAddress=0x16000+offset;changed.flipAt=2;changed.flipValue=1;assert(!guard(changed,current));}
  auto tooWide=a;tooWide.words[0x1606c]=372;assert(!guard(tooWide,current));
  auto tooTall=a;tooTall.words[0x16064]=158;assert(!guard(tooTall,current));
  auto zeroStep=a;zeroStep.words[0x16074]=0;assert(!guard(zeroStep,current));
  auto otherStep=a;otherStep.words[0x16074]=2;assert(!guard(otherStep,current));
  auto changedStep=a;changedStep.flipAddress=0x16074;changedStep.flipAt=2;changedStep.flipValue=2;assert(!guard(changedStep,current));
  auto badDirection=a;badDirection.words[0x1608c]=4;rejectedBar(badDirection,4,true);
  auto changedDirection=a;changedDirection.flipAddress=0x1608c;changedDirection.flipAt=2;changedDirection.flipValue=3;assert(!guard(changedDirection,current));
  auto hugeBorder=a;hugeBorder.words[0x1606c]=0x7fffffffu;assert(!guard(hugeBorder,current));
  auto nullValue=a;nullValue.words[0x16088]=0;assert(!guard(nullValue,current));
  auto changedPointer=a;changedPointer.flipAddress=0x16088;changedPointer.flipAt=2;changedPointer.flipValue=0x16400;assert(!guard(changedPointer,current));
  auto missingValue=a;missingValue.words.erase(0x16300);rejectedBar(missingValue,0,false);
  auto nanValue=a;nanValue.words[0x16300]=0x7fc00000;assert(!guard(nanValue,current));
  auto changedValue=a;changedValue.flipAddress=0x16300;changedValue.flipAt=2;changedValue.flipValue=0x3f400000;assert(!guard(changedValue,current));
  auto fractional=a;fractional.value(0x1500c,-134.5f);auto fracLayout=inspectLayout(Memory::candidate,Memory::exe,p,fractional);assert(fracLayout.valid&&!guard(fractional,fracLayout));
  using namespace widepicture::nativecode;
  for(uint32_t at:{0u,400u,uint32_t(sizeof BarDrawBytes-4)}){auto patched=a;patched.words[Memory::exe+BarDrawRva+at]^=1;assert(!guard(patched,current));}
  auto patchedJump=a;patchedJump.words[Memory::exe+BarJumpRva]^=1;assert(!guard(patchedJump,current));
  auto missingCode=a;missingCode.words.erase(Memory::exe+BarDrawRva);assert(!guard(missingCode,current));
 }
 // Occupied owns independently bound coordinates/drawable state. Until that
 // state is explicitly proven, a complete authored bbox cannot authorize
 // preserving the containing group, and the original placement remains.
 {auto a=m;const uint32_t occupiedV=Memory::exe+0x5369e8;
  a.words[occupiedV+0x54]=Memory::exe+0x42bc60;a.words[occupiedV+0x68]=Memory::exe+0x3c8d10;
  a.words[0x16000]=occupiedV;a.words[0x16008]=0x16100;
  a.words[0x1601c]=0x16200;a.words[0x16020]=0x16204;a.words[0x16200]=0;a.words[0x16204]=0;
  a.value(0x16024,371);a.value(0x16028,157);
  const auto current=inspectLayout(Memory::candidate,Memory::exe,p,a);assert(current.valid&&current.leaves==1);
  WideMapEvidence e{};assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,current,p,p,Memory::exe,1600,900,-400.f/3.f,a,Memory::selector,&e));
  assert(e.reason==WideMapStatus::CandidateUnsupported&&e.node==0x16000&&e.observed==occupiedV);
  Runtime r;r.width=1600;r.height=900;r.enter(Memory::domain,0x21000,{},p,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,true,0,Memory::selector);
  r.enter(Memory::candidate,0x22000,current,p,false);
  assert(!r.preserveWideMapPlacement(0,[&](const Runtime::Frame&,const Runtime::Frame&){return guard(a,current);}));
  assert(r.top()->owner&&r.top()->ownShift<0&&!r.top()->wideMapVeto);
 }
 // A fake +4 pointer from an unknown native Draw must never prove reachability.
 {auto a=m;a.words[Memory::domain+8]=0x30000;a.words[0x30000]=0x700000;a.words[0x30004]=Memory::mapBranch;
  a.words[0x700054]=Memory::exe+0x123456;a.words[0x700068]=Memory::exe+0xd2ab0;assert(!guard(a,l));}
 // Insufficient geometry, offscreen target, inward placement and 4:3 refuse.
 {auto a=m;a.map(-600,157,127,128);assert(!guard(a,l));}
 {auto a=m;a.map(-507,157,360,128);assert(!guard(a,l));}
 {auto a=m;assert(!guard(a,l,20));}
 {auto a=m;assert(!preserveWideMapCompanion(Memory::domain,Memory::candidate,l,p,p,Memory::exe,800,600,-100,a));}
 {auto a=m;auto bad=l;bad.group.closed=false;assert(!guard(a,bad));}
 {auto a=m;auto bad=l;bad.flowLeaves=1;assert(!guard(a,bad));}
 // Long but bounded current sibling chains remain usable, as in full HUDs.
 {auto a=m;const unsigned count=150;for(unsigned i=0;i<count;++i){uint32_t node=0x40000+i*0x100;
   a.split(node,0,i+1<count?node+0x100:0);}a.words[Memory::candidate+4]=0x40000;
  auto fresh=inspectLayout(Memory::candidate,Memory::exe,p,a);a.reads=0;assert(guard(a,fresh));
  assert(a.reads<1600);std::printf("bounded sibling chain: %u live reads\n",a.reads);}
 std::puts("PASS current wide Map companion: live direct branches, hidden/cross-domain/stale/legacy guards");
 return 0;
}
