#pragma once
#include <stdint.h>
namespace hud {
using U=uint32_t;
enum Reason { ReadFault, ManagerClass, ControllerClass, TransformClass, NoField, WrongAxis, AmbiguousField, NoPicture, PictureClass, PictureSibling, CanvasUnknown, CanvasChanged, BatchUnproven, CachedCaller, UnknownCaller, ScopeOverflow, ScopeMismatch, ThreadChanged, Reentrant, StopRequested, UnpairedExit, Count };
struct Stats { uint64_t failures[Count]={}; uint64_t entries=0, exits=0, draws=0, matches[4]={}, ordinary=0, topology=0, drawAncestorMatches[64]={}, fieldAxis[4][2]={}, canvas800x600=0, canvasOther=0, canvasUnreadable=0, quadHazards[4]={}; };
struct Match { bool topology=false; int field=-1; };
// Shared only by the diagnostic ancestor walk inside one Draw callback. No
// address or success from this observation survives the callback or authorizes
// production; the batch path still acquires its own current owner contract.
struct DrawOwners {U controller=0;Reason failure=ReadFault;bool valid=false;};
template<class R> DrawOwners inspectOwners(R& r,U base) {
 U manager=0,controller=0,v=0;DrawOwners out;
 auto read=[&](U p,U& value){return p&&r(p,value);};
 if(!read(base+0x610890,manager)||!read(manager,v))return out;
 if(v!=base+0x526130){out.failure=ManagerClass;return out;}
 if(!read(manager+0x12c,controller)||!read(controller,v))return out;
 if(v!=base+0x534078){out.failure=ControllerClass;return out;}
 out.controller=controller;out.valid=true;return out;
}
template<class R> Match inspectNode(R& r,U base,U node,const DrawOwners& owners,Stats& s) {
 U v=0,x=0,y=0,child=0,sibling=0;
 auto fail=[&](Reason why){++s.failures[why];return Match{};};
 auto read=[&](U p,U& out){return p && r(p,out);};
 if(!owners.valid)return fail(owners.failure);
 const U controller=owners.controller;
 if(!read(node,v))return fail(ReadFault);
 if(v!=base+0x535ec8)return fail(TransformClass);
 if(!read(node+0x34,x)||!read(node+0x38,y))return fail(ReadFault);
 int field=-1; unsigned hits=0; bool wrong=false;
 for(int i=0;i<4;++i){U addr=controller+0x10c+4*i;if(x==addr)++s.fieldAxis[i][0];if(y==addr)++s.fieldAxis[i][1];if(x==addr||y==addr){hits+=(x==addr)+(y==addr);field=i;wrong|=(i<2?y:x)!=addr;}}
 if(!hits)return fail(NoField); if(hits!=1)return fail(AmbiguousField); if(wrong)++s.failures[WrongAxis]; // observed mismatch only: resource axis binding is unproven
 ++s.matches[field];
 if(!read(node+8,child))return fail(ReadFault); if(!child)return fail(NoPicture);
 if(!read(child,v))return fail(ReadFault); if(v!=base+0x535128)return fail(PictureClass);
 if(!read(child+4,sibling))return fail(ReadFault); if(sibling)return fail(PictureSibling);
 ++s.topology; return Match{true,field};
}
// Entry has no enclosing observation and always resolves its current owner.
template<class R> Match inspect(R& r,U base,U node,Stats& s) {
 return inspectNode(r,base,node,inspectOwners(r,base),s);
}
struct Frame { U node=0; };
struct Core {
 Stats stats; Frame frames[64]; U depth=0, thread=0; bool invalid=false, stopped=false, callback=false;
 // Corrective production needs the paired scope identities, not a second
 // diagnostic owner/topology walk. No memory is read and no admission is saved.
 // entries/exits/draws/ordinary and scope failures are collected by both paths;
 // topology/matches/fieldAxis/ancestor failures exist ONLY when enter/draw run.
 // A zero topology counter in scope-only operation means not collected.
 bool enterScope(U tid,U node) {
  ++stats.entries;
  if(stopped){++stats.failures[StopRequested];return false;}
  if(callback){invalid=true;++stats.failures[Reentrant];return false;}
  if(thread && thread!=tid){invalid=true;++stats.failures[ThreadChanged];return false;} thread=tid;
  if(depth==64){invalid=true;++stats.failures[ScopeOverflow];return false;}
  frames[depth++].node=node; // pairing identity only, NOT eligibility or ownership
  return true;
 }
 // Standalone diagnostic mode explicitly retains the fresh per-entry walk.
 template<class R> void enter(R& r,U tid,U base,U node) {
  if(!enterScope(tid,node))return;
  callback=true; inspect(r,base,node,stats); callback=false;
 }
 void leave(U tid,U node) {
  ++stats.exits;
  if(stopped){++stats.failures[StopRequested];return;}
  if(callback){invalid=true;++stats.failures[Reentrant];return;}
  if(thread && thread!=tid){invalid=true;++stats.failures[ThreadChanged];return;}
  thread=tid;
  // A native ancestor may have entered before hooks existed. An empty observed
  // stack is not proof of a native root; retain only local, paired observations.
  if(!depth){++stats.failures[UnpairedExit];return;}
  if(frames[depth-1].node!=node){invalid=true;++stats.failures[ScopeMismatch];return;}
  frames[--depth]=Frame{};
 }
 // This result describes only the local hook scope. Production batch owner,
 // source and packet contracts must still be acquired in the current callback.
 bool drawScope(U tid,U renderer,U caller) {
  ++stats.draws;
  if(caller==renderer+0x8d8bc){++stats.failures[CachedCaller];return false;}
  if(caller!=renderer+0x8d19a){++stats.failures[UnknownCaller];return false;}
  ++stats.ordinary;
  if(stopped||invalid||thread!=tid||!depth){++stats.failures[BatchUnproven];return false;}
  return true;
 }
 template<class R> void draw(R& r,U tid,U base,U renderer,U caller) {
  if(!drawScope(tid,renderer,caller))return;
  // Fresh resolve of observed LOCAL scopes only; native whole-tree sync is unknown.
  // Never reuse entry admission or infer queued packet ownership.
  const auto owners=inspectOwners(r,base);
  for(U i=depth;i>0;--i) {
   if(inspectNode(r,base,frames[i-1].node,owners,stats).topology) ++stats.drawAncestorMatches[depth-i];
  }
  ++stats.failures[CanvasUnknown]; ++stats.failures[BatchUnproven];
  // No packet owner, camera source or +54 capture inferred from a draw scope.
 }
 void stop(){stopped=true;}
 static constexpr bool whole_tree_synchronized=false;
 static constexpr bool apply_enabled=false;
};
}
