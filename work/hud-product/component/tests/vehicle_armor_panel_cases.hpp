#pragma once
#include "../src/vehicle_armor_panel.hpp"
#include <cassert>
#include <cstring>
#include <initializer_list>
#include <map>

namespace vehicle_armor_panel_cases {
struct Memory {
 static constexpr uint32_t Exe=0x400000, Root=0x10000, Armor=0x30000;
 enum Member : unsigned { TopIcon, Frame, FadeFrame, Fill, Counter, Opposite, Members };
 std::map<uint32_t,uint32_t> memory;
 uint32_t changing=0;
 unsigned reads=0,healthReads=0;
 float parent[5]={-401,263,400,64,0};

 static constexpr uint32_t transform(unsigned member)noexcept {return 0x20000u+0x400u*member;}
 static constexpr uint32_t leaf(unsigned member)noexcept {return transform(member)+0x200u;}
 bool operator()(uint32_t address,uint32_t& value) {
  const auto located=memory.find(address);
  if(located==memory.end())return false;
  if(address==Armor)++healthReads;
  value=located->second;
  if(address==changing&&++reads>1)value^=1;
  return true;
 }
 void number(uint32_t address,float x){
  uint32_t bits=0;std::memcpy(&bits,&x,4);memory[address]=bits;
 }
 void node(uint32_t address,uint32_t type,uint32_t draw,uint32_t next,uint32_t callback){
  memory[address]=type;
  memory[address+4]=next;
  memory[type+0x54]=Exe+draw;
  memory[type+0x68]=Exe+callback;
 }
 void picture(uint32_t node){
  memory[node+0xc]=0;
  memory[node+0x1c]=node+0x20;
  memory[node+0x24]=0;
  memory[node+0x3c]=0;
 }
 void bar(uint32_t node,uint32_t binding){
  picture(node);
  for(const uint32_t field:{0x64u,0x68u,0x6cu,0x70u})memory[node+field]=0;
  memory[node+0x74u]=1;
  memory[node+0x8cu]=3;
  memory[node+0x88u]=binding;
 }
 void show(uint32_t address,uint32_t next,float alpha){
  node(address,Exe+0x5386c8,0x435df0,next,0);
  number(address+0x14,alpha);
 }
 explicit Memory(bool mirror=false){
  // Absolute legacy HUD coordinates reconstructed from the current panel.
  constexpr hudnative::Rect members[Members]={
   {279,-300,119,32},
   {262,186,130,69},
   {264,185,130,69},
   {284,215,67,9},
   {329,215,50,14},
   {-386,98,120,15}
  };
  if(mirror)parent[0]=1;
  node(Root,0x80000,0x4358f0,0,0xd2ab0);
  const uint32_t guard=0x11000;
  memory[Root+8]=guard;
  show(guard,transform(TopIcon),1.f);
  for(unsigned i=0;i<Members;++i){
   const auto& r=members[i];
   const auto t=transform(i),l=leaf(i);
   node(t,0x81000,0x42d340,i+1<Members?transform(i+1):0,0xd2ab0);
   memory[t+8]=l;
   number(t+0xc,(mirror?-(r.x+r.w):r.x)-parent[0]);
   number(t+0x10,r.y-parent[1]);number(t+0x14,r.w);number(t+0x18,r.h);
   if(i==Fill){
    node(l,Exe+0x538f70,0x42bc60,0,0x3d1450);
    bar(l,Armor);
   }else if(i==Counter){
    show(l-0x20,l,1.f);
    memory[t+8]=l-0x20;
    node(l,Exe+0x5360c0,0x42bc60,0,0x3d39b0);
   }else{
    node(l,Exe+0x535128,0x42bc60,0,0x3acab0);
    picture(l);
   }
  }
  number(Armor,.75f);
  // A stock color wrapper may precede either visual member.
  const uint32_t wrap=leaf(FadeFrame)-0x20,object=0x40000,type=0x41000;
  node(wrap,0x82000,0x42c240,leaf(FadeFrame),0xd2ab0);
  memory[transform(FadeFrame)+8]=wrap; memory[wrap+8]=object;memory[object]=type;
  memory[type+0x40]=Exe+0x3c2190;memory[type+0x44]=Exe+0x2b5900;
  memory[type+0x4c]=Exe+0x3c21f0;memory[type+0x50]=Exe+0x3c22c0;
 }
 hudvehicle::ArmorPanel inspect(){
  return hudvehicle::inspectArmorPanel(Root,Exe,parent,Armor,*this);
 }
};
inline void run(){
 using M=Memory;
 for(bool mirror:{false,true}){
  M m(mirror);
  const auto proof=m.inspect();
  const int side=mirror?-1:1;
  assert(proof.side==side&&proof.count==4);
  for(auto member:{M::Frame,M::FadeFrame,M::Fill,M::Counter})assert(proof.sideFor(M::transform(member))==side);
  for(auto member:{M::TopIcon,M::Opposite})assert(!proof.sideFor(M::transform(member)));
  assert(proof.members[0].bounds.x==(mirror?-351.f:284.f));
  assert(m.healthReads==1); // A live value is checked once, not retained as geometry.
 }
 {M m;m.number(M::leaf(M::Counter)-0xc,0.f);
  const auto proof=m.inspect();
  assert(proof.count==3&&proof.sideFor(M::transform(M::Fill))==1&&!proof.sideFor(M::transform(M::Counter)));
 }
 {M m;m.number(0x11000+0x14,0.f);assert(!m.inspect().count);}
 {M m;m.memory[M::leaf(M::Fill)+0x88]=M::Armor+4;assert(!m.inspect().count);}
 {M m;m.memory[M::leaf(M::Fill)+0x74]=4;assert(!m.inspect().count);}
 {M m;m.memory[M::leaf(M::Fill)+0x1c]=M::Armor;assert(!m.inspect().count);}
 {M m;m.number(M::transform(M::Fill)+0x10,-130);assert(!m.inspect().count);}
 {M m;m.number(M::transform(M::Frame)+0x10,-90);assert(!m.inspect().count);}
 {M m;m.number(M::transform(M::FadeFrame)+0xc,655);assert(!m.inspect().count);}
 {M m;m.changing=M::transform(M::Fill)+0x10;assert(!m.inspect().count);}
 {M m;m.memory[M::transform(M::Opposite)+4]=M::transform(M::TopIcon);assert(!m.inspect().count);}
}
}
