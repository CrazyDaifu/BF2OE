#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include "math/group_edge_anchor.hpp"
#include "native_hud_rect.hpp"

// Value-only live-traversal Map evidence. No pointers are dereferenced, no
// process-global history or names are used, and no placement is performed.
// The embedding caller must obtain every fresh read/stack check itself.
namespace mapreceipt {
struct Key {uint32_t node=0,frame=0;uint64_t serial=0;};
inline bool same(const Key& a,const Key& b)noexcept {
 return a.node&&a.frame&&a.serial&&a.node==b.node&&a.frame==b.frame&&a.serial==b.serial;
}
struct Rect {float x=0,y=0,w=0,h=0;};
inline bool sameRect(const Rect& a,const Rect& b)noexcept {
 return !std::memcmp(&a,&b,sizeof(Rect));
}
inline bool finiteWord(uint32_t bits)noexcept {float v=0;std::memcpy(&v,&bits,4);return std::isfinite(v);}
struct Current {
 uint32_t tid=0,manager=0,map=0,width=0,height=0,mask=0;int side=0;
 uint32_t parent[5]{};Rect rect{};
 // observedContextClear is a proof about coordinate-affecting active native
 // effects; nearest tracked Transform alone is not sufficient evidence.
 bool scene=false,passive=false,healthy=false,viewportFresh=false,managerFresh=false;
 bool mapFresh=false,parentFresh=false,observedContextClear=false;
};
inline bool validRect(const Current& c)noexcept {
 if(!c.width||!c.height||c.width>32768||c.height>32768||c.mask!=12||c.side)return false;
 const hudanchor::MiniMapGeometry rect{c.rect.x,c.rect.y,c.rect.w,c.rect.h};
 return rect.outboardSide(Bf2oeHudLayout::CenteredHalfWidth(c.width,c.height))!=0;
}
inline bool outboardFrame(const Current& c,const hudanchor::Bounds& bounds,float shift)noexcept {
 const hudanchor::MiniMapGeometry rect{c.rect.x,c.rect.y,c.rect.w,c.rect.h};
 return shift!=0.f&&std::isfinite(shift)&&rect.strictlyInside(bounds)&&
  rect.outboardSide(Bf2oeHudLayout::CenteredHalfWidth(c.width,c.height))==(shift<0?-1:1);
}
inline bool currentValid(const Current& c)noexcept {
 if(!c.tid||!c.manager||!c.map||!c.scene||!c.passive||!c.healthy||!c.viewportFresh||!c.managerFresh||
    !c.mapFresh||!c.parentFresh||!c.observedContextClear||!validRect(c))return false;
 return hudnative::isCenteredCanvas(c.parent);
}
inline bool sameCurrent(const Current& a,const Current& b)noexcept {
 return currentValid(a)&&currentValid(b)&&a.tid==b.tid&&a.manager==b.manager&&a.map==b.map&&
  a.width==b.width&&a.height==b.height&&a.mask==b.mask&&a.side==b.side&&
  !std::memcmp(a.parent,b.parent,sizeof a.parent)&&sameRect(a.rect,b.rect);
}
struct Scope {
 Key key{};uint32_t branch=0;uint32_t parent[5]{};
 bool current=false,inGame=false,passive=false,unowned=false,unblocked=false,parentFresh=false;
};
inline bool scopeValid(const Scope& d,const Current& c)noexcept {
 return same(d.key,d.key)&&d.branch&&d.current&&d.inGame&&d.passive&&d.unowned&&d.unblocked&&d.parentFresh&&
  !std::memcmp(d.parent,c.parent,sizeof d.parent);
}
struct Append {
 Key domain{};uint32_t tid=0,map=0,mapFrame=0;uint64_t scopeSerial=0,generation=0;
 uint32_t quad=0,count=0,delta=0;float xy[12]{};
 bool scopeCurrent=false,identityUnambiguous=false,packetValid=false,packetReadable=false;
 bool batchPresent=false,batchHealthy=false,batchCovered=false,observedContextClear=false,mapUnshifted=false;
};
struct PacketRange {
 uint64_t generation=0;uint32_t quad=0,first=0,count=0;
};
inline bool samePacket(const PacketRange& a,const PacketRange& b)noexcept {
 return a.generation&&a.quad&&a.count&&a.generation==b.generation&&a.quad==b.quad&&a.first==b.first&&a.count==b.count;
}
enum class AppendObservation:uint32_t { Unsafe,Outside,Inside };
inline AppendObservation inspectAppend(const Append& a,const Current& w,uint32_t frame,uint64_t serial)noexcept {
 if(!same(a.domain,a.domain)||a.tid!=w.tid||a.map!=w.map||a.mapFrame!=frame||a.scopeSerial!=serial||
    !a.generation||!a.quad||(a.delta!=3&&a.delta!=6)||a.count<a.delta||
    !a.scopeCurrent||!a.identityUnambiguous||!a.packetValid||!a.packetReadable||!a.batchPresent||
    !a.batchHealthy||!a.batchCovered||!a.observedContextClear||!a.mapUnshifted)return AppendObservation::Unsafe;
 bool pointInMap=false;const double x=w.rect.x,y=w.rect.y,r=x+w.rect.w,b=y+w.rect.h;
 for(unsigned i=0;i<a.delta;++i){const double px=a.xy[2*i],py=a.xy[2*i+1];
  if(!std::isfinite(px)||!std::isfinite(py))return AppendObservation::Unsafe;
  if(px>=x&&px<=r&&py>=y&&py<=b)pointInMap=true;
 }
 return pointInMap?AppendObservation::Inside:AppendObservation::Outside; // NOT an upload/present receipt
}
struct Entry {
 enum class Phase:uint32_t { Empty,Pending,Active,Ready,Invalid,PlacementReady };
 Phase phase=Phase::Empty;Scope domain{};Current map{};uint32_t mapFrame=0;uint64_t scopeSerial=0;
 uint32_t appendCount=0;PacketRange firstInside{};
 void clear()noexcept {*this=Entry{};}
 bool open(const Scope& d,const Current& c,uint32_t frame)noexcept {
  clear();if(!frame||!currentValid(c)||!scopeValid(d,c))return false;
  domain=d;map=c;mapFrame=frame;phase=Phase::Pending;return true;
 }
 bool bind(uint32_t tid,uint32_t node,uint32_t frame,uint64_t serial,bool scopeCurrent,bool mapUnshifted)noexcept {
  if(phase!=Phase::Pending||tid!=map.tid||node!=map.map||frame!=mapFrame||!serial||!scopeCurrent||!mapUnshifted){phase=Phase::Invalid;return false;}
  scopeSerial=serial;phase=Phase::Active;return true;
 }
 bool append(const Append& a)noexcept {
  if(phase!=Phase::Active)return false;
  const auto observation=inspectAppend(a,map,mapFrame,scopeSerial);
  if(!same(a.domain,domain.key)||observation==AppendObservation::Unsafe){phase=Phase::Invalid;return false;}
  // A healthy Map scope may also emit labels outside its rectangle. Ignore
  // those packets; they neither prove Map geometry nor invalidate a witness.
  if(observation==AppendObservation::Inside){
   if(!appendCount)firstInside={a.generation,a.quad,a.count-a.delta,a.delta};
   if(appendCount!=UINT32_MAX)++appendCount;
  }
  return true;
 }
 bool seal(uint32_t frame,uint64_t serial,const Current& current,bool liveScope,bool mapUnshifted)noexcept {
  if(phase!=Phase::Active||frame!=mapFrame||serial!=scopeSerial||!liveScope||!mapUnshifted||!sameCurrent(map,current)){
   phase=Phase::Invalid;return false;}
  // Actual Map entry/exit proves the anchor even when the batch cannot be
  // attributed. Only Ready carries a packet for draw diagnostics.
  phase=appendCount?Phase::Ready:Phase::PlacementReady;return true;
 }
 bool placementReady()const noexcept {return phase==Phase::Ready||phase==Phase::PlacementReady;}
 bool matchesPlacement(const Scope& candidate,const Current& current)const noexcept {
  return placementReady()&&same(domain.key,candidate.key)&&candidate.branch!=domain.branch&&
   scopeValid(candidate,current)&&sameCurrent(map,current);
 }
 bool matches(const Scope& candidate,const Current& current)const noexcept {
  return phase==Phase::Ready&&matchesPlacement(candidate,current);
 }
};
struct Book {
 enum { Capacity=4 };
 Entry entries[Capacity]{};
 Entry* find(const Key& k)noexcept {for(auto& e:entries)if(e.phase!=Entry::Phase::Empty&&same(e.domain.key,k))return &e;return nullptr;}
 const Entry* find(const Key& k)const noexcept {for(const auto& e:entries)if(e.phase!=Entry::Phase::Empty&&same(e.domain.key,k))return &e;return nullptr;}
 bool open(const Scope& d,const Current& c,uint32_t frame)noexcept {
  if(auto* prior=find(d.key)){prior->phase=Entry::Phase::Invalid;return false;} // repeated Map in one domain is ambiguous
  for(auto& e:entries)if(e.phase==Entry::Phase::Empty)return e.open(d,c,frame);
  return false; // never evict a live domain to make room
 }
 void close(const Key& k)noexcept {if(auto* e=find(k))e->clear();}
 void clear()noexcept {for(auto& e:entries)e.clear();}
};
} // namespace mapreceipt
