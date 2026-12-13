#pragma once
#include "group_edge_runtime.hpp"
#include "side_picture_cluster_native.hpp"

// A current-hook-only bridge. It does not retain any node, domain, or result.
// The caller supplies a second fresh check of scene, viewport and thread state.
namespace hudsidecluster {
template<class Read,class Fresh>
int resolveCurrent(hudanchor::Runtime& runtime,const hudanchor::TreeLayout& layout,
                   uint32_t node,uint32_t frame,uint32_t parentPointer,const float* parent,
                   uint32_t exe,float width,float height,Read& read,Fresh&& externalFresh)noexcept {
 if(!node||!frame||!parentPointer||!parent||runtime.broken||!runtime.depth||
    !layout.valid||layout.fullCanvas||layout.flowLeaves||layout.leaves!=1||layout.pictureLeaves!=1||
    !runtime.viewportScoped||!runtime.viewport.valid||runtime.viewport.edge<=0||
    runtime.viewport.width!=width||runtime.viewport.height!=height||
    hudanchor::choose(layout.group,width,height).reason!=hudanchor::Reason::NotNearEdge)return 0;
 const auto& b=layout.group.bounds;
 if(!std::isfinite(b.left)||!std::isfinite(b.right)||!std::isfinite(b.top)||!std::isfinite(b.bottom)||
    !(b.right>b.left)||!(b.bottom>b.top)||b.right-b.left>60||b.bottom-b.top>60||
    b.left< -400||b.right>400||b.top< -300||b.bottom>300||
    !(b.right<=-100||b.left>=100))return 0;
 const unsigned depth=runtime.depth;const auto* top=runtime.top();
 if(!top||!top->inGame||!top->passiveAllowed||top->owner||top->blocked||runtime.hasBorrowedParent())return 0;
 unsigned attempts=0;
 for(unsigned i=depth;i>0&&attempts<3;--i){
  const auto& f=runtime.frames[i-1];
  if(!f.inGame||!f.passiveAllowed||f.owner||f.blocked||f.argument)return 0;
  if(f.kind!=hudanchor::Runtime::FrameKind::Split||!f.node||!f.frame||!f.sourceParent)continue;
  uint32_t storage=0;if(f.frame>UINT32_MAX-0x13||!read(f.frame+0x10,storage)||storage!=f.sourceParent)continue;
  ++attempts;
  ScanRequest q;q.domain=f.node;q.frame=f.frame;q.target=node;q.targetFrame=frame;q.targetParentPointer=parentPointer;q.exe=exe;
  std::memcpy(q.domainParent,f.observed.parent,sizeof q.domainParent);std::memcpy(q.targetParent,parent,sizeof q.targetParent);
  q.passiveScene=true;q.wideViewport=true;
  q.width=width;q.height=height;
  const uint32_t domainNode=f.node,domainFrame=f.frame,domainParent=f.sourceParent;
  auto fresh=[&]()noexcept {
   if(runtime.broken||runtime.depth!=depth||runtime.top()!=top||!runtime.viewportScoped||!runtime.viewport.valid||
      runtime.viewport.width!=width||runtime.viewport.height!=height||runtime.viewport.edge<=0||runtime.hasBorrowedParent())return false;
   const auto& d=runtime.frames[i-1];
   if(d.node!=domainNode||d.frame!=domainFrame||d.sourceParent!=domainParent)return false;
   uint32_t now=0;if(!read(domainFrame+0x10,now)||now!=domainParent)return false;
   for(unsigned k=i-1;k<depth;++k){const auto& v=runtime.frames[k];
    if(!v.inGame||!v.passiveAllowed||v.owner||v.blocked||v.argument)return false;
   }
   return externalFresh();
  };
  const auto result=scanNative(q,read,fresh);
  if(result.side==-1||result.side==1)return result.side;
 }
 return 0;
}
}
