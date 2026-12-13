#pragma once
#include "map_companion.hpp"
#include "native_bar_geometry.hpp"
#include "native_hud_rect.hpp"
#include "wide_map_geometry.hpp"
#include "wide_map_status.hpp"
#include "wide_picture_native_verify.hpp"

// Value-only, current-tree evidence for preserving a complete Map companion
// that was already authored for a wider viewport. Callers must also establish
// a passive live HUD scene and an unowned/unblocked current domain.
namespace hudanchor {
template<class Read> bool wideGuardForwarding(uint32_t exe,uint32_t v,uint32_t draw,Read& read,uint32_t* savedCallback=nullptr)noexcept {
 if(savedCallback)*savedCallback=0;
 if(draw==exe+0x435df0)return true;
 uint32_t callback=0;if(v>UINT32_MAX-0x68||!read(v+0x68,callback))return false;
 if(savedCallback)*savedCallback=callback;
 if(draw==exe+0x4358f0||draw==exe+0x42d340||draw==exe+0x42c240||draw==exe+0x42c4e0)return callback==exe+0xd2ab0;
 if(draw!=exe+0x42bc60)return false;
 return callback==exe+0xd2ab0||(v==exe+0x535128&&callback==exe+0x3acab0)||
  (v==exe+0x538f70&&callback==exe+0x3d1450)||
  ((v==exe+0x5360c0||v==exe+0x539a70)&&callback==exe+0x3d39b0)||
  (v==exe+0x538b10&&callback==exe+0x3d0230)||(v==exe+0x5369e8&&callback==exe+0x3c8d10)||
  (v==exe+0x538418&&callback==exe+0x3c5c80);
}
// Reconstruct exactly the five-word parent passed to the typed Map. Ordinary
// Transform Draw composes x/y, replaces w/h, and copies the fifth DWORD; its
// sibling receives the original parent. Only proven native forwarding types
// are traversed. An unknown/non-forwarding draw is never evidence of reachability.
template<class Read> bool wideGuardMapParent(uint32_t root,uint32_t target,uint32_t exe,const float* initial,
 Read& read,LayoutVisitBudget& budget,WideMapEvidence* evidence=nullptr)noexcept {
 struct Work {uint32_t node;float rect[5];unsigned depth;};Work pending[256];unsigned n=1;
 pending[0].node=root;pending[0].depth=0;std::memcpy(pending[0].rect,initial,20);
 while(n){const Work cur=pending[--n];HudOuterSibling header;
  if(!cur.node||cur.node>UINT32_MAX-0x28||cur.depth>32||!budget.visit(cur.node)||
     !readHudOuterSibling(cur.node,read,header))return false;
  const uint32_t v=header.vptr,draw=header.draw;uint32_t sibling=header.next,child=0;
  if(cur.node==target)return v==exe+0x530188&&!std::memcmp(cur.rect,initial,20);
  if(v==exe+0x530188||!wideGuardForwarding(exe,v,draw,read))return false;
  float childRect[5];std::memcpy(childRect,cur.rect,20);
  if(draw==exe+0x4358f0||draw==exe+0x42d340){
   if(!read(cur.node+8,child))return false;
   if(draw==exe+0x42d340){hudnative::Rect local;
    if(!hudnative::readTransformRect(cur.node,read,local))return false;
    hudnative::composeTransform(childRect,local);
    for(unsigned i=0;i<4;++i)if(!std::isfinite(childRect[i]))return false;
   }
  }else if(draw==exe+0x435df0){
   const auto show=readHudOuterShowAlpha(header,read);
   if(show==HudShowAlpha::Unreadable||show==HudShowAlpha::Invalid)return false;
   child=show==HudShowAlpha::Visible?sibling:0;sibling=0;
  }else if(draw==exe+0x42c240||draw==exe+0x42c4e0){uint32_t effect=0;const bool ok=read(cur.node+8,effect);
   if(!ok||effect){if(evidence)*evidence={WideMapStatus::MapPathEffect,cur.node,effect,ok};return false;}
  }
  if(cur.node!=root&&sibling){if(n==256)return false;pending[n].node=sibling;pending[n].depth=cur.depth;std::memcpy(pending[n++].rect,cur.rect,20);}
  if(child){if(n==256)return false;pending[n].node=child;pending[n].depth=cur.depth+1;std::memcpy(pending[n++].rect,childRect,20);}
 }
 return false;
}
// The containing candidate must not rely on an unproved effect which could
// move geometry independently of its parent. Traverse exactly the native
// visible child/sibling order and recheck the bounded snapshot before use.
template<class Read> bool wideGuardNoEffects(uint32_t root,uint32_t exe,const float* initial,Read& read,
 LayoutVisitBudget& budget,WideMapEvidence* evidence=nullptr)noexcept {
 struct Work {uint32_t node;unsigned depth;float parent[5];};
 struct Snap {HudOuterSibling header;uint32_t child,callback,aux,rect[4];hudnative::BarGeometry bar;bool pictureGeometry,barGeometry;};
 if(!initial)return false;Work pending[256];Snap seen[256];unsigned n=1,count=0;bool hasBar=false;
 pending[0].node=root;pending[0].depth=0;std::memcpy(pending[0].parent,initial,20);
 while(n){const Work cur=pending[--n];HudOuterSibling header;
  if(!cur.node||cur.node>UINT32_MAX-0x28||cur.depth>32||count==256||!budget.visit(cur.node)||
     !readHudOuterSibling(cur.node,read,header))return false;
  const uint32_t v=header.vptr,draw=header.draw;uint32_t sibling=header.next,child=0,callback=0,aux=0,rect[4]{};
  if(v==exe+0x530188||!wideGuardForwarding(exe,v,draw,read,&callback))return false;
  bool pictureGeometry=false,barGeometry=false;
  hudnative::BarGeometry bar{};float childParent[5];std::memcpy(childParent,cur.parent,20);
  if(draw==exe+0x4358f0||draw==exe+0x42d340){
   if(!read(cur.node+8,child))return false;
   if(draw==exe+0x42d340){hudnative::Rect local;
    if(!hudnative::readTransformRect(cur.node,read,local,rect))return false;
    hudnative::composeTransform(childParent,local);
    if(!std::isfinite(childParent[0])||!std::isfinite(childParent[1])||local.w<0||local.h<0)return false;}
  }else if(draw==exe+0x435df0){
   const auto show=readHudOuterShowAlpha(header,read);
   if(show==HudShowAlpha::Unreadable||show==HudShowAlpha::Invalid)return false;
   child=show==HudShowAlpha::Visible?sibling:0;sibling=0;
  }else if(draw==exe+0x42c240||draw==exe+0x42c4e0){const bool ok=read(cur.node+8,aux);
   if(!ok||aux){if(evidence)*evidence={WideMapStatus::CandidateEffect,cur.node,aux,ok};return false;}
  }else if(draw==exe+0x42bc60&&v==exe+0x5369e8&&callback==exe+0x3c8d10){
   // Occupied has live drawable/coordinate bindings of its own. This proof
   // does not snapshot their complete state, so it cannot rely on the prior
   // authored group bounds. Existing HUD placement remains unchanged.
   if(evidence)*evidence={WideMapStatus::CandidateUnsupported,cur.node,v,true};return false;
  }else if(draw==exe+0x42bc60&&((v==exe+0x535128&&callback==exe+0x3acab0)||
           (v==exe+0x538f70&&callback==exe+0x3d1450))){
   // Picture and Bar share the native Picture rotation path. The authored
   // rectangle used by this proof is reliable only with no custom center,
   // angle binding, rotation, or additional Picture draw path.
   if(cur.node>UINT32_MAX-0x3f)return false;
   const uint32_t offsets[4]={0xc,0x1c,0x24,0x3c};
   for(unsigned i=0;i<4;++i){const bool ok=read(cur.node+offsets[i],rect[i]);
    if(!ok){if(evidence)*evidence={WideMapStatus::CandidatePictureGeometry,cur.node,0,false};return false;}}
   float angle=0;std::memcpy(&angle,&rect[2],4);
   if((rect[0]&255)||rect[1]!=cur.node+0x20||!std::isfinite(angle)||angle!=0.f||(rect[3]&255)){
    if(evidence)*evidence={WideMapStatus::CandidatePictureGeometry,cur.node,0,true};return false;}
   pictureGeometry=true;
   if(v==exe+0x538f70){
    const auto checked=hudnative::readBarGeometry(cur.node,cur.parent,read,bar);
    if(!checked.valid){
     if(evidence)*evidence={WideMapStatus::CandidateBarGeometry,cur.node,checked.observed,checked.readable};
     return false;
    }
    barGeometry=true;hasBar=true;
   }
  }
  Snap& s=seen[count++];s={header,child,callback,aux,{0,0,0,0},bar,pictureGeometry,barGeometry};
  std::memcpy(s.rect,rect,sizeof rect);
  if(cur.node!=root&&sibling){if(n==256)return false;pending[n].node=sibling;pending[n].depth=cur.depth;std::memcpy(pending[n++].parent,cur.parent,20);}
  if(child){if(n==256)return false;pending[n].node=child;pending[n].depth=cur.depth+1;std::memcpy(pending[n++].parent,childParent,20);}
 }
 for(unsigned i=0;i<count;++i){const Snap& s=seen[i];const auto& h=s.header;uint32_t x=0;
  if(!sameHudOuterSibling(exe,h,read))return false;
  if(h.draw==exe+0x435df0)continue; // The captured Show alpha was part of the header recheck.
  if(!read(h.vptr+0x68,x)||x!=s.callback)return false;
  if(h.draw==exe+0x4358f0||h.draw==exe+0x42d340){if(!read(h.node+8,x)||x!=s.child)return false;
   if(h.draw==exe+0x42d340)for(unsigned j=0;j<4;++j)if(!read(h.node+hudnative::TransformRectOffset+4*j,x)||x!=s.rect[j])return false;
  }else if(h.draw==exe+0x42c240||h.draw==exe+0x42c4e0){if(!read(h.node+8,x)||x!=s.aux)return false;
  }else if(s.pictureGeometry){const uint32_t offsets[4]={0xc,0x1c,0x24,0x3c};
   for(unsigned j=0;j<4;++j)if(!read(h.node+offsets[j],x)||x!=s.rect[j])return false;
   if(s.barGeometry&&!hudnative::sameBarGeometry(h.node,s.bar,read))return false;}
 }
 // The geometry argument depends on the actual native Bar implementation,
 // not merely a vtable address which another component could detour. Check
 // its exact instructions and jump table once only for candidates with Bar.
 // Standard MSVCR71 floor/ceil import semantics remain an explicit assumption.
 if(hasBar){using namespace widepicture::nativecode;
  if(!widepicture::matchesWideNativeRange(exe,BarDrawRva,BarDrawBytes,BarDrawRelocs,BarDrawRelocCount,read)||
     !widepicture::matchesWideNativeRange(exe,BarJumpRva,BarJumpBytes,BarJumpRelocs,BarJumpRelocCount,read)){
   if(evidence)*evidence={WideMapStatus::CandidateBarCode,0,0,false};return false;}}
 return true;
}
template<class Read> bool preserveWideMapCompanion(uint32_t domain,uint32_t candidate,const TreeLayout& layout,
 const float* domainParent,const float* candidateParent,uint32_t exe,float width,float height,float proposedShift,Read& source,
 uint32_t weaponGuiSelector=0,WideMapEvidence* evidence=nullptr)noexcept {
 auto fail=[&](WideMapStatus reason,uint32_t node=0)noexcept {
  if(evidence&&evidence->reason==WideMapStatus::None)*evidence={reason,node,0,false};return false;
 };
 if(!domain||!candidate||domain==candidate||!hudnative::isCenteredCanvas(domainParent)||!candidateParent||
    std::memcmp(domainParent,candidateParent,20)||
    !wideMapOutwardClip(layout,width,height,proposedShift)||layout.anyWeaponGui||
    !exe||exe>UINT32_MAX-0x610893)return fail(WideMapStatus::GeometryInput);
 const double half=Bf2oeHudLayout::CenteredHalfWidth(width,height);
 const int side=proposedShift<0?-1:1;
 CompanionRead<Read> read{source};uint32_t manager=0,activeMap=0,again=0;
 if(!readHudMapOwner(exe,read,manager,activeMap))return fail(WideMapStatus::MapIdentity,manager);
 const auto mini=readMiniMapLayout(activeMap,exe,read);
 if(mini.mask!=12||mini.side)return fail(WideMapStatus::MapIdentity,activeMap);
 const MiniMapGeometry rect{mini.rect[0],mini.rect[1],mini.rect[2],mini.rect[3]};
 if(rect.outboardSide(half)!=side||!rect.strictlyInside(layout.group.bounds))
  return fail(WideMapStatus::MapGeometry,activeMap);
 // Close the current domain's whole sibling chain, honoring Show's native
 // downstream semantics. Candidate and exact Map must be in different
 // immediate branches; no cached proof survives a later HUD traversal.
 uint32_t node=0,draw=0,domainVptr=0,domainCallback=0;
 if(!read(domain,domainVptr)||!domainVptr||domainVptr>UINT32_MAX-0x68||!read(domainVptr+0x54,draw)||
    draw!=exe+0x4358f0||!read(domainVptr+0x68,domainCallback)||domainCallback!=exe+0xd2ab0||!read(domain+8,node))return fail(WideMapStatus::DomainHeader,domain);
 struct Link {HudOuterSibling sibling;uint32_t callback,effect;bool hasCallback,hasEffect;};
 // Only [0,count) and [0,n) are ever read; initialize each element when
 // publishing it instead of clearing the unused tails on every candidate.
 Link visited[256];uint32_t branches[192];unsigned count=0,n=0;bool foundCandidate=false;
 while(node){
  if(node>UINT32_MAX-0x28||count==256)return fail(WideMapStatus::OuterChain,node);
  for(unsigned i=0;i<count;++i)if(visited[i].sibling.node==node)return fail(WideMapStatus::OuterChain,node);
  Link& link=visited[count];
  if(!readHudOuterSibling(node,read,link.sibling))return fail(WideMapStatus::OuterChain,node);
  ++count;link.effect=0;link.hasEffect=false;
  const auto& sibling=link.sibling;
  if(!wideGuardForwarding(exe,sibling.vptr,sibling.draw,read,&link.callback))return fail(WideMapStatus::OuterChain,node);
  link.hasCallback=sibling.draw!=exe+0x435df0;
  if(sibling.draw==exe+0x435df0){
   const auto alpha=readHudOuterShowAlpha(link.sibling,read);
   if(alpha==HudShowAlpha::Unreadable||alpha==HudShowAlpha::Invalid)return fail(WideMapStatus::OuterChain,node);
   if(alpha==HudShowAlpha::Hidden)break;
  }else if(sibling.draw==exe+0x42c240||sibling.draw==exe+0x42c4e0){
   const bool ok=read(node+8,link.effect);link.hasEffect=true;
   if(!ok||link.effect){if(evidence)*evidence={WideMapStatus::OuterEffect,node,link.effect,ok};return false;}
  }else{if(n==192)return fail(WideMapStatus::OuterChain,node);branches[n++]=node;if(node==candidate)foundCandidate=true;}
  node=sibling.next;
 }
 if(!foundCandidate||!isNativeHudSplit(candidate,exe,read))return fail(WideMapStatus::CandidateBranch,candidate);
 LayoutVisitBudget budget;budget.limit=512;uint32_t provenMapBranch=0;
 for(unsigned i=0;i<n&&!provenMapBranch;++i){if(branches[i]==candidate)continue;
  const auto branch=inspectLayout(branches[i],exe,domainParent,read,&budget,true);
  if(branch.evidence.reason==TopologyFailure::Map&&branch.evidence.node==mini.node)provenMapBranch=branches[i];
  else if(read.failed||read.limited||branch.evidence.reason==TopologyFailure::Cycle||branch.evidence.reason==TopologyFailure::Limit||
          branch.evidence.reason==TopologyFailure::HeaderRead||branch.evidence.reason==TopologyFailure::LinkRead||branch.evidence.reason==TopologyFailure::PayloadRead)return fail(WideMapStatus::MapBranch,branches[i]);
 }
 if(!provenMapBranch||budget.count>=512)return fail(WideMapStatus::MapBranch,provenMapBranch);
 unsigned used=budget.count;LayoutVisitBudget parentProof;parentProof.limit=512-used;
 if(!wideGuardMapParent(provenMapBranch,mini.node,exe,domainParent,read,parentProof,evidence))return fail(WideMapStatus::MapParent,provenMapBranch);
 used+=parentProof.count;
 // Re-evaluate the actual candidate and reject changes to either the domain's
 // direct chain or the candidate's currently observed complete geometry.
 if(used>=512)return fail(WideMapStatus::Budget,candidate);LayoutVisitBudget candidateProof;candidateProof.limit=512-used;
 const auto fresh=inspectLayout(candidate,exe,candidateParent,read,&candidateProof,true,weaponGuiSelector);used+=candidateProof.count;
 if(!fresh.valid||fresh.fullCanvas||fresh.flowLeaves||fresh.anyWeaponGui||fresh.leaves!=layout.leaves||fresh.barLeaves!=layout.barLeaves||
    fresh.pictureLeaves!=layout.pictureLeaves||std::memcmp(&fresh.group.bounds,&layout.group.bounds,sizeof(Bounds)))return fail(WideMapStatus::CandidateLayout,candidate);
 if(used>=512)return fail(WideMapStatus::Budget,candidate);LayoutVisitBudget candidateContextProof;candidateContextProof.limit=512-used;
 if(!wideGuardNoEffects(candidate,exe,candidateParent,read,candidateContextProof,evidence))return fail(WideMapStatus::CandidateProof,candidate);
 used+=candidateContextProof.count;
 if(used>=512)return fail(WideMapStatus::Budget,candidate);LayoutVisitBudget verification;verification.limit=512-used;
 const auto currentMapBranch=inspectLayout(provenMapBranch,exe,domainParent,read,&verification,true);
 if(currentMapBranch.evidence.reason!=TopologyFailure::Map||currentMapBranch.evidence.node!=mini.node||read.failed||read.limited)return fail(WideMapStatus::MapRecheck,provenMapBranch);
 used+=verification.count;if(used>=512)return fail(WideMapStatus::Budget,candidate);LayoutVisitBudget finalParentProof;finalParentProof.limit=512-used;
 if(!wideGuardMapParent(provenMapBranch,mini.node,exe,domainParent,read,finalParentProof,evidence))return fail(WideMapStatus::MapRecheck,provenMapBranch);
 if(!read(domain,again)||again!=domainVptr||!read(domainVptr+0x54,again)||again!=exe+0x4358f0||
    !read(domainVptr+0x68,again)||again!=domainCallback||
    !read(domain+8,again)||!count||again!=visited[0].sibling.node)return fail(WideMapStatus::DomainRecheck,domain);
 for(unsigned i=0;i<count;++i){const auto& link=visited[i];const auto& sibling=link.sibling;
  if(!sameHudOuterSibling(exe,sibling,read)||
     (link.hasCallback&&(!read(sibling.vptr+0x68,again)||again!=link.callback))||
     (link.hasEffect&&(!read(sibling.node+8,again)||again!=link.effect)))return fail(WideMapStatus::DomainRecheck,sibling.node);
 }
 if(!sameActiveMiniMap(exe,manager,mini,read))return fail(WideMapStatus::ManagerRecheck,manager);
 return true;
}
}
