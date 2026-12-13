#include "../src/diagnostic_core.hpp"
#include "../src/batch_observation.hpp"
#include <cassert>
#include <cstdio>
#include <map>

struct Memory {
 std::map<uint32_t,uint32_t> words;unsigned reads=0;
 bool operator()(uint32_t address,uint32_t& value) {
  ++reads;auto i=words.find(address);if(i==words.end())return false;value=i->second;return true;
 }
};
static constexpr uint32_t Exe=0x400000,Renderer=0x10000000,Node=0x20000,
 Manager=0x30000,Controller=0x40000,Picture=0x50000,
 Render=0x60000,Camera=0x70000,Device=0x80000,Tid=7;
static Memory memory() {
 Memory r;r.words={{Exe+0x610890,Manager},{Manager,Exe+0x526130},
 {Manager+0x12c,Controller},{Controller,Exe+0x534078},
 {Node,Exe+0x535ec8},{Node+0x34,0},{Node+0x38,Controller+0x10c},
 {Node+8,Picture},{Picture,Exe+0x535128},{Picture+4,0},
 {Renderer+0x23b970,Render},{Render,Renderer+0x1e0468},
 {Render+0xc,Device},{Render+0xf8,Camera},{Camera,Renderer+0x21c968},
 {Camera+0x34,0x44480000},{Camera+0x38,0x44160000},{Camera+0x18,1}};return r;
}
static void enter(hud::Core& c,Memory& r,bool diagnostic,uint32_t tid=Tid,uint32_t node=Node) {
 if(diagnostic)c.enter(r,tid,Exe,node);else c.enterScope(tid,node);
}
static void draw(hud::Core& c,Memory& r,bool diagnostic,uint32_t caller=Renderer+0x8d19a) {
 if(diagnostic)c.draw(r,Tid,Exe,Renderer,caller);else c.drawScope(Tid,Renderer,caller);
}
static void boundaries(bool diagnostic) {
 auto r=memory();hud::Core c;
 enter(c,r,diagnostic);assert(c.depth==1&&c.frames[0].node==Node&&c.thread==Tid&&!c.invalid);
 draw(c,r,diagnostic);assert(c.stats.entries==1&&c.stats.draws==1&&c.stats.ordinary==1);
 c.leave(Tid,Node);assert(!c.depth&&c.stats.exits==1);
 c.leave(Tid,Node);assert(c.stats.failures[hud::UnpairedExit]==1&&!c.invalid);
 draw(c,r,diagnostic,Renderer+0x8d8bc);draw(c,r,diagnostic,Renderer+0x123);
 assert(c.stats.failures[hud::CachedCaller]==1&&c.stats.failures[hud::UnknownCaller]==1);
 assert(c.stats.draws==3&&c.stats.ordinary==1);
 c.stop();enter(c,r,diagnostic);c.leave(Tid,Node);draw(c,r,diagnostic);
 assert(!c.depth&&c.stopped&&c.stats.failures[hud::StopRequested]==2);
 assert(c.stats.failures[hud::BatchUnproven]==(diagnostic?2u:1u));
 hud::Core mismatch;enter(mismatch,r,diagnostic);mismatch.leave(Tid,Node+4);
 assert(mismatch.invalid&&mismatch.depth==1&&mismatch.stats.failures[hud::ScopeMismatch]==1);
 hud::Core thread;enter(thread,r,diagnostic);enter(thread,r,diagnostic,Tid+1);
 assert(thread.invalid&&thread.depth==1&&thread.stats.failures[hud::ThreadChanged]==1);
 hud::Core reentrant;reentrant.callback=true;enter(reentrant,r,diagnostic);
 assert(reentrant.invalid&&!reentrant.depth&&reentrant.stats.failures[hud::Reentrant]==1);
 hud::Core overflow;for(unsigned i=0;i<65;++i)enter(overflow,r,diagnostic);
 assert(overflow.invalid&&overflow.depth==64&&overflow.stats.failures[hud::ScopeOverflow]==1);
 if(!diagnostic)assert(r.reads==0); // no diagnostic reader on any scope-only branch
}
int main() {
 boundaries(false);boundaries(true);
 // The diagnostic API still resolves current owner and node values each call.
 auto r=memory();hud::Core diagnostic;diagnostic.enter(r,Tid,Exe,Node);
 assert(diagnostic.stats.topology==1);r.words[Manager+0x12c]=0;
 diagnostic.draw(r,Tid,Exe,Renderer,Renderer+0x8d19a);
 assert(diagnostic.stats.failures[hud::ReadFault]==1&&diagnostic.stats.topology==1);
 r=memory();diagnostic={};diagnostic.enter(r,Tid,Exe,Node);r.words[Node]=0;
 diagnostic.draw(r,Tid,Exe,Renderer,Renderer+0x8d19a);
 assert(diagnostic.stats.failures[hud::TransformClass]==1);
 // Scope entry is pairing only: it cannot make the next production owner valid.
 r=memory();hud::Core scopes;assert(scopes.enterScope(Tid,Node));
 hud_batch::Identity id{};uint32_t render=0;
 assert(hud_batch::owners(r,Exe,Renderer,id,render)&&id.device==Device);
 r.words[Manager+0x12c]=0;id={};render=0;
 assert(scopes.drawScope(Tid,Renderer,Renderer+0x8d19a));
 assert(!hud_batch::owners(r,Exe,Renderer,id,render));
 // A changed current node is independently rejected by the next GUI observation.
 r=memory();assert(hud_batch::observedGuiScope(r,Exe,Node,1,true));
 r.words[Node]=Exe+0x535128;
 assert(!hud_batch::observedGuiScope(r,Exe,Node,1,true));
 // A deep real scope used to trigger one fresh ancestor traversal per draw.
 // The scope-only path retains all 64 identities with zero reader calls.
 r=memory();hud::Core full,scopeOnly;
 for(unsigned i=0;i<64;++i){full.enter(r,Tid,Exe,Node);scopeOnly.enterScope(Tid,Node);}
 full.draw(r,Tid,Exe,Renderer,Renderer+0x8d19a);
 assert(scopeOnly.drawScope(Tid,Renderer,Renderer+0x8d19a));
 assert(r.reads==1028&&full.depth==scopeOnly.depth);
 assert(full.stats.topology==128&&scopeOnly.stats.topology==0);
 for(unsigned i=0;i<64;++i)assert(full.frames[i].node==scopeOnly.frames[i].node);
 for(unsigned i=0;i<64;++i){full.leave(Tid,Node);scopeOnly.leave(Tid,Node);}
 assert(!full.depth&&!scopeOnly.depth&&!full.invalid&&!scopeOnly.invalid);
 std::printf("HUD_SCOPE_ONLY_PASS boundaries=2 modes fresh-diagnostic=2 fresh-production=2 deep=64 diagnostic-reads=%u scope-reads=0\n",r.reads);
}
