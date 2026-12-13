#pragma once
#include <cstdint>
#include "root_paint_stack.hpp"
namespace hudroot {
// Reporting only. No receipt grants layout/draw/input authority. All addresses
// below are copied values; upload/finalDraw never dereference a saved object.
enum class ReadStatus:uint32_t { Complete, Exe, Manager, ManagerType, OwnerMismatch, System, Child, ChildHeader, ChildSlots };
struct Root {
 uint32_t manager=0,managerVptr=0,system=0,systemVptr=0,child=0,childVptr=0,slots[4]{};
 ReadStatus status=ReadStatus::Exe;bool systemCandidate=false;
};
template<class Read> Root readRoot(uint32_t exe,uint32_t expectedManager,Read& read)noexcept {
 Root out;if(!exe||exe>UINT32_MAX-0x610893)return out;
 out.status=ReadStatus::Manager;
 if(!read(exe+0x610890,out.manager)||!out.manager||out.manager>UINT32_MAX-0xf7||!read(out.manager,out.managerVptr))return out;
 out.status=ReadStatus::ManagerType;if(out.managerVptr!=exe+0x526130)return out;
 out.status=ReadStatus::OwnerMismatch;if(!expectedManager||out.manager!=expectedManager)return out;
 out.status=ReadStatus::System;
 if(!read(out.manager+0xf4,out.system)||!out.system||out.system>UINT32_MAX-0x1b||!read(out.system,out.systemVptr))return out;
 // E019 fixes Node inheritance, not the live System/child subclass. Keep an
 // unexpected System vptr as evidence; only manager has a certified owner gate.
 out.systemCandidate=out.systemVptr==exe+0x535410;out.status=ReadStatus::Child;
 if(!read(out.system+0x18,out.child)||!out.child)return out;
 out.status=ReadStatus::ChildHeader;
 if(out.child>UINT32_MAX-3||!read(out.child,out.childVptr)||!out.childVptr||out.childVptr>UINT32_MAX-0x6f)return out;
 out.status=ReadStatus::ChildSlots;const uint32_t offsets[4]={0x50,0x54,0x58,0x6c};
 for(unsigned i=0;i<4;++i)if(!read(out.childVptr+offsets[i],out.slots[i]))return out;
 out.status=ReadStatus::Complete;return out;
}
struct Scope {
 uint32_t node=0,frame=0,kind=0,context=0,parentPointer=0,parent[5]{};uint64_t serial=0;
 bool contextRead=false,parentRead=false;
};
struct TransformProjection {unsigned topIndex=0;bool paired=false;};
// Exact ordered projection of the active native layout frames onto the
// Transform-only core frames. Split frames do not appear in the core stack.
template<class Runtime,class Core> TransformProjection projectTransforms(const Runtime& runtime,const Core& state)noexcept {
 if(runtime.depth>64||state.depth>64)return {};
 unsigned transforms=0,top=0;
 for(unsigned i=0;i<runtime.depth;++i){const auto& frame=runtime.frames[i];
  if(uint32_t(frame.kind)==0)continue;
  if(transforms>=state.depth||state.frames[transforms].node!=frame.node)return {};
  ++transforms;top=i;
 }
 return {top,transforms==state.depth};
}
struct PairedProducerScope {
 uint32_t node=0,frame=0,activeFrames=0,transformDepth=0,stackIndex=0;
 uint64_t serial=0;bool trailingSplit=false;
};
// Copy the innermost paired Transform/Map scope at a producer callback. A
// trailing Split means this Transform only surrounds the observed producer;
// neither case identifies an untracked Picture/Bar leaf.
template<class Runtime,class Core> PairedProducerScope pairedProducerScope(const Runtime& runtime,const Core& state,
 const uint64_t* serials,uint32_t thread)noexcept {
 if(!serials||!thread||state.thread!=thread||!state.depth||runtime.broken||state.invalid||state.stopped)return {};
 const auto projection=projectTransforms(runtime,state);
 if(!projection.paired)return {};
 const auto& frame=runtime.frames[projection.topIndex];const auto serial=serials[state.depth-1];
 if(!frame.node||!frame.frame||!serial)return {};
 return {frame.node,frame.frame,runtime.depth,state.depth,projection.topIndex,serial,
         projection.topIndex+1<runtime.depth};
}
template<class Runtime,class Core,class Split,class Read> Scope readScope(const Runtime& runtime,unsigned index,
 const Core& state,const uint64_t* serials,const Split& split,bool transformPaired,Read& read)noexcept {
 const auto& f=runtime.frames[index];Scope out;out.node=f.node;out.frame=f.frame;out.kind=uint32_t(f.kind);
 if(out.kind==0){
  if(!split.fault&&!split.overflow&&split.depth<=32){unsigned hits=0;
   for(unsigned i=0;i<split.depth;++i)if(split.frames[i].node==f.node&&split.frames[i].frame==f.frame){out.serial=split.frames[i].serial;++hits;}
   if(hits!=1)out.serial=0;
  }
 }else if(transformPaired){unsigned at=0;
  for(unsigned i=0;i<index;++i)if(uint32_t(runtime.frames[i].kind)!=0)++at;
  if(at<state.depth)out.serial=serials[at];
 }
 if(!out.serial||!f.frame||f.frame>UINT32_MAX-0x13)return out;
 out.contextRead=read(f.frame+8,out.context);
 out.parentRead=read(f.frame+0x10,out.parentPointer)&&out.parentPointer&&out.parentPointer<=UINT32_MAX-19;
 for(unsigned i=0;i<5&&out.parentRead;++i)out.parentRead=read(out.parentPointer+4*i,out.parent[i]);
 return out;
}
struct Producer {
 uint32_t first=0,count=0,activeFrames=0,rootMatches=0,thread=0;Root root{};Scope current{},rootScope{};
 hudpaintstack::Evidence paintStack{};
 bool scopeHealthy=false,pairedRoot=false,currentIsChild=false,contextIsSystem=false;
};
template<class Runtime,class Core,class Split,class Read> Producer capture(uint32_t exe,uint32_t manager,uint32_t thread,
 uint32_t first,uint32_t count,const Runtime& runtime,const Core& state,const uint64_t* serials,const Split& split,Read& read,
 uint32_t stackFrame=0,uint32_t stackLow=0,uint32_t stackHigh=0)noexcept {
 Producer out;out.first=first;out.count=count;out.thread=thread;out.root=readRoot(exe,manager,read);
 out.activeFrames=runtime.depth;
 out.scopeHealthy=!runtime.broken&&runtime.depth<=64&&!state.invalid&&!state.stopped&&state.depth<=64&&(!state.thread||state.thread==thread);
 if(!out.scopeHealthy)return out;
 const bool paired=projectTransforms(runtime,state).paired;
 if(runtime.depth)out.current=readScope(runtime,runtime.depth-1,state,serials,split,paired,read);
 if(out.root.status!=ReadStatus::Complete)return out;
 out.currentIsChild=out.current.node&&out.current.node==out.root.child;
 out.contextIsSystem=out.current.contextRead&&out.current.context==out.root.system;
 // This is diagnostic-only and runs synchronously within the producer hook.
 // A matching System paint ancestor does not prove the current root was the
 // root loaded at call entry; paintStack never grants draw/input authority.
 if(out.contextIsSystem&&out.current.serial&&stackFrame&&out.root.systemCandidate)
  out.paintStack=hudpaintstack::scan(stackFrame,stackLow,stackHigh,exe+0x42a290u,out.root.system,out.root.child,read);
 for(unsigned i=0;i<runtime.depth;++i)if(runtime.frames[i].node==out.root.child){
  ++out.rootMatches;out.rootScope=readScope(runtime,i,state,serials,split,paired,read);
 }
 const uint32_t body=out.rootScope.kind==0?0x4358f0:0x42d340;
 out.pairedRoot=out.rootMatches==1&&out.rootScope.serial&&out.root.slots[1]==exe+body;
 return out;
}
struct Journal {
 enum { MaxBatches=8,MaxProducers=16 };
 enum Flag:uint32_t { Noncontiguous=1,Truncated=2,UploadMismatch=4,FinalMismatch=8 };
 uint64_t generation=0;uint32_t quad=0,covered=0,size=0,flags=0,batches=0,uploadCount=0,uploadFrame=0;
 bool active=false,uploadSeen=false,uploadSucceeded=false,vertexReceiptMatched=false;
 Producer producers[MaxProducers]{};
 bool matches(uint64_t gen,uint32_t q)const noexcept{return active&&generation==gen&&quad==q;}
 bool wantsSnapshot(uint64_t gen,uint32_t q,uint32_t count,uint32_t delta)const noexcept {
  if(!gen||!q||count<delta||(delta!=3&&delta!=6))return false;
  return count==delta?(!active&&batches<MaxBatches):(matches(gen,q)&&size<MaxProducers);
 }
 template<class Runtime,class Core,class Split,class Read> void observe(bool window,uint64_t gen,uint32_t q,
  uint32_t count,uint32_t delta,uint32_t exe,uint32_t manager,uint32_t thread,const Runtime& runtime,
  const Core& state,const uint64_t* serials,const Split& split,Read& read,
  uint32_t stackFrame=0,uint32_t stackLow=0,uint32_t stackHigh=0)noexcept {
  if(!gen||!q||count<delta||(delta!=3&&delta!=6))return;
  const uint32_t first=count-delta;
  if(!first){
   if(!window||active||batches==MaxBatches)return;
   ++batches;generation=gen;quad=q;covered=size=flags=uploadCount=uploadFrame=0;
   uploadSeen=uploadSucceeded=vertexReceiptMatched=false;active=true;
  }
  if(!matches(gen,q)||(!window&&size<MaxProducers))return;
  if(first!=covered)flags|=Noncontiguous;
  covered=count;if(size==MaxProducers){flags|=Truncated;return;}
  producers[size++]=capture(exe,manager,thread,first,delta,runtime,state,serials,split,read,stackFrame,stackLow,stackHigh);
 }
 void upload(uint64_t gen,uint32_t q,uint32_t count,uint32_t frame,bool successful,bool vertices)noexcept {
  if(!matches(gen,q))return;
  uploadSeen=true;uploadCount=count;uploadFrame=frame;uploadSucceeded=successful;
  vertexReceiptMatched=vertices;if(count!=covered)flags|=UploadMismatch;
 }
 bool finalDraw(uint64_t gen,uint32_t q,uint32_t count,uint32_t frame)noexcept {
  if(!matches(gen,q))return false;
  if(count!=covered||!uploadSeen||frame!=uploadFrame)flags|=FinalMismatch;
  return true;
 }
 void finish()noexcept{active=false;}
};
}
