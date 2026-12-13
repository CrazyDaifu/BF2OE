#pragma once
#include "batch_core.hpp"
#include "map_companion_role.hpp"
#include "wide_map_receipt.hpp"

namespace mapreceipt {
struct DrawAncestor {Key key{};uint32_t branch=0;};
enum class DrawPathEnd { Unavailable, Root, Barrier, Capacity };
struct DrawPath {
 enum { MaxAncestors=8 };
 DrawAncestor ancestors[MaxAncestors]{};
 unsigned size=0;DrawPathEnd end=DrawPathEnd::Unavailable;
 bool startsAt(const Key& key,uint32_t branch)const noexcept {
  return size&&same(ancestors[0].key,key)&&ancestors[0].branch==branch;
 }
};
// Copy the eligible prefix of the paired layout stack, nearest domain first.
// Each branch is the next paired frame under that domain, so no missing Show
// or wrapper frame is inferred. Common ancestry alone grants no placement.
template<class Frame> DrawPath captureDrawPath(const Frame* frames,const uint64_t* serials,unsigned depth,
 unsigned index,uint32_t splitKind,uint32_t mapBarrier)noexcept {
 DrawPath result;
 if(!frames||!serials||depth>64||index>=depth)return result;
 for(unsigned i=index;i>0;--i){const auto& parent=frames[i-1];
  if(!parent.inGame||!parent.passiveAllowed||parent.owner||parent.argument||parent.shift){
   result.end=DrawPathEnd::Barrier;return result;
  }
  if(parent.domain){
   if(parent.blocked||uint32_t(parent.kind)!=splitKind||!parent.node||!parent.frame||!serials[i-1]||!frames[i].node){
    result.end=DrawPathEnd::Barrier;return result;
   }
   if(result.size==DrawPath::MaxAncestors){result.end=DrawPathEnd::Capacity;return result;}
   result.ancestors[result.size++]={{parent.node,parent.frame,serials[i-1]},frames[i].node};
  }else if(parent.blocked&&uint32_t(parent.barrierReason)!=mapBarrier){
   result.end=DrawPathEnd::Barrier;return result;
  }
 }
 result.end=DrawPathEnd::Root;return result;
}

// A preserved wide companion refers to an exact earlier Map packet. Ordinary
// companions retain the geometry decision and live domain for comparison
// with an independently observed Map, which may draw in either order.
struct DrawOrigin {
 Key domain{};PacketRange mapPacket{};
 uint32_t map=0,branch=0,node=0,frame=0;
 bool companion=false;
 bool ordinary=false;uint32_t manager=0,roles=0;int side=0;
 float appliedX=0;Rect rect{};
 uint32_t parent[5]{};bool layoutUsesMap=false;
 DrawPath path{};
 uint32_t viewportWidth=0,viewportHeight=0;
 uint64_t mapCall=0;
 Key producerScope{};bool producerInside=false;
};
enum class DrawSampleLane : unsigned { WideMap, WideCompanion, OrdinaryMap, Frame, Header, Footer, Mixed, Count };
inline DrawSampleLane drawLane(bool companion,bool ordinary,uint32_t roles)noexcept {
 using Role=hudanchor::MiniMapCompanionRole;
 using Lane=DrawSampleLane;
 if(!ordinary)return companion?Lane::WideCompanion:Lane::WideMap;
 if(!companion)return Lane::OrdinaryMap;
 if(roles==uint32_t(Role::Frame))return Lane::Frame;
 if(roles==uint32_t(Role::Header))return Lane::Header;
 if(roles==uint32_t(Role::Footer))return Lane::Footer;
 constexpr uint32_t known=uint32_t(Role::Frame)|uint32_t(Role::Header)|uint32_t(Role::Footer);
 return roles&&!(roles&~known)?Lane::Mixed:Lane::Count;
}
enum class DrawOutcome { Unproven, NativePending, Corrected, CorrectionFailed };
struct DrawInterval {
 DrawOrigin origin;PacketRange packet;uint32_t positions[6][3]{};
 bool xyzChecked=false;DrawSampleLane lane=DrawSampleLane::Count;
};
struct RetainedMapDraw {
 DrawInterval interval{};DrawOutcome outcome=DrawOutcome::Unproven;
 uint32_t thread=0,batchCount=0;bool ticket=false,truncated=false,reported=false;
};

// Wide maps can flush long before a companion uses their geometry. Keep a
// bounded recent draw record and publish it only when that exact packet is
// referenced by a companion. Never reuse this for placement.
struct RetainedMapDraws {
 enum { Capacity=16 };
 RetainedMapDraw entries[Capacity]{};unsigned next=0;
 RetainedMapDraw* find(const DrawOrigin& origin,uint32_t thread)noexcept {
  if(!origin.mapCall)return nullptr;
  for(auto& entry:entries){const auto& candidate=entry.interval.origin;
   if(entry.thread==thread&&candidate.map==origin.map&&candidate.mapCall==origin.mapCall&&
      same(candidate.domain,origin.domain)&&samePacket(entry.interval.packet,origin.mapPacket))return &entry;
  }
  return nullptr;
 }
 void store(const DrawInterval& interval,DrawOutcome outcome,const hud_batch::Draw& draw,
  bool ticket,bool truncated)noexcept {
  if(interval.lane!=DrawSampleLane::WideMap||!interval.origin.mapCall||find(interval.origin,draw.thread))return;
  entries[next]={interval,outcome,draw.thread,draw.count,ticket,truncated,false};
  next=(next+1)%Capacity;
 }
};

// Reporting only. Retain at most one batch's selected intervals. Reuse the
// native upload/final-entry ticket without reading saved node or frame memory.
struct DrawEvidence {
 enum { Capacity=8, PerRole=12, OrdinaryPerBatch=2 };
 DrawInterval intervals[Capacity]{};
 uint64_t generation=0;uint32_t quad=0,thread=0;
 unsigned size=0,reported[unsigned(DrawSampleLane::Count)]{};bool truncated=false;

 bool wantsLane(DrawSampleLane lane)const noexcept {return lane!=DrawSampleLane::Count&&reported[unsigned(lane)]<PerRole;}
 bool wants(bool companion,bool ordinary=false,uint32_t roles=0)const noexcept {
  if(companion&&ordinary&&!roles)
   return wantsLane(DrawSampleLane::Frame)||wantsLane(DrawSampleLane::Header)||wantsLane(DrawSampleLane::Footer);
  return wantsLane(drawLane(companion,ordinary,roles));
 }
 bool matches(uint64_t gen,uint32_t q,uint32_t tid)const noexcept {
  return size&&generation==gen&&quad==q&&thread==tid;
 }
 bool record(const DrawOrigin& origin,const PacketRange& packet,uint32_t tid,const uint32_t (*positions)[3])noexcept {
  const auto lane=drawLane(origin.companion,origin.ordinary,origin.roles);
  if(!wantsLane(lane)||!same(origin.domain,origin.domain)||!origin.map||!origin.branch||!origin.node||!origin.frame||
     !packet.generation||!packet.quad||!tid||!positions||
     (packet.count!=3&&packet.count!=6)||uint64_t(packet.first)+packet.count>=hud_batch::Capacity)return false;
  const auto& map=origin.mapPacket;
  if(!origin.companion){
   if(origin.node!=origin.map||!samePacket(map,packet))return false;
  }else if(origin.node==origin.map)return false;
  if(origin.ordinary){
   const auto& rect=origin.rect;
   if(!origin.manager||(origin.side!=-1&&origin.side!=1)||!std::isfinite(origin.appliedX)||!origin.appliedX||
      !std::isfinite(rect.x)||!std::isfinite(rect.y)||!std::isfinite(rect.w)||!std::isfinite(rect.h)||
      rect.w<=0||rect.h<=0||origin.companion!=(origin.roles!=0)||(origin.companion&&map.generation))return false;
  }else if(origin.companion&&(!samePacket(map,map)||map.generation>packet.generation||
     (map.generation==packet.generation&&(map.quad!=packet.quad||uint64_t(map.first)+map.count>packet.first))))return false;
  if(generation!=packet.generation){generation=packet.generation;quad=packet.quad;thread=tid;size=0;truncated=false;}
  if(quad!=packet.quad||thread!=tid)return false;
  if(size==Capacity){truncated=true;return false;}
  unsigned used=0;
  for(unsigned i=0;i<size;++i)if(intervals[i].lane==lane)++used;
  if(used+reported[unsigned(lane)]>=PerRole||(origin.ordinary&&used>=OrdinaryPerBatch)){
   truncated=true;return false;
  }
  auto& interval=intervals[size++];interval={};interval.origin=origin;interval.packet=packet;
  interval.lane=lane;
  std::memcpy(interval.positions,positions+packet.first,packet.count*sizeof interval.positions[0]);
  return true;
 }
 template<class Read> void upload(uint64_t gen,const hud_batch::Upload& upload,bool ticket,Read& read)noexcept {
  if(!matches(gen,upload.quad,upload.thread))return;
  for(unsigned i=0;i<size;++i){auto& interval=intervals[i];const auto& packet=interval.packet;
   interval.xyzChecked=ticket&&uint64_t(packet.first)+packet.count<=upload.count;
   for(uint32_t j=0;j<packet.count&&interval.xyzChecked;++j)for(unsigned axis=0;axis<3;++axis){
    const auto address=uint64_t(quad)+0x64u+uint64_t(packet.first+j)*hud_batch::Stride+4u*axis;
    uint32_t value=0;
    if(address>UINT32_MAX-3u||!read(uint32_t(address),value)||value!=interval.positions[j][axis]){
     interval.xyzChecked=false;break;
    }
   }
  }
 }
 template<class Report> void finish(uint64_t gen,const hud_batch::Draw& draw,bool ticket,DrawOutcome outcome,Report&& report,
  bool retainWideMaps=false)noexcept {
  if(!matches(gen,draw.quad,draw.thread)||!draw.ordinary)return;
  for(unsigned i=0;i<size;++i){const auto& interval=intervals[i];
   if(!wantsLane(interval.lane))continue;
   const bool linked=ticket&&interval.xyzChecked&&uint64_t(interval.packet.first)+interval.packet.count<=draw.count;
   if(!retainWideMaps||interval.lane!=DrawSampleLane::WideMap)++reported[unsigned(interval.lane)];
   report(interval,linked?outcome:DrawOutcome::Unproven);
  }
  size=0;truncated=false;
 }
};
}
