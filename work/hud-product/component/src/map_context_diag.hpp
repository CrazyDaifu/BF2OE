#pragma once
#include <cstdint>
#include <cstring>

// Diagnostic-only paired Map -> candidate snapshots. Values and addresses
// are labels; no observation grants HUD placement or final-draw authority.
namespace mapdiag {
struct Key {uint32_t node=0,frame=0;uint64_t serial=0;};
inline bool same(const Key& a,const Key& b) noexcept {
 return a.node && a.frame && a.serial && a.node==b.node && a.frame==b.frame && a.serial==b.serial;
}
struct Context {uint32_t observed=0,clear=0,reason=0,node=0,count=0;};
struct Map {
 uint32_t map=0,frame=0,tid=0,manager=0,managerMap=0,managerValid=0;float parent[5]{},rect[4]{};uint32_t parentValid=0;
 Context context{};
};
struct Scope {Key key{};uint32_t branch=0;float parent[5]{};uint32_t parentValid=0;bool open=true;};
struct Append {
 uint64_t generation=0;uint32_t count=0,delta=0,quad=0,mask=0,firstX=0,firstY=0;
 uint32_t packetReadable=0,nearestFrame=0,nearestKind=0;Context nearestContext{};
};
struct Candidate {
 Key domain{};uint32_t node=0,frame=0,branch=0,tid=0,manager=0,managerMap=0,managerValid=0;float parent[5]{},bounds[4]{};
 uint32_t parentValid=0,layoutValid=0,freshEqual=0,treeAttempted=0,treeClear=0,treeReason=0,treeNode=0;
 uint32_t freshReason=0,freshBudgetFailure=0,freshReadFailed=0,freshReadLimited=0,freshVisited=0;
 uint32_t treeReads=0,treeVisited=0,treeBudgetFailure=0,readFailed=0,readLimited=0;Context context{};
};
struct Capture {
 enum {MaxScopes=4,MaxAttempts=16,MaxRecords=3,MaxAppend=256,MaxIoFailures=4};
 Map map{};Scope scopes[MaxScopes]{};unsigned count=0,attempt=0,emitted=0,appends=0,ioFailures=0;
 Append first{};bool active=false,overflow=false;
 void begin(unsigned id,const Map& m,const Scope* s,unsigned n) noexcept {
  active=false;count=0;appends=0;overflow=false;first={};map={};
  if(!id||id>MaxAttempts||emitted>=MaxRecords||ioFailures>=MaxIoFailures||!m.map||!m.frame||!m.tid||!s||!n||n>MaxScopes)return;
  for(unsigned i=0;i<n;++i){if(!same(s[i].key,s[i].key)||!s[i].branch)return;
   for(unsigned j=0;j<i;++j)if(same(s[i].key,s[j].key))return;}
  map=m;std::memcpy(scopes,s,n*sizeof(Scope));count=n;for(unsigned i=0;i<n;++i)scopes[i].open=true;attempt=id;active=true;
 }
 void append(uint32_t tid,uint32_t activeMap,const Append& a) noexcept {
  if(!active||tid!=map.tid||activeMap!=map.map)return;
  if(appends==MaxAppend){overflow=true;return;}
  if(!appends)first=a;++appends;
 }
 const Scope* matched(const Candidate& c) const noexcept {
  if(!active||emitted>=MaxRecords||ioFailures>=MaxIoFailures||c.tid!=map.tid||!c.node||!c.frame||!c.branch)return nullptr;
  for(unsigned i=0;i<count;++i)if(same(scopes[i].key,c.domain))return scopes[i].open&&scopes[i].branch!=c.branch?&scopes[i]:nullptr;
  return nullptr;
 }
 // A failed open, write or close must not consume a successful-record slot.
 // Stop further IO after repeated failures, until the next process start.
 void finishIo(bool success) noexcept {
  if(!active)return;
  if(success){if(emitted<MaxRecords)++emitted;ioFailures=0;active=false;return;}
  if(ioFailures<MaxIoFailures)++ioFailures;if(ioFailures>=MaxIoFailures)active=false;
 }
 void close(const Key& k) noexcept {unsigned remain=0;for(unsigned i=0;i<count;++i){if(same(scopes[i].key,k))scopes[i].open=false;if(scopes[i].open)++remain;}if(!remain)active=false;}
 void clear() noexcept {active=false;}
};
// Read-only caller-provided live frame arrays. This only links one observed
// Map append to its still-live entry and a still-open observed domain branch.
template<class Frame> bool scopeCurrent(const Capture& c,const Frame* frames,const uint64_t* serials,
                                       unsigned depth,uint32_t mapKind,bool broken)noexcept {
 if(!c.active||!frames||!serials||!depth||broken)return false;
 unsigned mapIndex=depth;
 for(unsigned i=0;i<depth;++i)if(frames[i].node==c.map.map&&frames[i].frame==c.map.frame&&uint32_t(frames[i].kind)==mapKind){
  if(mapIndex!=depth)return false;mapIndex=i;}
 if(mapIndex==depth)return false;
 for(unsigned i=0;i<mapIndex;++i)for(unsigned j=0;j<c.count;++j){const auto& s=c.scopes[j];
  if(s.open&&s.key.node==frames[i].node&&s.key.frame==frames[i].frame&&s.key.serial==serials[i]&&
     i+1<depth&&frames[i+1].node==s.branch)return true;}
 return false;
}
}
