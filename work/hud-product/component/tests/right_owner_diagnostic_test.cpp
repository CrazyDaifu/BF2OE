#include "../src/right_owner_diagnostic.hpp"
#include <cassert>
#include <cstring>
#include <limits>
#include <cstdio>

int main(){
 using namespace hudrightowner;
 Event e;e.node=0x1000;e.frame=0x2000;e.kind=0;e.inGame=e.passive=e.owner=true;
 e.layoutValid=e.layoutClosed=true;e.leaves=3;e.viewport[0]=1600;e.viewport[1]=900;
 e.parent[0]=1;e.parent[1]=263;e.parent[2]=400;e.parent[3]=64;e.parent[4]=1;
 e.bounds[0]=401;e.bounds[1]=221;e.bounds[2]=506;e.bounds[3]=287;
 e.ownShift=e.appliedShift=e.totalShift=400.f/3.f;
 Gate g;
 assert(!g.pending(e,false,true));assert(!g.take(e,false,true));
 assert(!g.take(e,true,false));
 Event x=e;x.appliedShift=0;assert(!g.take(x,true,true));
 x=e;x.owner=false;assert(!g.take(x,true,true));
 x=e;x.passive=false;assert(!g.take(x,true,true));
 x=e;x.blocked=true;assert(!g.take(x,true,true));
 x=e;x.layoutClosed=false;assert(!g.take(x,true,true));
 x=e;x.fullCanvas=true;assert(!g.take(x,true,true));
 x=e;x.bounds[2]=299;assert(!g.take(x,true,true));
 x=e;x.bounds[3]=199;assert(!g.take(x,true,true));
 x=e;x.bounds[0]=std::numeric_limits<float>::quiet_NaN();assert(!g.take(x,true,true));
 assert(g.pending(e,true,true));assert(g.pending(e,true,true));assert(g.take(e,true,true));
 assert(!g.pending(e,true,true));assert(!g.take(e,true,true));
 x=e;x.bounds[2]++;assert(g.take(x,true,true));
 x=e;x.parent[4]=0.5f;assert(g.take(x,true,true));
 // Split and Transform have separate budgets so one cannot starve the other.
 x=e;x.kind=1;assert(g.take(x,true,true));
 for(unsigned i=g.count[0];i<kPerKind;++i){x=e;x.node+=i;assert(g.take(x,true,true));}
 x=e;x.node=0xffff;assert(!g.take(x,true,true));x.kind=1;assert(g.take(x,true,true));
 e.ancestorTotal=9;e.ancestorCount=1;e.ancestors[0].node=0x12345678;e.ancestors[0].owner=true;
 char line[4096];assert(format(line,sizeof line,e));
 assert(std::strstr(line,"scene=armed owner=1"));
 assert(std::strstr(line,"parent=1.0000,263.0000,400.0000,64.0000,1.0000"));
 assert(std::strstr(line,"ownShift=133.3333 appliedShift=133.3333"));
 assert(std::strstr(line,"ancestors=1/9 a0=0x12345678"));
 char tiny[8];assert(!format(tiny,sizeof tiny,e));
 std::puts("PASS bounded lower-right applied-owner diagnostics; placement unaffected");
}
