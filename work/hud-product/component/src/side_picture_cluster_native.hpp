#pragma once
#include "side_picture_cluster.hpp"
#include <cstring>
#include <cstdint>

// Strict, fresh value-only prototype. No role strings, assets, MOD identities,
// names or digests. Separate predicate objects may still share an underlying
// binding; this is geometric evidence, not proof of independent semantics.
// It proves only one exact native Split domain consisting of
// direct Picture Transform branches and transparent native Show nodes. Exact
// native Map, Button and nested Split sibling branches are barriers whose
// children are never traversed. An unknown target branch remains unknown.
namespace hudsidecluster {
struct ScanRequest {
 uint32_t domain=0,frame=0,target=0,targetFrame=0,targetParentPointer=0,exe=0;
 float domainParent[5]{},targetParent[5]{};
 float width=0,height=0;
 bool passiveScene=false,wideViewport=false,hasOwner=false,blocked=false;
};
// Segment complete means the chain was examined, not every branch accepted.
struct ScanResult {int side=0;unsigned visited=0,pictures=0,skippedBarriers=0,rejectedBranches=0;bool siblingChainComplete=false,candidateSegmentComplete=false;};

// `stillCurrent` must synchronously re-prove the actual current passive scene,
// viewport, target/domain frames on the same live ancestor stack, exact target
// parent storage and lack of intervening owner/barrier. It is invoked before
// and after the scan; snapshot booleans alone are not sufficient.
template<class Read,class Fresh> ScanResult scanNative(const ScanRequest& q,Read& read,Fresh&& stillCurrent)noexcept {
 ScanResult out;
 // This is an optional per-indicator, same-traversal proof. Reject larger
 // domains rather than adding an unbounded scan to the rendering hot path.
 enum {MaxNodes=128,MaxDepth=32,MaxPictures=32};
 if(!q.domain||!q.frame||!q.target||!q.targetFrame||!q.targetParentPointer||!q.exe||q.exe>UINT32_MAX-0x54a44b||
    q.domain>UINT32_MAX-15||q.frame>UINT32_MAX-0x13||q.targetFrame>UINT32_MAX-0x13||q.targetParentPointer>UINT32_MAX-19||
    !q.passiveScene||!q.wideViewport||q.hasOwner||q.blocked||!stillCurrent())return out;
 for(float f:q.domainParent)if(!std::isfinite(f))return out;
 for(float f:q.targetParent)if(!std::isfinite(f))return out;
 uint32_t domainV=0,domainChild=0,storage=0,word=0;
 if(!read(q.domain,domainV)||domainV!=q.exe+0x5377d0||!read(q.domain+8,domainChild)||!domainChild||
    !read(q.frame+0x10,storage)||!storage||storage>UINT32_MAX-19)return out;
 for(unsigned i=0;i<5;++i){float f=0;if(!read(storage+4*i,word))return out;std::memcpy(&f,&word,4);if(f!=q.domainParent[i])return out;}
 if(!read(q.targetFrame+0x10,word)||word!=q.targetParentPointer)return out;
 for(unsigned i=0;i<5;++i){float f=0;if(!read(q.targetParentPointer+4*i,word))return out;std::memcpy(&f,&word,4);if(f!=q.targetParent[i])return out;}
 uint32_t domainDraw=0;if(!read(domainV+0x54,domainDraw)||domainDraw!=q.exe+0x4358f0)return out;
 struct Work {uint32_t node,branch;unsigned depth,candidate;Rect parent;bool hasCandidate;uint32_t show;};
 Work todo[MaxNodes];unsigned pending=1;todo[0]={domainChild,0,1,0,{q.domainParent[0],q.domainParent[1],q.domainParent[2],q.domainParent[3]},false,false};
 struct Stamp {uint32_t node=0,v=0,draw=0,sibling=0,addresses[6]{},values[6]{};unsigned extra=0;};
 Stamp stamps[MaxNodes]{};unsigned count=0;Picture pictures[MaxPictures]{};unsigned leaves[MaxPictures]{};bool bad[MaxPictures]{};
 ShowScope shows[MaxNodes]{};unsigned showCount=0;
 unsigned segments[MaxPictures]{},segment=1,pictureCount=0;
 bool targetParentMatched=false;uint32_t targetV=0,targetChild=0,targetSibling=0,targetWords[4]{};
 while(pending){const Work w=todo[--pending];const uint32_t node=w.node;
  if(!node||node>UINT32_MAX-0x2b||count==MaxNodes||w.depth>MaxDepth)return out;
  for(unsigned i=0;i<count;++i)if(stamps[i].node==node)return out;
  uint32_t v=0,draw=0,sibling=0,child=0;
  if(!read(node,v)||!v||v>UINT32_MAX-0x6b||!read(v+0x54,draw)||!read(node+4,sibling))return out;
  Stamp& stamp=stamps[count++];stamp.node=node;stamp.v=v;stamp.draw=draw;stamp.sibling=sibling;out.visited=count;
  auto extra=[&](uint32_t address,uint32_t& value)noexcept {if(stamp.extra==6||!read(address,value))return false;
   stamp.addresses[stamp.extra]=address;stamp.values[stamp.extra++]=value;return true;};
  auto push=[&](const Work& next)noexcept {if(pending==MaxNodes)return false;todo[pending++]=next;return true;};
  if(draw==q.exe+0x435df0){
   // A Show controls its downstream +4 chain; alpha==0 is deliberately not
   // skipped for structural evidence, and no predicate/binding is invoked.
   uint32_t predicate=0,predicateHead=0;
   if(v!=q.exe+0x5386c8||!extra(node+0x14,word)||showCount==MaxNodes||
      !extra(node+8,predicate)||!predicate||predicate>UINT32_MAX-3||
      !extra(predicate,predicateHead)||!predicateHead)return out;
   float alpha=0;std::memcpy(&alpha,&word,4);if(!std::isfinite(alpha))return out;
   shows[showCount++]={node,w.show,predicate};
   if(sibling&&!push({sibling,w.branch,w.depth+1,w.candidate,w.parent,w.hasCandidate,node}))return out;
   continue;
  }
  if((v==q.exe+0x530088||v==q.exe+0x54a1d0||v==q.exe+0x54a448)&&
     (draw==q.exe+0x42c240||draw==q.exe+0x42c4e0)){
   uint32_t callback=0;if(!extra(v+0x68,callback)||callback!=q.exe+0xd2ab0)return out;
   if(sibling&&!push({sibling,w.branch,w.depth,w.candidate,w.parent,w.hasCandidate,w.show}))return out;
   continue;
  }
  if(draw==q.exe+0x42d340&&v==q.exe+0x535ec8){
   uint32_t callback=0;
   if(w.hasCandidate){bad[w.candidate]=true;++segment;if(sibling&&!push({sibling,w.branch,w.depth,w.candidate,w.parent,true,w.show}))return out;continue;}
   if(!extra(v+0x68,callback)||callback!=q.exe+0xd2ab0||!extra(node+8,child)||!child)return out;
   Rect local;uint32_t coords[4];
   if(!hudnative::readTransformRect(node,extra,local,coords))return out;
   const Rect r=hudnative::composeTransform(w.parent,local);if(!finite(r)||pictureCount==MaxPictures)return out;
   const unsigned index=pictureCount++;segments[index]=segment;pictures[index].node=node;pictures[index].branch=node;pictures[index].bounds=r;
   pictures[index].ordinaryTransform=true;pictures[index].passive=true;pictures[index].showControlled=w.show!=0;pictures[index].showScope=w.show;
   if(node==q.target){
    targetParentMatched=w.parent.x==q.targetParent[0]&&w.parent.y==q.targetParent[1]&&w.parent.w==q.targetParent[2]&&w.parent.h==q.targetParent[3];
    targetV=v;targetChild=child;targetSibling=sibling;std::memcpy(targetWords,coords,sizeof coords);
   }
   if(sibling&&!push({sibling,w.branch,w.depth,0,w.parent,false,w.show}))return out;
   if(!push({child,node,w.depth+1,index,r,true,w.show}))return out;
   continue;
  }
  if(draw==q.exe+0x42bc60&&v==q.exe+0x535128){
   uint32_t callback=0,absolute=0;if(!w.hasCandidate||!extra(v+0x68,callback)||callback!=q.exe+0x3acab0||
      !extra(node+12,absolute))return out;
   if((absolute&255)||++leaves[w.candidate]!=1)bad[w.candidate]=true;
   pictures[w.candidate].nativePicture=true;
   if(w.show){pictures[w.candidate].showControlled=true;pictures[w.candidate].showScope=w.show;}
   if(sibling&&!push({sibling,w.branch,w.depth,w.candidate,w.parent,true,w.show}))return out;
   continue;
  }
  // A proven unrelated native Map, Button, or nested Split remains an opaque
  // independent barrier. We never visit its children. Unknown non-candidate
  // branches make the full sibling-chain evidence incomplete.
  const bool map=v==q.exe+0x530188&&draw==q.exe+0x42d340;
  const bool split=v==q.exe+0x5377d0&&draw==q.exe+0x4358f0;
  uint32_t callback=0;
  const bool button=v==q.exe+0x538c88&&draw==q.exe+0x42bc60&&extra(v+0x68,callback)&&callback==q.exe+0x3d0d20;
  if(w.hasCandidate){bad[w.candidate]=true;++segment;if(sibling&&!push({sibling,w.branch,w.depth,w.candidate,w.parent,true,w.show}))return out;continue;}
  if(!map&&!split&&!button)return out;
  ++out.skippedBarriers;
  if(map&&(!extra(v+0x68,callback)||callback!=q.exe+0x384a80))return out;
  ++segment; // Never borrow neighbours across a native barrier.
  if(sibling&&!push({sibling,w.branch,w.depth,0,w.parent,false,w.show}))return out;
 }
 out.pictures=pictureCount;if(!targetParentMatched)return out;
 unsigned targetSegment=0;for(unsigned i=0;i<pictureCount;++i)if(pictures[i].node==q.target)targetSegment=segments[i];
 if(!targetSegment)return out;
 for(unsigned i=0;i<pictureCount;++i)if(leaves[i]!=1||bad[i]){pictures[i].nativePicture=false;++out.rejectedBranches;}
 Picture segmentPictures[MaxPictures]{};unsigned segmentCount=0;
 for(unsigned i=0;i<pictureCount;++i)if(segments[i]==targetSegment)segmentPictures[segmentCount++]=pictures[i];
 uint32_t verify=0;
 if(!read(q.domain,verify)||verify!=domainV||!read(q.domain+8,verify)||verify!=domainChild||
    !read(q.frame+0x10,verify)||verify!=storage||!read(q.target,verify)||verify!=targetV||
    !read(q.target+8,verify)||verify!=targetChild||!read(q.target+4,verify)||verify!=targetSibling)return out;
 for(unsigned i=0;i<5;++i){float f=0;if(!read(storage+4*i,verify))return out;std::memcpy(&f,&verify,4);if(f!=q.domainParent[i])return out;}
 if(!read(q.targetFrame+0x10,verify)||verify!=q.targetParentPointer)return out;
 for(unsigned i=0;i<5;++i){float f=0;if(!read(q.targetParentPointer+4*i,verify))return out;std::memcpy(&f,&verify,4);if(f!=q.targetParent[i])return out;}
 for(unsigned i=0;i<4;++i)if(!read(q.target+12+4*i,verify)||verify!=targetWords[i])return out;
 // Require the complete inspected sibling chain and each candidate's fields to
 // remain unchanged before using this one-call evidence; never retain it.
 for(unsigned i=0;i<count;++i){const auto& s=stamps[i];
  if(!read(s.node,verify)||verify!=s.v||!read(s.node+4,verify)||verify!=s.sibling||
     !read(s.v+0x54,verify)||verify!=s.draw)return out;
  for(unsigned j=0;j<s.extra;++j)if(!read(s.addresses[j],verify)||verify!=s.values[j])return out;
 }
 if(!stillCurrent())return out;
 Evidence e;e.pictures=segmentPictures;e.count=segmentCount;e.target=q.target;e.domain=q.domain;e.shows=shows;e.showCount=showCount;
 e.width=q.width;e.height=q.height;
 e.siblingChainComplete=e.sameLiveDomain=e.passiveScene=e.wideViewport=true;
 out.siblingChainComplete=true;out.candidateSegmentComplete=true;out.side=candidate(e);return out;
}
}
