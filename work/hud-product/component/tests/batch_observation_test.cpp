#include "../src/batch_observation.hpp"
#include "../src/diagnostic_core.hpp"
#include <map>
#include <cassert>
#include <cstdio>
struct Memory{std::map<uint32_t,uint32_t> m;bool operator()(uint32_t p,uint32_t& v){auto i=m.find(p);if(i==m.end())return false;v=i->second;return true;}};
int main(){Memory r;const uint32_t e=0x400000,n=0x100000,c=0x200000,p=0x300000;
 r.m[n]=e+0x535ec8;
 assert(hud_batch::observedGuiScope(r,e,n,1,true)); // no tick fields/Picture/resource required
 assert(!hud_batch::observedGuiScope(r,e,n,0,true));
 assert(!hud_batch::observedGuiScope(r,e,n,1,false));
 r.m[n]=e+0x535128;assert(!hud_batch::observedGuiScope(r,e,n,1,true));
 r.m[n]=e+0x530188;r.m[e+0x530188+0x54]=e+0x42d340;
 hud::Core scopes;scopes.enter(r,7,e,n);assert(scopes.depth==1&&!scopes.invalid);
 assert(hud_batch::observedGuiScope(r,e,scopes.frames[0].node,1,true));
 r.m[e+0x530188+0x54]=e+0x42d341;assert(!hud_batch::observedGuiScope(r,e,n,1,true));
 r.m[n]=e+0x530184;assert(!hud_batch::observedGuiScope(r,e,n,1,true));
 scopes.leave(7,n);assert(!scopes.depth&&!scopes.invalid);
 r.m.erase(n);assert(!hud_batch::observedGuiScope(r,e,n,1,true));
 r.m[n]=e+0x535ec8;r.m[n+8]=p;r.m[p]=e+0x535128;r.m[p+4]=0;r.m[p+8]=0;r.m[p+0x3c]=0;
 for(unsigned i=0;i<4;++i){hud_batch::Identity id;id.controller=c;r.m[n+0x34]=i<2?0:c+0x10c+4*i;r.m[n+0x38]=i<2?c+0x10c+4*i:0;
 assert(hud_batch::producer(r,r,e,n,1,id));assert(id.producerToken==p&&id.fieldIndex==i&&id.axis==(i<2?2u:1u));
 auto x=r.m[n+0x34];r.m[n+0x34]=r.m[n+0x38];r.m[n+0x38]=x;assert(!hud_batch::producer(r,r,e,n,1,id));}
 hud_batch::Identity id;id.controller=c;r.m[n+0x34]=c+0x114;r.m[n+0x38]=c+0x10c;assert(!hud_batch::producer(r,r,e,n,1,id));
 r.m[n+0x38]=0;r.m[p+4]=1;assert(!hud_batch::producer(r,r,e,n,1,id));r.m[p+4]=0;r.m[p+8]=1;assert(hud_batch::producer(r,r,e,n,1,id));r.m[p+8]=0;r.m[p+0x3c]=1;assert(!hud_batch::producer(r,r,e,n,1,id));r.m[p+0x3c]=0;r.m.erase(n+8);assert(!hud_batch::producer(r,r,e,n,1,id));
 puts("fresh producer: four strict axes, wrong axes, ambiguity, sibling/border (Picture resource +8 allowed), read fault PASS");}
