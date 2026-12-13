#pragma once

// Bounded, value-only evidence for the first applied placement of complete
// lower-right groups. This recorder has no authority over HUD placement.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace hudrightowner {
constexpr unsigned kPerKind=16;
constexpr unsigned kMaxAncestors=8;
struct Ancestor {
 uint32_t node=0,kind=0,barrier=0;
 int areaSide=0;
 bool domain=false,owner=false,blocked=false;
 float ownShift=0,totalShift=0;
};
struct Event {
 uint32_t node=0,frame=0,kind=0,elapsedMs=0,leaves=0,barrier=0;
 bool inGame=false,passive=false,owner=false,blocked=false,fullCanvas=false,layoutValid=false,layoutClosed=false;
 float viewport[2]{},parent[5]{},bounds[4]{},ownShift=0,appliedShift=0,totalShift=0;
 uint32_t observedVertices=0,observedDrawn=0;
 Ancestor ancestors[kMaxAncestors]{};unsigned ancestorCount=0,ancestorTotal=0;
};

inline bool eligible(const Event& e,bool armedScene,bool windowOpen)noexcept {
 if(!armedScene||!windowOpen||!e.node||!e.inGame||!e.passive||!e.owner||e.blocked||
    !e.layoutValid||!e.layoutClosed||e.fullCanvas||!e.leaves||
    (e.kind!=0&&e.kind!=1)||!std::isfinite(e.appliedShift)||e.appliedShift<=0)return false;
 for(float x:e.bounds)if(!std::isfinite(x))return false;
 // Diagnostic selection only: authored 800x600 centred coordinates in the
 // lower right, including layouts with intentional horizontal overscan.
 return e.bounds[2]>=300.f&&e.bounds[3]>=200.f&&
        e.bounds[2]>e.bounds[0]&&e.bounds[3]>e.bounds[1];
}
struct Gate {
 struct Key {uint32_t node=0,leaves=0;float parent[5]{},bounds[4]{},appliedShift=0,totalShift=0;};
 Key keys[2][kPerKind]{};unsigned count[2]{};
 bool pending(const Event& e,bool armedScene,bool windowOpen)const noexcept {
  if(!eligible(e,armedScene,windowOpen))return false;
  const unsigned lane=e.kind;if(count[lane]>=kPerKind)return false;
  for(unsigned i=0;i<count[lane];++i){const auto& k=keys[lane][i];
   if(k.node==e.node&&k.leaves==e.leaves&&k.appliedShift==e.appliedShift&&k.totalShift==e.totalShift&&
      !std::memcmp(k.parent,e.parent,sizeof k.parent)&&!std::memcmp(k.bounds,e.bounds,sizeof k.bounds))return false;
  }
  return true;
 }
 bool take(const Event& e,bool armedScene,bool windowOpen)noexcept {
  if(!pending(e,armedScene,windowOpen))return false;
  const unsigned lane=e.kind;auto& k=keys[lane][count[lane]++];k.node=e.node;k.leaves=e.leaves;k.appliedShift=e.appliedShift;k.totalShift=e.totalShift;
  std::memcpy(k.parent,e.parent,sizeof k.parent);std::memcpy(k.bounds,e.bounds,sizeof k.bounds);return true;
 }
};
inline bool format(char* out,size_t cap,const Event& e)noexcept {
 if(!out||!cap)return false;
 int n=std::snprintf(out,cap,
  "node=0x%08x frame=0x%08x kind=%u elapsedMs=%u inGame=%u passive=%u scene=armed owner=%u blocked=%u barrier=%u layoutValid=%u layoutClosed=%u fullCanvas=%u leaves=%u viewport=%.0f,%.0f parent=%.4f,%.4f,%.4f,%.4f,%.4f bounds=%.4f,%.4f,%.4f,%.4f ownShift=%.4f appliedShift=%.4f totalShift=%.4f observedVertices=%u observedDrawn=%u ancestors=%u/%u",
  e.node,e.frame,e.kind,e.elapsedMs,unsigned(e.inGame),unsigned(e.passive),unsigned(e.owner),unsigned(e.blocked),e.barrier,
  unsigned(e.layoutValid),unsigned(e.layoutClosed),unsigned(e.fullCanvas),e.leaves,double(e.viewport[0]),double(e.viewport[1]),
  double(e.parent[0]),double(e.parent[1]),double(e.parent[2]),double(e.parent[3]),double(e.parent[4]),
  double(e.bounds[0]),double(e.bounds[1]),double(e.bounds[2]),double(e.bounds[3]),
  double(e.ownShift),double(e.appliedShift),double(e.totalShift),e.observedVertices,e.observedDrawn,e.ancestorCount,e.ancestorTotal);
 if(n<0||size_t(n)>=cap)return false;size_t used=size_t(n);
 const unsigned count=e.ancestorCount<kMaxAncestors?e.ancestorCount:kMaxAncestors;
 for(unsigned i=0;i<count;++i){const auto& a=e.ancestors[i];
  n=std::snprintf(out+used,cap-used," a%u=0x%08x,%u,%d,%u,%u,%u,%u,%.4f,%.4f",i,a.node,a.kind,a.areaSide,
   unsigned(a.domain),unsigned(a.owner),unsigned(a.blocked),a.barrier,double(a.ownShift),double(a.totalShift));
  if(n<0||size_t(n)>=cap-used)return false;used+=size_t(n);
 }
 return true;
}
}
