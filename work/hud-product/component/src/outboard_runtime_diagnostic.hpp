#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

// Reporting-only value receipts. Saved addresses are never dereferenced and do
// not grant side, movement, shader, or final-draw authority.
namespace hudoutboard {
struct Key {uint32_t node=0,frame=0;uint64_t serial=0;bool same(const Key& o)const noexcept{return node&&serial&&node==o.node&&frame==o.frame&&serial==o.serial;}};
struct Scope {Key key{};uint32_t mapBranch=0;bool open=true;};
struct Row {
 Key domain{};uint32_t node=0,frame=0,branch=0,kind=0,valid=0,fullCanvas=0,leaves=0,evidence=0;
 uint32_t inGame=0,passive=0,owner=0,blocked=0,barrier=0,nameValid=0;float ownShift=0,inheritedShift=0,bounds[4]{};char name[48]{};
};
struct SavedRow {Row row{};bool prior=false;};
struct Trace {
 enum {RingSize=256,Scopes=4,MaxRows=256,MaxAttempts=16,MaxTraces=3,StartMs=1500,IntervalMs=1500};
 Row ring[RingSize]{};SavedRow rows[MaxRows]{};unsigned next=0,count=0,overwrites=0,rowCount=0,rowOverflow=0,scopeCount=0;
 unsigned attempts=0,traces=0;uint32_t nextAttemptMs=StartMs,attemptElapsed=0,miniNode=0;uint64_t lastOuterSerial=0;float miniRect[4]{};Scope scopes[Scopes]{};bool active=false;
 static bool eligible(bool open,bool armed,bool passive,bool sameMap)noexcept{return open&&armed&&passive&&sameMap;}
 bool exhausted()const noexcept{return traces>=MaxTraces||attempts>=MaxAttempts;}
 // Schedule at most one precursor traversal per interval, and only for
 // an outer domain where an outboard map was actually observed. A node
 // address is only a sampling hint; begin() still requires live serials.
 uint32_t priorNode=0,priorAfter=0;
 uint64_t priorSerial=0;
 bool wantsExit()const noexcept{return active||priorSerial!=0;}
 void startPrior(uint32_t elapsed,uint32_t node,uint64_t serial)noexcept {
  if(!node||priorNode!=node||!serial||wantsExit()||!due(elapsed)||elapsed<priorAfter)return;
  priorSerial=serial;priorAfter=elapsed+IntervalMs;
  next=count=overwrites=0;
 }
 void closePrior(uint64_t serial)noexcept {if(serial==priorSerial)priorSerial=0;}
 bool due(uint32_t elapsed)const noexcept{return !active&&!exhausted()&&elapsed>=nextAttemptMs;}
 void observe(const Row& row)noexcept {
  if(!row.domain.node||!row.domain.serial||!row.node)return;
  ring[next]=row;next=(next+1)%RingSize;if(count<RingSize)++count;else ++overwrites;
 }
 int scopeIndex(const Key& key)const noexcept {for(unsigned i=0;i<scopeCount;++i)if(scopes[i].key.same(key))return int(i);return -1;}
 void save(const Row& row,bool prior)noexcept {
  // One native exit can be nested in several observed domains. Keep its
  // nearest active-map domain, not four copies of the same exit.
  for(unsigned i=0;i<rowCount;++i)if(rows[i].row.node==row.node&&rows[i].row.frame==row.frame){
   if(scopeIndex(row.domain)<=scopeIndex(rows[i].row.domain)){rows[i].row=row;rows[i].prior=prior;}return;
  }
  if(rowCount<MaxRows){rows[rowCount].row=row;rows[rowCount++].prior=prior;}else ++rowOverflow;
 }
 bool begin(uint32_t elapsed,uint32_t mini,const float* rect,const Scope* input,unsigned n)noexcept {
  if(!due(elapsed)||!mini||!rect||!input||!n||n>Scopes)return false;
  for(unsigned i=0;i<n;++i){const auto& key=input[i].key;if(!key.node||!key.frame||!key.serial||!input[i].mapBranch)return false;for(unsigned j=0;j<i;++j)if(key.same(input[j].key))return false;}
  if(input[n-1].key.serial==lastOuterSerial)return false; // a new live traversal, not the same stack after a delay
  priorNode=input[n-1].key.node;priorSerial=0;
  miniNode=mini;std::memcpy(miniRect,rect,sizeof miniRect);std::memcpy(scopes,input,n*sizeof(Scope));scopeCount=n;for(unsigned i=0;i<n;++i)scopes[i].open=true;active=true;
  rowCount=rowOverflow=0;attemptElapsed=elapsed;lastOuterSerial=input[n-1].key.serial;++attempts;nextAttemptMs=elapsed+IntervalMs;
  const unsigned first=(next+RingSize-count)%RingSize;
  for(unsigned i=0;i<count;++i){const auto& row=ring[(first+i)%RingSize];if(scopeIndex(row.domain)>=0)save(row,true);}
  return true;
 }
 bool append(const Row& row)noexcept {const int i=scopeIndex(row.domain);if(!active||i<0||!scopes[i].open)return false;save(row,false);return true;}
 bool nearby(const Row& row)const noexcept {
  const int index=scopeIndex(row.domain);if(index<0||row.branch==scopes[index].mapBranch||!row.inGame||!row.passive||!row.valid||row.fullCanvas||!row.leaves)return false;
  const float l=row.bounds[0],t=row.bounds[1],r=row.bounds[2],b=row.bounds[3];
  if(!std::isfinite(l)||!std::isfinite(t)||!std::isfinite(r)||!std::isfinite(b)||!(r>l&&b>t))return false;
  // A loose neighbourhood is diagnostic selection, not proof of association.
  const float pad=64.f;return r>miniRect[0]-pad&&l<miniRect[0]+miniRect[2]+pad&&b>miniRect[1]-pad&&t<miniRect[1]+miniRect[3]+pad;
 }
 bool visible()const noexcept {for(unsigned i=0;i<rowCount;++i)if(nearby(rows[i].row))return true;return false;}
 // Called before clearing scope metadata so visibility remains meaningful.
 bool finishIfLast(const Key& key,bool& hasVisible)noexcept {
  if(!active||scopeIndex(key)<0)return false;
  unsigned remaining=0;for(unsigned i=0;i<scopeCount;++i)if(scopes[i].open&&!scopes[i].key.same(key))++remaining;
  if(remaining){for(unsigned i=0;i<scopeCount;++i)if(scopes[i].key.same(key))scopes[i].open=false;return false;}
  hasVisible=visible();return true;
 }
 void finish(bool emitted)noexcept {if(emitted&&traces<MaxTraces)++traces;active=false;scopeCount=0;}
 void abandon()noexcept {active=false;scopeCount=0;priorSerial=0;priorNode=0;}
};
}
