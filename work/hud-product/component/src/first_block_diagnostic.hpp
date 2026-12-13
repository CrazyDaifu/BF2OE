#pragma once

// Optional bounded observation of actual first-block transitions. This header
// contains no positioning decisions and can be used without changing policy.
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace hudfirstblock {
constexpr unsigned kMaxRecords = 32;
constexpr unsigned kMaxAncestors = 8;
constexpr int kUnknownChoice = -1;

// Source identifies the block call site, not the topology failure enum. In
// particular FullCanvas and ManualOrOverscan can both carry failure=None.
enum class Source : uint32_t { Parent, Topology, FullCanvas, ManualOrOverscan, Interaction, Map, Other };
struct Ancestor {
 uint32_t node=0, kind=0, barrier=0;
 int areaSide=0;
 bool domain=false, owner=false, blocked=false, sidePartition=false;
 float shift=0;
};
enum class SideFailure : uint32_t { None, SplitVptr, MissingSplit, Flow, WeaponGui, Crossing, SplitConflict, SplitCallbackUnreadable, SplitCallbackNotEmpty };
// Populate during the same inspectLayout traversal that feeds the actual
// decision. Explicitly unknown until hooked; a fresh re-read is not equivalent.
struct SideProof {
 bool observed=false, haveLeft=false, haveRight=false, fullCanvas=false;
 uint32_t flowLeaves=0;
 SideFailure firstFailure=SideFailure::None;
 uint32_t node=0, vptr=0, nearestSplit=0, splitNode=0, splitVptr=0;
 bool splitCallbackReadable=false;uint32_t splitCallback=0;
 unsigned splitIndex=0, parentIndex=0, direct=0, subtree=0;
 bool leafFlow=false, leafWeaponGui=false;
 int leafSide=0;
 float leafRect[4]{};
 void splitVptrFailure(uint32_t n,uint32_t v) noexcept {
  observed=true;if(firstFailure==SideFailure::None){firstFailure=SideFailure::SplitVptr;node=n;vptr=v;}
 }
 void splitCallbackFailure(uint32_t n,uint32_t v,bool readable,uint32_t callback) noexcept {
  observed=true;if(firstFailure!=SideFailure::None)return;
  firstFailure=readable?SideFailure::SplitCallbackNotEmpty:SideFailure::SplitCallbackUnreadable;
  node=n;vptr=v;splitNode=n;splitVptr=v;splitCallbackReadable=readable;splitCallback=callback;
 }
 void leaf(uint32_t n,uint32_t v,uint32_t nearest,uint32_t sn,uint32_t sv,
           bool flow,bool weapon,int side,const float* rect) noexcept {
  observed=true;if(firstFailure!=SideFailure::None)return;
  SideFailure reason=!nearest?SideFailure::MissingSplit:flow?SideFailure::Flow:
                     weapon?SideFailure::WeaponGui:!side?SideFailure::Crossing:SideFailure::None;
  if(reason==SideFailure::None)return;
  firstFailure=reason;node=n;vptr=v;nearestSplit=nearest;splitNode=sn;splitVptr=sv;
  leafFlow=flow;leafWeaponGui=weapon;leafSide=side;
  if(rect)for(unsigned i=0;i<4;++i)leafRect[i]=rect[i];
 }
 void conflict(unsigned index,unsigned parent,unsigned d,unsigned sub,uint32_t sn,uint32_t sv) noexcept {
  observed=true;if(firstFailure!=SideFailure::None)return;
  firstFailure=SideFailure::SplitConflict;splitIndex=index;parentIndex=parent;direct=d;subtree=sub;splitNode=sn;splitVptr=sv;
 }
 void finish(bool left,bool right,bool canvas,uint32_t flows) noexcept {
  observed=true;haveLeft=left;haveRight=right;fullCanvas=canvas;flowLeaves=flows;
 }
};
struct Event {
 uint32_t node=0, frame=0, kind=0;
 Source source=Source::Other;
 uint32_t barrier=0;
 // -1 means choose() was not evaluated at this block call site.
 int choice=kUnknownChoice;
 bool inGame=false, passive=false, owner=false, sidePartition=false;
 int areaSide=0;
 bool layoutValid=false, independentSides=false, fullCanvas=false, nativeSplit=false;
 uint32_t leaves=0, flowLeaves=0, topologyFailure=0, failedNode=0, failedVptr=0, failedDraw=0, visited=0;
 float bounds[4]{};
 SideProof side{};
 // Ancestors are copied nearest first; total lets the log signal truncation.
 Ancestor ancestors[kMaxAncestors]{};
 unsigned ancestorCount=0, ancestorTotal=0;
};

// Call immediately before an actual block operation. Inherited and repeated
// blocked states are never attributed as new first blocks. The callback must
// consume the copied event synchronously; at most 32 calls occur per instance.
struct Recorder {
 unsigned emitted=0;
 struct Key {uint32_t node,leaves,flowLeaves; Source source; SideFailure failure; int choice; bool left,right,canvas,independent; float bounds[4];};
 Key keys[kMaxRecords]{};
 template<class Emit> bool observe(bool alreadyBlocked, const Event& event, Emit emit) noexcept {
  if(alreadyBlocked || !event.inGame || emitted>=kMaxRecords) return false;
  const Key key{event.node,event.leaves,event.flowLeaves,event.source,event.side.firstFailure,event.choice,event.side.haveLeft,event.side.haveRight,event.side.fullCanvas,event.independentSides,{event.bounds[0],event.bounds[1],event.bounds[2],event.bounds[3]}};
  for(unsigned i=0;i<emitted;++i){const auto& k=keys[i];if(k.node==key.node&&k.leaves==key.leaves&&k.flowLeaves==key.flowLeaves&&k.source==key.source&&k.failure==key.failure&&k.choice==key.choice&&k.left==key.left&&k.right==key.right&&k.canvas==key.canvas&&k.independent==key.independent&&k.bounds[0]==key.bounds[0]&&k.bounds[1]==key.bounds[1]&&k.bounds[2]==key.bounds[2]&&k.bounds[3]==key.bounds[3])return false;}
  Event copy=event;
  if(copy.ancestorCount>kMaxAncestors) copy.ancestorCount=kMaxAncestors;
  if(copy.ancestorTotal<copy.ancestorCount) copy.ancestorTotal=copy.ancestorCount;
  keys[emitted++]=key;
  emit(copy);
  return true;
 }
};

// A single record has a fixed maximum of eight ancestors and never depends on
// native strings. Returns false on truncation or formatting failure.
inline bool format(char* out, size_t cap, const Event& e) noexcept {
 if(!out || !cap) return false;
 int n=std::snprintf(out,cap,
  "source=%u node=0x%08x frame=0x%08x kind=%u barrier=%u choice=%d inGame=%u passive=%u owner=%u sidePartition=%u areaSide=%d layoutValid=%u independentSides=%u fullCanvas=%u nativeSplit=%u leaves=%u flowLeaves=%u failure=%u failedNode=0x%08x failedVptr=0x%08x failedDraw=0x%08x visited=%u bounds=%.4f,%.4f,%.4f,%.4f ancestors=%u/%u",
  unsigned(e.source),e.node,e.frame,e.kind,e.barrier,e.choice,unsigned(e.inGame),unsigned(e.passive),unsigned(e.owner),unsigned(e.sidePartition),e.areaSide,unsigned(e.layoutValid),unsigned(e.independentSides),unsigned(e.fullCanvas),unsigned(e.nativeSplit),e.leaves,e.flowLeaves,e.topologyFailure,e.failedNode,e.failedVptr,e.failedDraw,e.visited,double(e.bounds[0]),double(e.bounds[1]),double(e.bounds[2]),double(e.bounds[3]),e.ancestorCount,e.ancestorTotal);
 if(n<0 || size_t(n)>=cap) return false;
 size_t used=size_t(n);
 const SideProof& s=e.side;
 n=std::snprintf(out+used,cap-used," proofObserved=%u proofFailure=%u proofLeaf=0x%08x proofVptr=0x%08x nearestSplit=%u splitNode=0x%08x splitVptr=0x%08x splitCallbackReadable=%u splitCallback=0x%08x splitIndex=%u splitParent=%u direct=%u subtree=%u leafFlow=%u leafWeapon=%u leafSide=%d leafRect=%.4f,%.4f,%.4f,%.4f haveLeft=%u haveRight=%u proofCanvas=%u proofFlow=%u",
  unsigned(s.observed),unsigned(s.firstFailure),s.node,s.vptr,s.nearestSplit,s.splitNode,s.splitVptr,unsigned(s.splitCallbackReadable),s.splitCallback,s.splitIndex,s.parentIndex,s.direct,s.subtree,unsigned(s.leafFlow),unsigned(s.leafWeaponGui),s.leafSide,double(s.leafRect[0]),double(s.leafRect[1]),double(s.leafRect[2]),double(s.leafRect[3]),unsigned(s.haveLeft),unsigned(s.haveRight),unsigned(s.fullCanvas),s.flowLeaves);
 if(n<0 || size_t(n)>=cap-used) return false;
 used+=size_t(n);
 const unsigned count=e.ancestorCount<kMaxAncestors?e.ancestorCount:kMaxAncestors;
 for(unsigned i=0;i<count;++i){const auto& a=e.ancestors[i];
  n=std::snprintf(out+used,cap-used," a%u=0x%08x,%u,%d,%u,%u,%u,%u,%u,%.4f",i,a.node,a.kind,a.areaSide,unsigned(a.domain),unsigned(a.owner),unsigned(a.blocked),unsigned(a.sidePartition),a.barrier,double(a.shift));
  if(n<0 || size_t(n)>=cap-used) return false;
  used+=size_t(n);
 }
 return true;
}
}
