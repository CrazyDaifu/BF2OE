#pragma once
#include "wide_picture_guard_native.hpp"
#include <cstdint>

// Value-only observation of one ShowFade refusal. Never grants placement,
// calls game code, reads resource names, or asserts final draw/visibility.
// Captured effect wrappers are possible members of the same scanned group;
// without ancestry they are not claimed to be active under this Show.
namespace widefade {
enum class Status : uint32_t { NotCaptured, Complete, Invalid, ReadFailure, Changed, Truncated };
struct Effect {
 uint32_t wrapper=0, wrapperVptr=0, wrapperDraw=0, wrapperCallback=0;
 uint32_t object=0, vptr=0, slots[4]{};
};
struct Evidence {
 enum { Capacity=16 };
 Status status=Status::NotCaptured;
 uint32_t show=0,showVptr=0,alpha=0,predicate=0,predicateVptr=0,predicateMethod=0;
 uint32_t effectsSeen=0,effectsStored=0,failedAddress=0;
 Effect effects[Capacity]{};
};

// Call only for an already selected, bounded ShowFade refusal while the
// original Recorder is still live. The budget is caller-owned; a zero budget
// performs no reads. At most 16 wrappers and 312 32-bit reads are attempted.
// If anything changes or is unreadable the partial evidence remains marked.
template<class Read> bool capture(const widepicture::Recorder& rec,uint32_t exe,
                                  unsigned& budget,Read& read,Evidence& out)noexcept {
 out=Evidence{};
 if(!budget)return false;
 --budget;
 if(!rec.active||!rec.valid||!rec.geometryNode||!rec.witness.node||
    rec.evidence.reason!=widepicture::Reject::ShowFade||!exe||exe>UINT32_MAX-0x435df0u||
    rec.size>widepicture::Recorder::Capacity){out.status=Status::Invalid;return true;}
 const widepicture::Snap* show=nullptr;
 for(unsigned i=0;i<rec.size;++i)if(rec.nodes[i].node==rec.evidence.node&&rec.nodes[i].draw==exe+0x435df0u){show=&rec.nodes[i];break;}
 if(!show||show->node>UINT32_MAX-0x17u||!show->vptr||show->vptr>UINT32_MAX-0x5fu){out.status=Status::Invalid;return true;}
 out.show=show->node;out.showVptr=show->vptr;out.alpha=show->words[0];
 auto get=[&](uint32_t addr,uint32_t& value)noexcept {
  if(read(addr,value))return true;
  if(out.status==Status::NotCaptured){out.status=Status::ReadFailure;out.failedAddress=addr;}
  return false;
 };
 auto equal=[&](uint32_t addr,uint32_t expected)noexcept {
  uint32_t value=0;if(!get(addr,value))return false;
  if(value==expected)return true;
  if(out.status==Status::NotCaptured){out.status=Status::Changed;out.failedAddress=addr;}
  return false;
 };
 if(!equal(show->node,show->vptr)||!equal(show->vptr+0x54,show->draw)||
    !equal(show->node+0x14,out.alpha)||!get(show->node+8,out.predicate))return true;
 if(out.predicate){
  if(out.predicate>UINT32_MAX-3u||!get(out.predicate,out.predicateVptr))return true;
  if(!out.predicateVptr||out.predicateVptr>UINT32_MAX-0x5fu){out.status=Status::Invalid;return true;}
  if(!get(out.predicateVptr+0x5c,out.predicateMethod))return true;
 }
 for(unsigned i=0;i<rec.size;++i){const auto& snap=rec.nodes[i];
  if(snap.draw!=exe+0x42c4e0u)continue;
  ++out.effectsSeen;
  if(out.effectsStored==Evidence::Capacity){out.status=Status::Truncated;break;}
  if(!snap.node||snap.node>UINT32_MAX-11u||!snap.vptr||snap.vptr>UINT32_MAX-0x6bu||snap.child>UINT32_MAX-3u){out.status=Status::Invalid;return true;}
  auto& e=out.effects[out.effectsStored++];e.wrapper=snap.node;e.wrapperVptr=snap.vptr;
  e.wrapperDraw=snap.draw;e.wrapperCallback=snap.callback;e.object=snap.child;
  if(!equal(e.wrapper,e.wrapperVptr)||!equal(e.wrapperVptr+0x54,e.wrapperDraw)||
     !equal(e.wrapperVptr+0x68,e.wrapperCallback)||!equal(e.wrapper+8,e.object))return true;
  if(!e.object)continue;
  if(!get(e.object,e.vptr))return true;
  if(!e.vptr||e.vptr>UINT32_MAX-0x53u){out.status=Status::Invalid;return true;}
  // The relevant Text/Picture callbacks are +4c/+50, not +48/+4c.
  static constexpr uint32_t offsets[4]={0x40u,0x44u,0x4cu,0x50u};
  for(unsigned j=0;j<4;++j)if(!get(e.vptr+offsets[j],e.slots[j]))return true;
 }
 if(out.status==Status::Truncated)return true;
 if(!equal(show->node,show->vptr)||!equal(show->vptr+0x54,show->draw)||
    !equal(show->node+0x14,out.alpha)||!equal(show->node+8,out.predicate))return true;
 if(out.predicate&&(!equal(out.predicate,out.predicateVptr)||
    !equal(out.predicateVptr+0x5c,out.predicateMethod)))return true;
 for(unsigned i=0;i<out.effectsStored;++i){const auto& e=out.effects[i];
  if(!equal(e.wrapper,e.wrapperVptr)||!equal(e.wrapperVptr+0x54,e.wrapperDraw)||
     !equal(e.wrapperVptr+0x68,e.wrapperCallback)||!equal(e.wrapper+8,e.object))return true;
  if(!e.object)continue;
  if(!equal(e.object,e.vptr))return true;
  static constexpr uint32_t offsets[4]={0x40u,0x44u,0x4cu,0x50u};
  for(unsigned j=0;j<4;++j)if(!equal(e.vptr+offsets[j],e.slots[j]))return true;
 }
 out.status=Status::Complete;return true;
}
}
