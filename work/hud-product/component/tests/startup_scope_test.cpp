// Direct production-Core regression tests; no Windows/game process involved.
#include "../src/diagnostic_core.hpp"
#include <map>
#include <cassert>
#include <cstdio>
struct Reader {std::map<hud::U,hud::U> m;bool operator()(hud::U p,hud::U& v){auto i=m.find(p);if(i==m.end())return false;v=i->second;return true;}};
int main(){using namespace hud;const U b=0x400000,n=0x20000,m=0x30000,c=0x40000,p=0x50000,rend=0x10000000,tid=7;
Reader r;r.m={{b+0x610890,m},{m,b+0x526130},{m+0x12c,c},{c,b+0x534078},{n,b+0x535ec8},{n+0x34,0},{n+0x38,c+0x10c},{n+8,p},{p,b+0x535128},{p+4,0}};
auto observed=[&](Core& q){q.enter(r,tid,b,n);q.draw(r,tid,b,rend,rend+0x8d19a);q.leave(tid,n);};
Core midTree;midTree.leave(tid,0x99900);observed(midTree);
assert(!midTree.invalid&&midTree.depth==0&&midTree.stats.failures[UnpairedExit]==1&&midTree.stats.drawAncestorMatches[0]==1);
assert(midTree.stats.failures[BatchUnproven]==1&&midTree.stats.failures[CanvasUnknown]==1);
Core childThenParent;observed(childThenParent);childThenParent.leave(tid,0x99900);observed(childThenParent);
assert(!childThenParent.invalid&&childThenParent.stats.failures[UnpairedExit]==1&&childThenParent.stats.drawAncestorMatches[0]==2);
Core wrongNode;wrongNode.enter(r,tid,b,n);wrongNode.leave(tid,n+4);assert(wrongNode.invalid&&wrongNode.depth==1&&wrongNode.stats.failures[ScopeMismatch]==1);
wrongNode.draw(r,tid,b,rend,rend+0x8d19a);assert(wrongNode.stats.drawAncestorMatches[0]==0);
wrongNode.leave(tid,n);wrongNode.leave(tid,0x99900);observed(wrongNode);assert(wrongNode.invalid&&wrongNode.stats.drawAncestorMatches[0]==0); // no implicit reset
Core wrongThread;wrongThread.leave(tid,0x99900);wrongThread.leave(tid+1,0x99900);assert(wrongThread.invalid&&wrongThread.stats.failures[ThreadChanged]==1);
Core reentrant;reentrant.callback=true;reentrant.leave(tid,n);assert(reentrant.invalid&&reentrant.stats.failures[Reentrant]==1);
Core overflow;for(unsigned i=0;i<65;++i)overflow.enter(r,tid,b,n);assert(overflow.invalid&&overflow.stats.failures[ScopeOverflow]==1);
assert(!Core::whole_tree_synchronized&&!Core::apply_enabled);
puts("startup scope: mid-tree orphan, child then unseen parent, local observations, hard mismatch/thread/reentry/overflow and unchanged authority passed");
}
