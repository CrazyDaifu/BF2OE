#pragma once
#include "group_edge_runtime.hpp"
#include "wide_map_group_guard.hpp"
#include "text_edge_context.hpp"

namespace hudanchor {
// Invoke at a current Split entry after Runtime::enter and after assigning
// sourceParent, but before armRestore/WriteStackWord. `fresh()` must verify
// the current native scene, thread and viewport on both sides of the proof.
// Reads and identities are strictly local to this traversal; this does not
// prove a subsequent final draw or texture visibility.
template<class Read,class Fresh,class ObservedMap,class AuthoredFrame> bool preserveCurrentWideMap(Runtime& runtime,int companionSide,
 uint32_t exe,Read& read,Fresh&& fresh,ObservedMap&& observedMap,AuthoredFrame&& authoredFrame)noexcept {
 return runtime.preserveWideMapPlacement(companionSide,[&](const Runtime::Frame& domain,const Runtime::Frame& candidate)noexcept {
  auto* current=runtime.top();if(!current)return false;
  auto reject=[&](WideMapStatus reason,uint32_t node=0,uint32_t observed=0,bool readable=false)noexcept {
   current->wideMapEvidence={reason,node,observed,readable};return false;
  };
  const bool insetPicture=wideMapInsetPicture(candidate.layout,candidate.ownShift);
  uint32_t mapManager=0,mapNode=0;
  MiniMapLayout mini{};
  if(insetPicture){
   if(!hudnative::isCenteredCanvas(domain.observed.parent)||std::memcmp(domain.observed.parent,candidate.observed.parent,20))
    return reject(WideMapStatus::GeometryInput);
   if(!readHudMapOwner(exe,read,mapManager,mapNode))return reject(WideMapStatus::MapIdentity);
   mini=readMiniMapLayout(mapNode,exe,read);
   const MiniMapGeometry rect{mini.rect[0],mini.rect[1],mini.rect[2],mini.rect[3]};
   const double half=Bf2oeHudLayout::CenteredHalfWidth(runtime.viewport.width,runtime.viewport.height);
   if(mini.mask!=12||mini.side||!shiftCoversInsetPicture(candidate.layout.group.bounds,rect,half,candidate.ownShift))
    return reject(WideMapStatus::MapGeometry,mapNode);
  }
  if(!fresh()||readWeaponGuiSelector(exe,read)!=candidate.weaponGuiSelector)return reject(WideMapStatus::StateChanged);
  const auto context=hudtextedge::inspectContext(candidate.frame,read,insetPicture?exe:0,insetPicture);
  if(!context.clear)return reject(WideMapStatus::EntryContext,context.node,uint32_t(context.reason));
  float domainParent[5]{},candidateParent[5]{};
  if(!hudnative::readOriginalHudParent(domain.frame,domain.sourceParent,domain.observed.parent,domainParent,read)||
     !hudnative::readOriginalHudParent(candidate.frame,candidate.sourceParent,candidate.observed.parent,candidateParent,read))
   return reject(WideMapStatus::ParentChanged);
  WideMapEvidence evidence{};
  const bool observed=!insetPicture&&observedMap(domain,candidate,domainParent,candidateParent);
  bool authored=false;
  if(!insetPicture&&!observed&&!preserveWideMapCompanion(domain.node,candidate.node,candidate.layout,domainParent,candidateParent,
     exe,runtime.viewport.width,runtime.viewport.height,candidate.ownShift,read,candidate.weaponGuiSelector,&evidence)){
   authored=evidence.reason==WideMapStatus::OuterChain&&authoredFrame(domain,candidate,domainParent,candidateParent);
   if(!authored){
    current->wideMapEvidence=evidence.reason==WideMapStatus::None?WideMapEvidence{WideMapStatus::StructuralProof,0,0,false}:evidence;
    return false;
   }
  }
  const auto contextAgain=hudtextedge::inspectContext(candidate.frame,read,insetPicture?exe:0,insetPicture);
  if(!contextAgain.clear)return reject(WideMapStatus::EntryContext,contextAgain.node,uint32_t(contextAgain.reason));
  if(!fresh()||readWeaponGuiSelector(exe,read)!=candidate.weaponGuiSelector)return reject(WideMapStatus::StateChanged);
  if(!hudnative::sameOriginalHudParent(domain.frame,domain.sourceParent,domainParent,read)||
     !hudnative::sameOriginalHudParent(candidate.frame,candidate.sourceParent,candidateParent,read))return reject(WideMapStatus::ParentChanged);
  if(insetPicture){
   if(!sameActiveMiniMap(exe,mapManager,mini,read))return reject(WideMapStatus::MapRecheck,mapNode);
   current->wideMapEvidence={WideMapStatus::InsetPictureOverlap,mapNode,0,false};
  }
  if(observed)current->wideMapEvidence={WideMapStatus::ObservedMapGeometry,0,0,false};
  if(authored)current->wideMapEvidence={WideMapStatus::AuthoredFrameGeometry,evidence.node,0,false};
  return true;
 });
}
template<class Read,class Fresh,class ObservedMap> bool preserveCurrentWideMap(Runtime& runtime,int companionSide,
 uint32_t exe,Read& read,Fresh&& fresh,ObservedMap&& observedMap)noexcept {
 return preserveCurrentWideMap(runtime,companionSide,exe,read,fresh,observedMap,
  [](const Runtime::Frame&,const Runtime::Frame&,const float*,const float*)noexcept{return false;});
}
template<class Read,class Fresh> bool preserveCurrentWideMap(Runtime& runtime,int companionSide,
 uint32_t exe,Read& read,Fresh&& fresh)noexcept {
 return preserveCurrentWideMap(runtime,companionSide,exe,read,fresh,
  [](const Runtime::Frame&,const Runtime::Frame&,const float*,const float*)noexcept{return false;});
}
}
