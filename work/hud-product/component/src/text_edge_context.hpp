#pragma once
#include "text_edge_effect.hpp"
#include "text_edge_native_verify.hpp"
#include <cstdint>

// Value-only proof at the current native Transform hook. Native 82D790
// follows context+0 and dispatches an active effect at context+4. Prove each
// active effect has the native color-only Text/Picture methods and the entry
// context is fully opaque; no callbacks or cross-frame cache are used.
namespace hudtextedge {
enum class ContextReject:uint32_t {None,Frame,EntryRead,EntryPointer,AlphaRead,AlphaValue,Address,Capacity,Cycle,LinkRead,EffectRead,Effect,EntryRecheckRead,EntryChanged,AlphaRecheckRead,AlphaChanged,LinkRecheckRead,LinkChanged,EffectRecheckRead,EffectChanged,NativeColorCode};
struct ContextProof {bool clear=false;unsigned count=0;ContextReject reason=ContextReject::None;uint32_t node=0,observed=0,expected=0;};
namespace context_detail {
enum class Alpha { Opaque, Multiplier };

// Both context proofs follow the same native links. The caller supplies the
// effect-specific reads, their recheck, and the matching native-code proof.
template<class EffectStamp,class Read,class Capture,class Verify,class VerifyCode>
ContextProof inspect(uint32_t frame,Read& read,Alpha alphaPolicy,Capture capture,Verify verifyEffect,VerifyCode verifyCode)noexcept {
 ContextProof out;enum {Capacity=32};
 auto fail=[&](ContextReject reason,uint32_t node=0,uint32_t observed=0,uint32_t expected=0)noexcept {out.reason=reason;out.node=node;out.observed=observed;out.expected=expected;return out;};
 if(!frame||frame>UINT32_MAX-0x1b)return fail(ContextReject::Frame,frame);
 uint32_t first=0,ctx=0,alpha=0;
 if(!read(frame+0x18,first))return fail(ContextReject::EntryRead,frame+0x18);
 if(!first||first>UINT32_MAX-0xf)return fail(ContextReject::EntryPointer,frame+0x18,first);
 if(!read(first+0xc,alpha))return fail(ContextReject::AlphaRead,first+0xc);
 // An alpha multiplier in [0,1] cannot move a rectangle. Position-only
 // callers do not use this proof to infer visibility or opacity.
 if(alpha!=0x3f800000&&(alphaPolicy==Alpha::Opaque||alpha>0x3f800000u))
  return fail(ContextReject::AlphaValue,first+0xc,alpha,0x3f800000);
 struct Node {uint32_t address,next,effect;EffectStamp stamp;};Node nodes[Capacity];ctx=first;bool usesEffect=false;
 while(ctx){
  if(ctx>UINT32_MAX-7)return fail(ContextReject::Address,ctx);
  if(out.count==Capacity)return fail(ContextReject::Capacity,ctx);
  for(unsigned i=0;i<out.count;++i)if(nodes[i].address==ctx)return fail(ContextReject::Cycle,ctx);
  uint32_t next=0,effect=0;if(!read(ctx,next))return fail(ContextReject::LinkRead,ctx);
  if(!read(ctx+4,effect))return fail(ContextReject::EffectRead,ctx+4);
  EffectStamp stamp{};
  if(effect&&!capture(effect,stamp))return fail(ContextReject::Effect,ctx+4,effect);
  if(effect)usesEffect=true;
  nodes[out.count++]={ctx,next,effect,stamp};ctx=next;
 }
 uint32_t verify=0;
 if(!read(frame+0x18,verify))return fail(ContextReject::EntryRecheckRead,frame+0x18);
 if(verify!=first)return fail(ContextReject::EntryChanged,frame+0x18,verify,first);
 if(!read(first+0xc,verify))return fail(ContextReject::AlphaRecheckRead,first+0xc);
 if(verify!=alpha)return fail(ContextReject::AlphaChanged,first+0xc,verify,alpha);
 for(unsigned i=0;i<out.count;++i){uint32_t effect=0;
  if(!read(nodes[i].address,verify))return fail(ContextReject::LinkRecheckRead,nodes[i].address);
  if(verify!=nodes[i].next)return fail(ContextReject::LinkChanged,nodes[i].address,verify,nodes[i].next);
  if(!read(nodes[i].address+4,effect))return fail(ContextReject::EffectRecheckRead,nodes[i].address+4);
  if(effect!=nodes[i].effect)return fail(ContextReject::EffectChanged,nodes[i].address+4,effect,nodes[i].effect);
  if(effect&&!verifyEffect(nodes[i].stamp))return fail(ContextReject::EffectChanged,effect);
 }
 if(usesEffect&&!verifyCode())return fail(ContextReject::NativeColorCode);
 out.clear=true;return out;
}
}

template<class Read> ContextProof inspectContext(uint32_t frame,Read& read,uint32_t exe=0,bool coordinateOnly=false)noexcept {
 using context_detail::Alpha;
 return context_detail::inspect<ColorEffectStamp>(frame,read,coordinateOnly?Alpha::Multiplier:Alpha::Opaque,
  [&](uint32_t effect,ColorEffectStamp& stamp)noexcept {return captureColorEffect(effect,exe,read,stamp);},
  [&](const ColorEffectStamp& stamp)noexcept {return verifyColorEffect(stamp,read);},
  [&]()noexcept {return verifyNativeColorCode(exe,read);});
}
}
