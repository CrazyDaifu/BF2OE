#pragma once
#include <cstdint>

// Diagnostic-only bounded evidence. The captured values are copied while the
// native frame is live; no object pointer is retained or dereferenced later.
namespace hudmapdiag {
struct Observation {
 uint32_t node=0,mask=0,side=0,inputs=0,sceneAllowed=0,inGame=0;
 uint32_t owner=0,blocked=0,barrier=0,viewportValid=0,shifted=0,width=0,height=0;
 uint32_t target[4]{};
 bool operator==(const Observation& o)const noexcept {
  return node==o.node&&mask==o.mask&&side==o.side&&inputs==o.inputs&&sceneAllowed==o.sceneAllowed&&
   inGame==o.inGame&&owner==o.owner&&blocked==o.blocked&&barrier==o.barrier&&
   viewportValid==o.viewportValid&&shifted==o.shifted&&width==o.width&&height==o.height&&
   target[0]==o.target[0]&&target[1]==o.target[1]&&target[2]==o.target[2]&&target[3]==o.target[3];
 }
};
struct Gate {
 enum { Nodes=8, Lines=16 };
 Observation last[Nodes]{};unsigned count=0,lines=0;
 bool accept(bool captureOpen,const Observation& observation)noexcept {
  if(!captureOpen||!observation.node||lines>=Lines)return false;
  unsigned i=0;for(;i<count;++i)if(last[i].node==observation.node)break;
  if(i<count&&last[i]==observation)return false;
  if(i==count){if(count==Nodes)return false;++count;}
  last[i]=observation;++lines;return true;
 }
};
}
