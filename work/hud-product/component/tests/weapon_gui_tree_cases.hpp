#pragma once
#include "../src/group_edge_runtime.hpp"
#include <map>
#include <cassert>
#include <cstdio>
namespace weaponguitreecases {
using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,manager=0x80000,model=0x90000,predicate=0xa0000,
  variable=0xb0000,literal=0xc0000,root=0x10000,show=0x11000,box=0x12000;
 std::map<uint32_t,uint32_t> words;
 Memory(){
  words[exe+0x610890]=manager;words[manager]=exe+0x526130;words[manager+0x130]=model;
  words[model]=exe+0x531c18;words[exe+0x531c18+4]=exe+0x389480;words[model+0xa0]=53;
  words[predicate]=exe+0x5328c0;words[exe+0x5328c0+0x5c]=exe+0x42e6b0;
  words[predicate+8]=variable;words[predicate+12]=literal;words[variable]=exe+0x54b050;
  words[exe+0x54b050+0x5c]=exe+0x42dac0;words[variable+8]=model+0xa0;
  words[literal]=exe+0x54afc8;words[exe+0x54afc8+0x5c]=exe+0x42d9c0;words[literal+8]=53;
  words[exe+0x5377d0+0x54]=exe+0x4358f0;words[exe+0x535ec8+0x54]=exe+0x42d340;
  words[exe+0x535ec8+0x68]=exe+0xd2ab0;words[exe+0x535128+0x54]=exe+0x42bc60;
  words[exe+0x535128+0x68]=exe+0x3acab0;words[exe+0x5386c8+0x54]=exe+0x435df0;
  split(root,show);condition(show,box,1);picture(box,0,0,800,600);
 }
 bool operator()(uint32_t p,uint32_t& value)noexcept{auto i=words.find(p);if(i==words.end())return false;value=i->second;return true;}
 void real(uint32_t p,float value){std::memcpy(&words[p],&value,4);}
 void split(uint32_t n,uint32_t child,uint32_t next=0){words[n]=exe+0x5377d0;words[n+4]=next;words[n+8]=child;}
 void condition(uint32_t n,uint32_t next,float alpha,uint32_t expression=predicate){
  words[n]=exe+0x5386c8;words[n+4]=next;words[n+8]=expression;real(n+0x14,alpha);
 }
 void picture(uint32_t n,float x,float y,float w,float h,uint32_t next=0){
  words[n]=exe+0x535ec8;words[n+4]=next;words[n+8]=n+0x100;
  real(n+12,x);real(n+16,y);real(n+20,w);real(n+24,h);
  words[n+0x100]=exe+0x535128;words[n+0x104]=0;words[n+0x10c]=0;
 }
 TreeLayout inspect(uint32_t n=root,uint32_t selector=model+0xa0){const float p[5]={-400,-300,800,600,1};
  return inspectLayout(n,exe,p,*this,nullptr,false,selector);}
};
static unsigned run(){unsigned count=0;
 for(float alpha:{1.f,.001f}){Memory m;m.real(Memory::show+0x14,alpha);m.words[Memory::literal+8]=999;
  const auto before=m.words;const auto layout=m.inspect();assert(layout.valid&&layout.fullCanvas&&layout.weaponGui&&layout.leaves==1);
  assert(m.words==before);++count; // Cached alpha, not current equality value, owns the fade.
 }
 {Memory m;m.words[Memory::predicate+8]=Memory::literal;m.words[Memory::predicate+12]=Memory::variable;
  assert(m.inspect().weaponGui);++count;}
 {Memory m;m.picture(Memory::box,-100,-75,1000,750);const auto layout=m.inspect();
  assert(layout.valid&&layout.fullCanvas&&layout.weaponGui&&layout.group.bounds.left==-500&&layout.group.bounds.right==500);++count;}
 for(float alpha:{0.f,-.1f}){Memory m;m.real(Memory::show+0x14,alpha);m.words.erase(Memory::show+8);
  const auto layout=m.inspect();assert(layout.valid&&!layout.leaves&&!layout.weaponGui);++count;}
 {Memory m;assert(m.inspect(Memory::root,0).valid&&!m.inspect(Memory::root,0).weaponGui);++count;}
 {Memory m;m.words[Memory::show+8]=Memory::variable;const auto layout=m.inspect();assert(layout.valid&&!layout.weaponGui);++count;}
 {Memory m;m.words[Memory::predicate]=Memory::exe+0x5329b0;const auto layout=m.inspect();assert(layout.valid&&!layout.weaponGui);++count;}
 // A native disjunction of two GuiIndex equalities confers the same scoped
 // role on a full-canvas vehicle Picture as a single equality.
 {Memory m;constexpr uint32_t disjunction=0xd0000,equal=0xd0100,otherVariable=0xd0200,otherLiteral=0xd0300;
  m.words[disjunction]=Memory::exe+0x532938;m.words[Memory::exe+0x532938+0x5c]=Memory::exe+0x42e7f0;
  m.words[disjunction+8]=equal;m.words[disjunction+12]=Memory::predicate;
  m.words[equal]=Memory::exe+0x5328c0;m.words[equal+8]=otherVariable;m.words[equal+12]=otherLiteral;
  m.words[otherVariable]=Memory::exe+0x54b050;m.words[otherVariable+8]=Memory::model+0xa0;
  m.words[otherLiteral]=Memory::exe+0x54afc8;m.words[otherLiteral+8]=731;
  m.condition(Memory::show,Memory::box,1,disjunction);
  const auto role=m.inspect();assert(role.valid&&role.fullCanvas&&role.weaponGui&&role.leaves==1);++count;
  m.words[otherVariable+8]=Memory::model+0xa4;
  const auto mixed=m.inspect();assert(mixed.valid&&mixed.fullCanvas&&!mixed.weaponGui);++count;
 }
 for(uint32_t address:{Memory::show+8,Memory::predicate+8,Memory::variable+8,Memory::manager+0x130}){
  Memory m;m.words.erase(address);const auto layout=m.inspect();assert(!layout.valid&&!layout.weaponGui&&layout.evidence.reason==TopologyFailure::PayloadRead);++count;
 }
 {Memory m;m.words[Memory::variable+8]=Memory::model+0xa4;assert(m.inspect().valid&&!m.inspect().weaponGui);++count;}
 {Memory m;m.words[Memory::box+0x100]=Memory::exe+0x5360c0;m.words[Memory::exe+0x5360c0+0x54]=Memory::exe+0x42bc60;
  m.words[Memory::exe+0x5360c0+0x68]=Memory::exe+0x399999;const auto layout=m.inspect();
  assert(!layout.valid&&!layout.weaponGui&&layout.evidence.reason==TopologyFailure::Callback);++count;}
 // A GuiIndex condition controls only its own downstream native Show chain.
 // A sibling of its containing Split keeps its incoming ordinary role.
 {Memory m;constexpr uint32_t branch=0x20000,ordinary=0x30000;
  m.split(Memory::root,branch);m.split(branch,Memory::show,ordinary);m.picture(ordinary,10,10,20,20);
  const auto whole=m.inspect(),controlled=m.inspect(branch);
  assert(whole.valid&&whole.leaves==2&&!whole.weaponGui&&controlled.valid&&controlled.weaponGui&&controlled.leaves==1);++count;
  m.words[Memory::root+4]=0xdeadbeef;assert(!m.inspect().weaponGui&&m.inspect(branch).weaponGui);++count;
 }
 {Memory m;constexpr uint32_t child=0x20000,nestedShow=0x21000,nestedBox=0x22000;
  m.words[Memory::box+4]=child;m.split(child,nestedShow);m.condition(nestedShow,nestedBox,.5f,Memory::variable);
  m.picture(nestedBox,370,10,20,20);const auto layout=m.inspect();assert(layout.valid&&layout.weaponGui&&layout.leaves==2);++count;
 }
 const float parent[5]={-400,-300,800,600,1};Memory m;const auto role=m.inspect();
 auto enterRoot=[&](Runtime& r,bool passive=true){r.width=1600;r.height=900;
  r.enter(1,1,{},parent,Runtime::ContainerBoundary::CanonicalHud,Runtime::FrameKind::Split,0,0,passive,0,Memory::model+0xa0);};
 {Runtime r;enterRoot(r);assert(r.top()->weaponGuiSelector==Memory::model+0xa0&&!r.top()->weaponGui);
  r.enter(2,2,role,parent,false);assert(r.top()->weaponGui&&r.top()->blocked&&!r.top()->owner&&!r.top()->ownShift);
  r.enter(3,3,{},parent,false,Runtime::FrameKind::Transform);assert(r.top()->weaponGui&&!r.top()->ownShift&&r.top()->weaponGuiSelector==Memory::model+0xa0);
  r.leave(3,3,Runtime::FrameKind::Transform);r.leave(2,2);assert(!r.top()->weaponGui);r.leave(1,1);assert(!r.depth);++count;
 }
 {Runtime r;enterRoot(r);auto ordinary=role;ordinary.weaponGui=false;r.enter(2,2,ordinary,parent,false);
  assert(r.top()->blocked&&!r.top()->weaponGui);r.enter(3,3,role,parent,false);assert(r.top()->blocked&&r.top()->weaponGui&&!r.top()->ownShift);
  r.leave(3,3);r.leave(2,2);r.leave(1,1);++count;
 }
 for(auto failure:{TopologyFailure::Callback,TopologyFailure::UnknownDraw,TopologyFailure::PayloadRead}){
  Runtime r;enterRoot(r);auto ordinary=role;ordinary.weaponGui=false;r.enter(2,2,ordinary,parent,false);
  TreeLayout bad;bad.evidence.reason=failure;r.enter(3,3,bad,parent,false);assert(r.top()->barrierReason==failure&&!r.top()->weaponGui);
  r.enter(4,4,role,parent,false);assert(!r.top()->weaponGui);++count;
 }
 {Runtime r;enterRoot(r,false);r.enter(2,2,role,parent,false);assert(!r.top()->weaponGui);++count;}
 {Runtime r;r.width=1600;r.height=900;r.enter(1,1,{},parent,true);r.enter(2,2,role,parent,false);assert(!r.top()->weaponGui);++count;}
 std::printf("PASS weapon GUI tree/runtime: %u cases; full/overscan role, exact positive Show chain, no sibling leakage, full-branch ownership, unknown/read/scene barriers and selector inheritance\n",count);return count;
}
}
