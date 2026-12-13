#pragma once
#include <cstdint>
#include "split_scope_receipt.hpp"
namespace hudlayout {
// Reporting only. The observed Transform stack is NOT the complete parent tree:
// Split traversal is captured separately. Never use these records as anchor admission.
struct Scope {uint32_t node=0,vptr=0,rect[4]{};uint64_t serial=0;bool readable=false;};
struct Interval {uint32_t first=0,count=0,depth=0;Scope scopes[32]{};uint32_t words[6][11]{};bool readable=false;uint32_t splitCount=0,splitIndex[32]{};};
struct Receipt {
 uint64_t generation=0;uint32_t quad=0,covered=0,size=0;bool complete=false,uploaded=false,verticesComplete=false;
 Interval intervals[512]{};SplitFrame splits[256]{};uint32_t splitSize=0;
 template<class Core,class Read> void observe(uint64_t gen,uint32_t q,uint32_t count,uint32_t delta,
     const Core& state,const uint64_t* serials,uint32_t exe,Read& read,const SplitStack* split=nullptr)noexcept {
  if(count<delta||(delta!=3&&delta!=6))return;
  const uint32_t first=count-delta;
  if(!first){generation=gen;quad=q;covered=size=splitSize=0;complete=verticesComplete=true;uploaded=false;}
  if(generation!=gen||quad!=q||covered!=first){complete=verticesComplete=false;uploaded=false;return;}
  covered=count;uploaded=false;
  if(size==512){complete=verticesComplete=false;return;}
  auto& a=intervals[size++];a=Interval{};a.first=first;a.count=delta;a.depth=state.depth;
  a.readable=state.depth<=32&&!state.invalid&&!state.stopped;
  for(unsigned i=0;i<state.depth&&i<32;++i){auto& s=a.scopes[i];s.node=state.frames[i].node;s.serial=serials[i];
   uint32_t draw=0;
   // The paired 82D340 body itself reads this common rectangle prefix.
   // Base Transform (including 94AEB0) need not carry a named-class vptr.
   s.readable=s.node&&s.node<=UINT32_MAX-0x1b&&read(s.node,s.vptr)&&
      (s.vptr==exe+0x535ec8||s.vptr==exe+0x530188||
       (s.vptr&&s.vptr<=UINT32_MAX-0x54&&read(s.vptr+0x54,draw)&&draw==exe+0x42d340));
   for(unsigned j=0;j<4&&s.readable;++j)s.readable=read(s.node+0xc+4*j,s.rect[j]);
   a.readable=a.readable&&s.readable;
  }
  for(unsigned i=0;i<delta;++i)for(unsigned j=0;j<11;++j){const uint64_t address=uint64_t(q)+0x64+uint64_t(first+i)*44+j*4;
   if(address>UINT32_MAX||!read(uint32_t(address),a.words[i][j])){a.readable=false;verticesComplete=false;}
  }
  if(split){a.splitCount=split->depth;if(split->fault||split->overflow)a.readable=false;
   for(unsigned i=0;i<split->depth;++i){const auto& f=split->frames[i];unsigned j=0;
    for(;j<splitSize;++j)if(splits[j].serial==f.serial)break;
    if(j==splitSize){if(splitSize==256){a.readable=false;a.splitCount=i;break;}splits[splitSize++]=f;}
    a.splitIndex[i]=j;a.readable=a.readable&&f.readable;
   }
  }
  complete=complete&&a.readable;
 }
 template<class Read> void verify(uint64_t gen,uint32_t q,uint32_t count,bool successfulLock,Read& read)noexcept {
  // Unknown ancestor metadata does not invalidate independently read vertex words.
  // complete remains the stronger attribution status; neither flag admits a draw.
  uploaded=false;if(!successfulLock||!verticesComplete||generation!=gen||quad!=q||covered!=count)return;
  for(unsigned k=0;k<size;++k){const auto& a=intervals[k];for(unsigned i=0;i<a.count;++i)for(unsigned j=0;j<11;++j){
   const uint64_t address=uint64_t(q)+0x64+uint64_t(a.first+i)*44+j*4;uint32_t word=0;
   if(address>UINT32_MAX||!read(uint32_t(address),word)||word!=a.words[i][j])return;
  }}uploaded=true;
 }
 bool matches(uint64_t gen,uint32_t q,uint32_t count)const noexcept{return generation==gen&&quad==q&&covered==count;}
};
}
