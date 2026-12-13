#pragma once
#include "batch_core.hpp"
// Production memory acquisition. All reads are supplied by the DLL's SEH leaf.
// No stored node is dereferenced after scope exit; identities are copied values.
namespace hud_batch {
// A header belongs to one append observation only. It is never retained in a
// frame, receipt or batch, and cannot replace the next callback's fresh reads.
struct ScopeHeader {uint32_t node=0,vptr=0;bool readable=false;};
template<class R> ScopeHeader readScopeHeader(R& r,uint32_t node) {
 ScopeHeader out;out.node=node;out.readable=node&&node<=UINT32_MAX-3&&r(node,out.vptr);return out;
}
// Called only inside the real paired native Transform Draw entry/exit window.
// Node is the currently observed top frame, freshly read on EVERY interval.
// No tick-controller field, Picture singleton, resource name or global-tree claim.
template<class R> bool observedGuiScopeFromHeader(R& r,uint32_t exe,const ScopeHeader& header,uint64_t serial,
                                                 bool activeSameThreadHealthy) {
 uint32_t draw=0;const uint32_t v=header.vptr;
 if(!activeSameThreadHealthy||!serial||!exe||exe>UINT32_MAX-0x535ec8||
    !header.node||header.node>UINT32_MAX-3||!header.readable)return false;
 if(v==exe+0x535ec8)return true;
 // Canonical Map uses the SAME paired Transform Draw (VA82D340). Its distinct
 // vptr must not make its actual GUI emissions non-GUI. No name/field inference.
 return v==exe+0x530188&&r(v+0x54,draw)&&draw==exe+0x42d340;
}
template<class R> bool observedGuiScope(R& r,uint32_t exe,uint32_t node,uint64_t serial,
                                       bool activeSameThreadHealthy) {
 if(!activeSameThreadHealthy||!serial||!exe||exe>UINT32_MAX-0x535ec8)return false;
 return observedGuiScopeFromHeader(r,exe,readScopeHeader(r,node),serial,activeSameThreadHealthy);
}

template<class R> bool owners(R& r,uint32_t exe,uint32_t renderer,Identity& id,uint32_t& render) {
 uint32_t v=0;
 return r(exe+0x610890,id.manager)&&id.manager&&id.manager<=0xffffffffu-0x130&&r(id.manager,v)&&v==exe+0x526130&&
  r(id.manager+0x12c,id.controller)&&id.controller&&id.controller<=0xffffffffu-0x11c&&r(id.controller,v)&&v==exe+0x534078&&
  r(renderer+0x23b970,render)&&render&&render<=0xffffffffu-0xfc&&r(render,v)&&v==renderer+0x1e0468&&
  (id.renderer=render,true)&&r(render+0xc,id.device)&&id.device&&r(render+0xf8,id.cameraToken)&&id.cameraToken&&id.cameraToken<=0xffffffffu-0x3c&&r(id.cameraToken,v)&&v==renderer+0x21c968&&
  r(id.cameraToken+0x34,id.canvasWidthBits)&&r(id.cameraToken+0x38,id.canvasHeightBits)&&r(id.cameraToken+0x18,id.mode);
}
template<class R,class B> bool producerFromHeader(R& r,B& b,uint32_t exe,const ScopeHeader& header,uint64_t serial,Identity& id) {
 const uint32_t node=header.node;
 uint32_t v=0,x=0,y=0,child=0,sibling=0,border=0;
 if(!node||node>0xffffffffu-0x3c||!serial||!header.readable||header.vptr!=exe+0x535ec8||!r(node+0x34,x)||!r(node+0x38,y))return false;
 unsigned hits=0;
 for(uint32_t i=0;i<4;++i){uint32_t field=id.controller+0x10c+4*i;
  if(x==field){++hits;id.fieldIndex=i;id.axis=1;}
  if(y==field){++hits;id.fieldIndex=i;id.axis=2;}}
 if(hits!=1||id.axis!=(id.fieldIndex<2?2u:1u)||!r(node+8,child)||!child||child>0xffffffffu-0x40||!r(child,v)||v!=exe+0x535128||!r(child+4,sibling)||sibling||!b(child+0x3c,border)||border)return false;
 id.producerToken=child;id.scopeSerial=serial;return true;
}
template<class R,class B> bool producer(R& r,B& b,uint32_t exe,uint32_t node,uint64_t serial,Identity& id) {
 if(!node||node>0xffffffffu-0x3c||!serial)return false;
 return producerFromHeader(r,b,exe,readScopeHeader(r,node),serial,id);
}
template<class R,class B> bool quad(R& r,B& b,uint32_t base,uint32_t q,uint32_t& count) {
 uint32_t v=0,skip=0,capture=0,ready=0;
 return q&&q<=0xffffffffu-0x108098u&&r(q,v)&&v==base+0x20b640&&b(q+0x11,skip)&&!skip&&b(q+0x54,capture)&&!capture&&b(q+0x5c,ready)&&ready&&r(q+0x60,count);
}
}
