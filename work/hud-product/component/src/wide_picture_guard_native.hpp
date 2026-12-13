#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include "../../../native/widescreen_hud/layout_policy.hpp"
#include "wide_picture_effect.hpp"
#include "wide_picture_native_verify.hpp"
#include "predicate_proof.hpp"
#include "partial_alpha_contract.hpp"

// One current complete native traversal. No MOD/node names,
// texture reads, hashes or prior-frame history. A fully transparent texture is
// an explicit false-positive: rectangle reachability is not final visibility.
namespace widepicture {
// Diagnostic-only first refusal. This data never grants placement authority.
// Observed is meaningful only when readable is true.
enum class Reject : uint32_t { None, SnapshotLimit, SplitCallbackRead, SplitCallback,
 ContextRead, NoWitness, LeafLimit, WeaponGui, Flow, FullCanvas, GroupSide,
 ClosureRead, ClosureChanged, ShowFade, ActiveEffect, UnknownDraw,
 PictureRead, PictureChanged, PictureEmpty, PictureCenter, PictureAngleBinding,
 PictureAngle, PictureExtra, Topology, ColorCapacity, ColorProof, ColorCode,
 ColorChanged, UnsupportedColorLeaf };
enum class Stage : uint32_t { None, Traversal, Picture, Closure, Prerequisite };
struct Evidence {
 Reject reason=Reject::None;Stage stage=Stage::None;
 uint32_t node=0,vptr=0,draw=0,address=0,expected=0,observed=0;
 bool readable=false;
};
struct Snap {
 uint32_t node,vptr,draw,sibling,child,callback;
 uint32_t words[4]; // Transform local floats / Show alpha
};
struct Witness {
 uint32_t node=0,drawable=0,centerFlag=0,anglePtr=0,angle=0,extra=0;
 int side=0;
};
struct Recorder {
 // Bound closure work and stack use. Large trees remain on the old path.
 enum { Capacity=128,MaxEffects=16 };
 struct EffectSnapshot {uint32_t wrapper;ColorEffectStamp stamp;};
 Snap nodes[Capacity];unsigned size=0;bool active=false,valid=true;
 EffectSnapshot effects[MaxEffects];unsigned effectCount=0;
 double half=0;int corner=0,geometrySide=0;uint32_t geometryNode=0;Witness witness{};
 Evidence evidence{};bool captureEvidence=true;
 void reject(Reject reason,Stage stage,uint32_t node=0,uint32_t vptr=0,uint32_t draw=0,
             uint32_t address=0,uint32_t expected=0,uint32_t observed=0,bool readable=false) noexcept {
  if(!captureEvidence||evidence.reason!=Reject::None)return;
  evidence={reason,stage,node,vptr,draw,address,expected,observed,readable};
 }
 bool start(float width,float height,int side) noexcept {
  if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||(side!=-1&&side!=1))return false;
  const double h=Bf2oeHudLayout::CenteredHalfWidth(width,height);if(!std::isfinite(h)||h<=400)return false;
  half=h;corner=side;active=true;return true;
 }
 void add(uint32_t node,uint32_t vptr,uint32_t draw,uint32_t sibling,uint32_t child,uint32_t callback,const uint32_t* words) noexcept {
  if(!active||!valid)return;if(size==Capacity){reject(Reject::SnapshotLimit,Stage::Traversal,node,vptr,draw);valid=false;return;}auto& s=nodes[size++];s.node=node;s.vptr=vptr;s.draw=draw;s.sibling=sibling;s.child=child;s.callback=callback;
  if(words)std::memcpy(s.words,words,sizeof s.words);else std::memset(s.words,0,sizeof s.words);
 }
 template<class Read> void effect(uint32_t node,uint32_t object,uint32_t exe,Read& read)noexcept {
  if(!active||!valid||!object)return;
  if(effectCount==MaxEffects){reject(Reject::ColorCapacity,Stage::Traversal,node);valid=false;return;}
  ColorEffectStamp stamp{};if(!captureColorEffect(object,exe,read,stamp)){
   reject(Reject::ColorProof,Stage::Traversal,node,0,0,node+8,0,object,true);valid=false;return;}
  effects[effectCount++]={node,stamp};
 }
 template<class Read> void picture(uint32_t node,float x,float y,float w,float h,Read& read)noexcept {
  if(!active||!valid||witness.node||node>UINT32_MAX-0x3f||!std::isfinite(x)||!std::isfinite(y)||
     !std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0)return;
  const float right=x+w,bottom=y+h;if(!std::isfinite(right)||!std::isfinite(bottom)||y< -300||bottom>300)return;
  // Entire rectangle is in the physical viewport but beyond the original
  // canvas; exactly one full edge shift makes it leave that viewport.
  if(corner>0?!(x>400&&right<=half):!(right< -400&&x>=-half))return;
  if(!geometryNode){geometryNode=node;geometrySide=corner;}
  Witness v;v.node=node;v.side=corner;
  auto get=[&](uint32_t address,uint32_t& out)noexcept {const bool ok=read(address,out);if(!ok)reject(Reject::PictureRead,Stage::Picture,node,0,0,address,0,0,false);return ok;};
  if(!get(node+8,v.drawable))return;
  if(!v.drawable){reject(Reject::PictureEmpty,Stage::Picture,node,0,0,node+8,1,0,true);return;}
  if(!get(node+0xc,v.centerFlag))return;
  if(v.centerFlag&255){reject(Reject::PictureCenter,Stage::Picture,node,0,0,node+0xc,0,v.centerFlag,true);return;}
  if(!get(node+0x1c,v.anglePtr))return;
  if(v.anglePtr!=node+0x20){reject(Reject::PictureAngleBinding,Stage::Picture,node,0,0,node+0x1c,node+0x20,v.anglePtr,true);return;}
  if(!get(node+0x24,v.angle))return;
  if(v.angle){reject(Reject::PictureAngle,Stage::Picture,node,0,0,node+0x24,0,v.angle,true);return;}
  if(!get(node+0x3c,v.extra))return;
  if(v.extra&255){reject(Reject::PictureExtra,Stage::Picture,node,0,0,node+0x3c,0,v.extra,true);return;}
  // An earlier geometry candidate may have failed while a later candidate
  // is usable. Report the refusal of the final proof, not that stale attempt.
  if(evidence.stage==Stage::Picture)evidence={};
  witness=v;
 }
 template<class Read> int finish(uint32_t exe,Read& read,bool hasBar=false,bool unsupportedColorLeaf=false,bool allowPartial=true)noexcept {
  if(!active||!valid)return 0;
  if(!witness.node){reject(Reject::NoWitness,Stage::Prerequisite);return 0;}
  if(effectCount&&unsupportedColorLeaf){reject(Reject::UnsupportedColorLeaf,Stage::Prerequisite);return 0;}
  bool partial=false;unsigned partialCount=0;uint32_t firstPartial=0;
  for(unsigned i=0;i<size;++i)if(nodes[i].draw==exe+0x435df0u){float a=0;std::memcpy(&a,&nodes[i].words[0],4);
   if(!std::isfinite(a))return 0;
   if(a>0.f&&a<1.f){partial=true;if(!firstPartial)firstPartial=nodes[i].node;if(++partialCount>4){reject(Reject::ShowFade,Stage::Closure,nodes[i].node);return 0;}}}
  if(partial&&allowPartial&&(unsupportedColorLeaf||!partialalpha::verifyPartialCode(exe,hasBar,read))){reject(Reject::ShowFade,Stage::Prerequisite,firstPartial);return 0;}
  partialalpha::Effect conditional[MaxEffects];unsigned conditionalCount=0;
  auto match=[&](uint32_t address,uint32_t expected,const Snap& s)noexcept {
   uint32_t value=0;const bool ok=read(address,value);
   if(!ok||value!=expected){reject(ok?Reject::ClosureChanged:Reject::ClosureRead,Stage::Closure,s.node,s.vptr,s.draw,address,expected,value,ok);return false;}
   return true;
  };
  for(unsigned i=0;i<size;++i){const auto& s=nodes[i];uint32_t value=0;
   if(!match(s.node,s.vptr,s)||!match(s.vptr+0x54,s.draw,s)||!match(s.node+4,s.sibling,s))return 0;
   if(s.draw==exe+0x4358f0||s.draw==exe+0x42d340){
    if(!match(s.node+8,s.child,s)||!match(s.vptr+0x68,exe+0xd2ab0,s))return 0;
    if(s.draw==exe+0x42d340)for(unsigned j=0;j<4;++j)if(!match(s.node+0xc+4*j,s.words[j],s))return 0;
   }else if(s.draw==exe+0x435df0){
    if(!match(s.node+0x14,s.words[0],s))return 0;value=s.words[0];float a=0;std::memcpy(&a,&value,4);if(!std::isfinite(a))return 0;
    if(a>0.f&&a<1.f){if(!allowPartial||!s.words[2]||!match(s.node+8,s.words[1],s)||
       (s.words[1]&&!fadepredicate::inspect(s.words[1],exe,read).safe)){
      reject(Reject::ShowFade,Stage::Closure,s.node,s.vptr,s.draw,s.node+0x14,0,value,true);return 0;}}
   }else if(s.draw==exe+0x42c240||s.draw==exe+0x42c4e0){
    if(!match(s.vptr+0x68,exe+0xd2ab0,s)||!match(s.node+8,s.child,s))return 0;
    if(s.draw==exe+0x42c240&&s.child){
     bool found=false;for(unsigned i=0;i<effectCount;++i)if(effects[i].wrapper==s.node&&effects[i].stamp.color.object==s.child){found=true;break;}
     if(!found){reject(Reject::ColorProof,Stage::Closure,s.node,s.vptr,s.draw,s.node+8,0,s.child,true);return 0;}
    }
    if(partial&&s.draw==exe+0x42c4e0&&s.child){
     if(conditionalCount==MaxEffects||!partialalpha::capture(s.child,exe,read,conditional[conditionalCount])){
      reject(Reject::ShowFade,Stage::Closure,s.node,s.vptr,s.draw,s.node+8,0,s.child,true);return 0;}
     ++conditionalCount;
    }
   }else if(s.draw==exe+0x42bc60){if(!match(s.vptr+0x68,s.callback,s))return 0;}
   else {reject(Reject::UnknownDraw,Stage::Closure,s.node,s.vptr,s.draw);return 0;}
  }
  const auto& v=witness;const Snap witnessSnap{v.node,0,0,0,0,0,{0,0,0,0}};
  if(!match(v.node+8,v.drawable,witnessSnap)||!match(v.node+0xc,v.centerFlag,witnessSnap)||
     !match(v.node+0x1c,v.anglePtr,witnessSnap)||!match(v.node+0x24,v.angle,witnessSnap)||
     !match(v.node+0x3c,v.extra,witnessSnap))return 0;
  if(effectCount){
   if(!(hasBar?verifyWideColorBarCode(exe,read):hudtextedge::verifyNativeColorCode(exe,read))){
    reject(Reject::ColorCode,Stage::Closure);return 0;}
   for(unsigned i=0;i<effectCount;++i){uint32_t current=0;
    const bool readable=read(effects[i].wrapper+8,current);
    if(!readable||current!=effects[i].stamp.color.object){
     reject(Reject::ColorChanged,Stage::Closure,effects[i].wrapper,0,0,effects[i].wrapper+8,
            effects[i].stamp.color.object,current,readable);return 0;}
    if(!verifyColorEffect(effects[i].stamp,read)){
     reject(Reject::ColorChanged,Stage::Closure,effects[i].stamp.color.object,effects[i].stamp.color.vptr);return 0;}
   }
  }
  if(partial){
   for(unsigned i=0;i<conditionalCount;++i)if(!partialalpha::recheck(conditional[i],read)){
    reject(Reject::ShowFade,Stage::Closure,conditional[i].object);return 0;}
   // Recheck the Show's captured alpha, predicate identity and the bounded
   // graph after all other object observations. This is still not an atomic
   // engine snapshot and is never used across draws.
   for(unsigned i=0;i<size;++i)if(nodes[i].draw==exe+0x435df0u){float a=0;std::memcpy(&a,&nodes[i].words[0],4);
    if(a>0.f&&a<1.f){if(!match(nodes[i].node+0x14,nodes[i].words[0],nodes[i])||
       !match(nodes[i].node+8,nodes[i].words[1],nodes[i])||
       (nodes[i].words[1]&&!fadepredicate::inspect(nodes[i].words[1],exe,read).safe))return 0;}}
   if(!partialalpha::verifyPartialCode(exe,hasBar,read)){reject(Reject::ShowFade,Stage::Closure);return 0;}
  }
  return v.side;
 }
};
}
