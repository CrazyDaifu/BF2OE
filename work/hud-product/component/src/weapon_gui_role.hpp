#pragma once
#include <cstdint>
namespace hudanchor {
// Exact baseline f34587e6...1f0c, PE32/i386. Manager+130 owns the 2B0-byte
// GUI-state object (75711F -> ctor78C560), distinct from controller+12C.
// Its vptr931C18/+4=789480 registers this+A0 as the native GuiIndex integer.
// Return an address only; native selection, cached show alpha and fades remain
// engine-owned. The final reads reject a changed manager/model in this call.
template<class Read> uint32_t readWeaponGuiSelector(uint32_t exe,Read& read,bool* readFault=nullptr)noexcept {
 if(readFault)*readFault=false;
 if(!exe||exe>UINT32_MAX-0x610893u)return 0;
 auto word=[&](uint32_t p,uint32_t& value){if(read(p,value))return true;if(readFault)*readFault=true;return false;};
 uint32_t manager=0,model=0,v=0,again=0,value=0;
 if(!word(exe+0x610890u,manager)||!manager||manager>UINT32_MAX-0x133u||
    !word(manager,v)||v!=exe+0x526130u||!word(manager+0x130u,model)||!model||model>UINT32_MAX-0xa3u||
    !word(model,v)||v!=exe+0x531c18u||!word(v+4u,value)||value!=exe+0x389480u||
    !word(model+0xa0u,value))return 0;
 if(!word(exe+0x610890u,again)||again!=manager||!word(manager,v)||v!=exe+0x526130u||
    !word(manager+0x130u,again)||again!=model||!word(model,v)||v!=exe+0x531c18u)return 0;
 return model+0xa0u;
}
// setNodeLogicShowVariable EQUAL builds three objects: Equal9328C0
// with operands+8/+C, VariableInt94B050 with its integer address+8, and
// LiteralInt94AFC8 with its signed integer+8. Either operand order is valid.
// Actual value readers are virtual+5C: 82E6B0 compares both numeric operands,
// 82DAC0 loads [[this+8]], and 82D9C0 loads [this+8]. +70 is only the setter.
// OR932938 joins two native predicates in the same operand slots. Accept
// the complete disjunction only if every leaf compares this live GuiIndex.
// Show alpha and comparison evaluation remain owned by the engine.
template<class Read> bool isWeaponGuiPredicate(uint32_t predicate,uint32_t selector,uint32_t exe,
 Read& read,bool* readFault=nullptr)noexcept {
 if(readFault)*readFault=false;
 if(!exe||exe>UINT32_MAX-0x610893u||!selector||selector>UINT32_MAX-3u||
    !predicate||predicate>UINT32_MAX-15u)return false;
 auto word=[&](uint32_t p,uint32_t& value){if(read(p,value))return true;if(readFault)*readFault=true;return false;};
 constexpr unsigned limit=64;
 uint32_t pending[limit],seen[limit];unsigned remaining=1,visited=0;
 pending[0]=predicate;
 while(remaining){
  const uint32_t node=pending[--remaining];
  if(!node||node>UINT32_MAX-15u||visited==limit)return false;
  for(unsigned i=0;i<visited;++i)if(seen[i]==node)return false;
  seen[visited++]=node;
  uint32_t type=0,get=0,left=0,right=0;
  if(!word(node,type))return false;
  const bool disjunction=type==exe+0x532938u;
  if(!disjunction&&type!=exe+0x5328c0u)return false;
  if(!word(type+0x5cu,get)||get!=exe+(disjunction?0x42e7f0u:0x42e6b0u)||
     !word(node+8u,left)||!word(node+12u,right)||!left||!right||left==right||
     left==node||right==node)return false;
  if(disjunction){
   if(remaining>limit-2)return false;
   pending[remaining++]=right;
   pending[remaining++]=left;
   continue;
  }
  if(left>UINT32_MAX-11u||right>UINT32_MAX-11u)return false;
  uint32_t leftType=0,rightType=0;
  if(!word(left,leftType)||!word(right,rightType))return false;
  uint32_t variable=0,literal=0;
  if(leftType==exe+0x54b050u&&rightType==exe+0x54afc8u){variable=left;literal=right;}
  else if(rightType==exe+0x54b050u&&leftType==exe+0x54afc8u){variable=right;literal=left;}
  else return false;
  uint32_t bound=0,constant=0;
  if(!word(exe+0x54b050u+0x5cu,get)||get!=exe+0x42dac0u||
     !word(exe+0x54afc8u+0x5cu,get)||get!=exe+0x42d9c0u||
     !word(variable+8u,bound)||bound!=selector||!word(literal+8u,constant))return false;
 }
 // The caller may have acquired its selector at an outer HUD entry. Resolve
 // its native owner again rather than trusting that saved address indefinitely.
 return readWeaponGuiSelector(exe,read,readFault)==selector;
}
}
