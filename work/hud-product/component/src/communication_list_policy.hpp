#pragma once
#include "math/group_edge_anchor.hpp"
namespace hudanchor {
enum class CommunicationFailure : uint32_t {
 None, Address, NodeType, Draw, Callback, Manager, ManagerType, Controller,
 ControllerType, Model, ModelType, Binding, Selection, Scrollbar, ScrollOffset,
 EventCallback, Color, BackgroundAlpha, BorderAlpha, Consumer
};
// First failed existing read only. No extra engine access is needed to explain
// why a correctly scoped List was rejected by the layout policy.
struct CommunicationEvidence {
 CommunicationFailure reason=CommunicationFailure::None;
 uint32_t address=0,observed=0,expected=0;bool readable=false;
};
// Exact stock 1.5 communication-model identity. This is the live model selected
// by setListNodeData(3), not a List name or a MOD-specific coordinate pattern.
// Reads only: native getters, input callbacks and row/scroll state stay native.
template<class Read> bool communicationList(uint32_t node,uint32_t exe,Read& read,CommunicationEvidence* evidence=nullptr)noexcept {
 if(evidence)*evidence={};
 auto fail=[&](CommunicationFailure reason,uint32_t address,uint32_t observed,uint32_t expected,bool readable){
  if(evidence)*evidence={reason,address,observed,expected,readable};return false;
 };
 if(!node||node>UINT32_MAX-0xfbu||exe>UINT32_MAX-0x610893u)
  return fail(CommunicationFailure::Address,node,0,0,false);
 auto check=[&](uint32_t address,uint32_t expected,uint32_t mask,CommunicationFailure reason){
  uint32_t word=0;if(!read(address,word))return fail(reason,address,0,expected,false);
  return (word&mask)==expected||fail(reason,address,word,expected,true);
 };
 auto pointer=[&](uint32_t address,uint32_t span,uint32_t& value,CommunicationFailure reason){
  if(!read(address,value))return fail(reason,address,0,0,false);
  return (value&&value<=UINT32_MAX-span)||fail(reason,address,value,0,true);
 };
 const uint32_t v=exe+0x538418u;uint32_t manager=0,controller=0,model=0,word=0;
 if(!check(node,v,UINT32_MAX,CommunicationFailure::NodeType)||
    !check(v+0x54u,exe+0x42bc60u,UINT32_MAX,CommunicationFailure::Draw)||
    !check(v+0x68u,exe+0x3c5c80u,UINT32_MAX,CommunicationFailure::Callback)||
    !pointer(exe+0x610890u,0x147u,manager,CommunicationFailure::Manager)||
    !check(manager,exe+0x526130u,UINT32_MAX,CommunicationFailure::ManagerType)||
    !pointer(manager+0x144u,0x7bu,controller,CommunicationFailure::Controller)||
    !check(controller,exe+0x5339d8u,UINT32_MAX,CommunicationFailure::ControllerType)||
    !pointer(controller+0x78u,0x23u,model,CommunicationFailure::Model)||
    !check(model,exe+0x536880u,UINT32_MAX,CommunicationFailure::ModelType)||
    !check(node+0x14u,model,UINT32_MAX,CommunicationFailure::Binding)||
    !check(model+0x10u,node,UINT32_MAX,CommunicationFailure::Consumer))return false;
 // Native binding 7CDD70 sets model+10 to the last consumer. Shared Lists are
 // drawable, but keep the existing consumer restriction until their input
 // context/focus contract is established; a draw-only proof cannot widen it.
 // The last createList parameter gates row selection. Model+21 disables the
 // rendered scrollbar; +F8 is its stored offset, not the mouse-strip width.
 // Finite +F8, including the observed 1.0, translates with parent X in both
 // draw and mouse-strip coordinates. It does not enable input: +24's default
 // width is 4 even at +F8==0. Retain the same Data3/input-category gates without
 // claiming complete input interception or a zero-width mouse strip.
 if(!check(node+0x94u,0,255u,CommunicationFailure::Selection)||
    !check(model+0x20u,0,0xff00u,CommunicationFailure::Scrollbar))return false;
 if(!read(node+0xf8u,word))return fail(CommunicationFailure::ScrollOffset,node+0xf8u,0,0,false);
 if((word&0x7f800000u)==0x7f800000u)return fail(CommunicationFailure::ScrollOffset,node+0xf8u,word,0,true);
 for(uint32_t offset=0x48u;offset<=0x54u;offset+=4u)
  if(!check(node+offset,0,UINT32_MAX,CommunicationFailure::EventCallback))return false;
 // Default transparent background/border. An opaque/custom frame makes WH
 // occupied geometry again, so it cannot borrow the stream-origin policy.
 for(uint32_t offset=0xa8u;offset<=0xc4u;offset+=4u){
  if(!read(node+offset,word))return fail(CommunicationFailure::Color,node+offset,0,0,false);
  if((word&0x7f800000u)==0x7f800000u)return fail(CommunicationFailure::Color,node+offset,word,0,true);
  if((offset==0xb4u||offset==0xc4u)&&(word&0x7fffffffu))
   return fail(offset==0xb4u?CommunicationFailure::BackgroundAlpha:CommunicationFailure::BorderAlpha,node+offset,word,0,true);
 }
 return true;
}
// A proven communication stream uses WH as wrap/clip capacity. These dimensions
// are validated and preserved, never replaced with synthetic compact bounds.
// Only its near-left authored origin has edge authority. Existing overscan and
// centered/right custom placements retain their authored positions.
inline int communicationOriginSide(float x,float y,float w,float h)noexcept {
 if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||
    !(w>0&&h>0)||!std::isfinite(x+w)||!std::isfinite(y+h))return 0;
 return x>=-400.f&&x<=-360.f?-1:0;
}
inline Result chooseCommunicationOrigin(float x,float y,float w,float h,float width,float height)noexcept {
 if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||
    !(w>0&&h>0)||!std::isfinite(x+w)||!std::isfinite(y+h))return {0,0,Reason::Invalid};
 if(x< -400.f||x>400.f)return {0,0,Reason::ManualOrOverscan};
 if(!communicationOriginSide(x,y,w,h))return {0,0,Reason::NotNearEdge};
 Bf2oeHudLayout::Canvas canvas;
 if(!Bf2oeHudLayout::ViewportCanvas(width,height,0,0,canvas))return {0,0,Reason::Invalid};
 const float delta=float(Bf2oeHudLayout::EdgeNdcOffset(canvas));
 return delta>0?Result{-1,-delta,Reason::Edge}:Result{0,0,Reason::NotNearEdge};
}
}


