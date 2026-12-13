#include "../src/diagnostic_core.hpp"
#include <map>
#include <cassert>
struct Reader { std::map<hud::U,hud::U> m; bool operator()(hud::U p,hud::U& v){auto i=m.find(p);if(i==m.end())return false;v=i->second;return true;} };
int main(){using namespace hud; Reader r; U b=0x400000,n=0x20000,m=0x30000,c=0x40000,p=0x50000;
r.m={{b+0x610890,m},{m,b+0x526130},{m+0x12c,c},{c,b+0x534078},{n,b+0x535ec8},{n+0x34,0},{n+0x38,c+0x10c},{n+8,p},{p,b+0x535128},{p+4,0}};
Stats s; assert(inspect(r,b,n,s).topology);r.m[n+0x38]=123;assert(!inspect(r,b,n,s).topology); // value != address
r.m[n+0x38]=c+0x10c;r.m[p+4]=p;assert(!inspect(r,b,n,s).topology);r.m[p+4]=0;
r.m[n+0x34]=c+0x10c;assert(!inspect(r,b,n,s).topology);r.m[n+0x34]=0;
r.m[n+0x34]=c+0x10c;r.m[n+0x38]=0;assert(inspect(r,b,n,s).topology);assert(s.failures[WrongAxis]);r.m[n+0x34]=0;r.m[n+0x38]=c+0x10c;
const U independentFieldAddresses[]={0x4010c,0x40110,0x40114,0x40118};
for(int i=0;i<4;++i){
 r.m[n+0x34]=independentFieldAddresses[i];r.m[n+0x38]=0;assert(inspect(r,b,n,s).field==i);
 r.m[n+0x34]=0;r.m[n+0x38]=independentFieldAddresses[i];assert(inspect(r,b,n,s).field==i);
}
r.m[n+0x38]=c+0x10c;
Core overflow;for(int i=0;i<65;++i)overflow.enter(r,1,b,n);assert(overflow.invalid&&overflow.depth==64&&overflow.stats.failures[ScopeOverflow]==1);
Core core; core.enter(r,1,b,n);r.m[m+0x12c]=0;core.draw(r,1,b,0x10000000,0x1008d19a);assert(core.stats.failures[ReadFault]);core.leave(1,n);assert(core.depth==0);
core.draw(r,1,b,0x10000000,0x1008d8bc);assert(core.stats.failures[CachedCaller]==1);assert(!Core::apply_enabled);
core.enter(r,1,b,n);core.leave(1,n+4);assert(core.invalid);core.stop();assert(core.stopped);
}
