#pragma once
#include <cstdint>
#include "hud_scene_state.hpp"
#include "math/layout_plan.hpp"
#include "weapon_gui_role.hpp"
#include "tree_layout_bounds.hpp"

namespace hudbackground {
// The carrier only identifies a candidate for inspection. Its horizontal
// extent can be larger than its visible content, especially while animating.
inline bool readBottomCarrier(const float* parent,hudanchor::BottomCarrierGeometry& rect) noexcept {
 return hudanchor::readBottomCarrierGeometry(parent,rect)&&rect.left<400.f&&rect.right>-400.f&&rect.width<800.f;
}
inline bool isBottomCarrier(const float* parent) noexcept {
 hudanchor::BottomCarrierGeometry rect{};
 return readBottomCarrier(parent,rect);
}
inline int cornerSide(const float* parent,const hudanchor::TreeLayout& layout,
                       const hudlayoutplan::Viewport& viewport) noexcept {
 if(!layout.valid||!layout.nativeSplit||!layout.leaves||layout.fullCanvas||layout.flowLeaves||layout.anyWeaponGui)return 0;
 const int side=hudanchor::authoredSide(layout.group,0);
 if(!side)return 0;
 hudanchor::BottomCarrierGeometry rect{};
 if(!readBottomCarrier(parent,rect))return 0;
 const auto& bounds=layout.group.bounds;
 if(rect.cornerSide()==side){
  // Use the same Picture and visibility test as passive corner placement.
  // The menu cannot re-anchor a plate that gameplay would keep in place.
  if(viewport.valid&&viewport.edge>0.f&&hudanchor::clipsAuthoredCornerPlate(layout,
     Bf2oeHudLayout::CenteredHalfWidth(viewport.width,viewport.height),side*viewport.edge))return 0;
  return side;
 }
 if(bounds.top>=150.f&&bounds.bottom<=340.f&&hudanchor::classifyEdge(layout.group).side==side)return side;
 if(bounds.top<240.f||bounds.bottom<280.f||bounds.bottom>310.f||
    bounds.bottom-bounds.top>80.f)return 0;
 return hudanchor::overscanComponentSide(layout.group)==side?side:0;
}
// Both kinds of passive content cross the same native Split/Show boundary.
// The caller proves the predicate's meaning and, separately, geometry.
struct NativeShow {
 uint32_t splitV=0,show=0,next=0,predicate=0;
};
template<class Read> bool readOpaqueShow(uint32_t node,uint32_t exe,Read& read,NativeShow& out)noexcept {
 if(!exe||exe>UINT32_MAX-0x53871fu||!node||node>UINT32_MAX-11u)return false;
 uint32_t draw=0,callback=0,showV=0,alpha=0;
 return read(node,out.splitV)&&out.splitV&&out.splitV<=UINT32_MAX-0x6bu&&
  read(out.splitV+0x54,draw)&&draw==exe+0x4358f0u&&
  read(out.splitV+0x68,callback)&&callback==exe+0xd2ab0u&&
  read(node+8,out.show)&&out.show&&out.show<=UINT32_MAX-0x17u&&
  read(out.show,showV)&&showV==exe+0x5386c8u&&read(showV+0x54,draw)&&draw==exe+0x435df0u&&
  read(out.show+4,out.next)&&out.next&&out.next!=node&&out.next!=out.show&&
  read(out.show+8,out.predicate)&&out.predicate&&
  read(out.show+0x14,alpha)&&alpha==0x3f800000u;
}
template<class Read> bool sameOpaqueShow(uint32_t node,uint32_t exe,Read& read,const NativeShow& expected)noexcept {
 NativeShow observed;
 return readOpaqueShow(node,exe,read,observed)&&observed.splitV==expected.splitV&&
  observed.show==expected.show&&observed.next==expected.next&&observed.predicate==expected.predicate;
}
template<class Read> bool isWeaponHudSplit(uint32_t node,uint32_t exe,uint32_t selector,Read& read)noexcept {
 NativeShow show;
 return selector&&readOpaqueShow(node,exe,read,show)&&
  hudanchor::isWeaponGuiPredicate(show.predicate,selector,exe,read)&&sameOpaqueShow(node,exe,read,show);
}
template<class Read> bool isIngameHudSplit(uint32_t node,uint32_t exe,hudanchor::HudSceneState state,Read& read)noexcept {
 if(!exe||exe>UINT32_MAX-0x54b1c7u||state.scene!=hudanchor::HudScene::Deployment||
    !state.items||state.items>UINT32_MAX-0x19bu)return false;
 NativeShow show;
 if(!readOpaqueShow(node,exe,read,show)||show.predicate>UINT32_MAX-11u)return false;
 const auto showIngame=state.items+0x198u;
 const auto active=[&]()noexcept {
  uint32_t type=0,getter=0,bound=0,flag=0;
  return read(show.predicate,type)&&type==exe+0x54b168u&&read(type+0x5c,getter)&&getter==exe+0x42dec0u&&
   read(show.predicate+8,bound)&&bound==showIngame&&read(bound,flag)&&(flag&255u)==1;
 };
 if(!active()||!sameOpaqueShow(node,exe,read,show)||!active())return false;
 const auto current=hudanchor::readHudSceneState(exe,read);
 return current.scene==state.scene&&current.items==state.items;
}
}
