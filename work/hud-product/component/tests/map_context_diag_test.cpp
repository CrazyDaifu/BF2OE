#include "../src/map_context_diag.hpp"
#include <cassert>
#include <cstdio>
using namespace mapdiag;
int main(){
 Capture c;Map m;m.map=80;m.frame=90;m.tid=7;m.parentValid=1;
 Scope s[2]{};s[0].key={1,2,3};s[0].branch=4;s[1].key={5,6,7};s[1].branch=8;
 c.begin(1,m,s,2);assert(c.active&&c.count==2&&c.emitted==0);
 Append a;a.generation=50;a.count=6;a.delta=6;a.quad=42;a.packetReadable=1;
 c.append(8,80,a);c.append(7,81,a);assert(c.appends==0);
 c.append(7,80,a);assert(c.appends==1&&c.first.quad==42&&c.first.generation==50);
 Candidate x;x.domain=s[0].key;x.node=100;x.frame=101;x.branch=10;x.tid=7;
 assert(c.matched(x));x.branch=4;assert(!c.matched(x));x.branch=10;
 x.tid=8;assert(!c.matched(x));x.tid=7;x.domain.serial++;assert(!c.matched(x));x.domain=s[0].key;
 c.close(s[0].key);assert(c.active&&!c.matched(x));x.domain=s[1].key;assert(c.matched(x));
 c.close(s[1].key);assert(!c.active&&!c.matched(x));
 c.begin(2,m,s,2);assert(c.active&&c.attempt==2&&c.appends==0);
 struct Frame {uint32_t node,frame,kind;};Frame frames[]={{5,6,0},{8,10,1},{80,90,2}};uint64_t serials[]={7,22,23};
 assert(scopeCurrent(c,frames,serials,3,2,false));assert(!scopeCurrent(c,frames,serials,3,2,true));
 frames[1].node=9;assert(!scopeCurrent(c,frames,serials,3,2,false));frames[1].node=8;
 frames[2].frame=91;assert(!scopeCurrent(c,frames,serials,3,2,false));frames[2].frame=90;
 serials[0]=8;assert(!scopeCurrent(c,frames,serials,3,2,false));serials[0]=7;
 Frame duplicate[]={{5,6,0},{8,10,1},{80,90,2},{80,90,2}};uint64_t duplicateSerials[]={7,22,23,24};
 assert(!scopeCurrent(c,duplicate,duplicateSerials,4,2,false));
 for(unsigned i=0;i<Capture::MaxAppend+1;++i)c.append(7,80,a);
 assert(c.appends==Capture::MaxAppend&&c.overflow);
 c.finishIo(false);assert(c.active&&c.emitted==0&&c.ioFailures==1);
 c.finishIo(false);assert(c.active&&c.emitted==0&&c.ioFailures==2);
 c.finishIo(true);assert(!c.active&&c.emitted==1&&c.ioFailures==0);
 c.begin(3,m,s,2);assert(c.active);c.clear();assert(!c.active);
 c.begin(4,m,s,2);assert(c.active);
 for(unsigned i=0;i<Capture::MaxIoFailures;++i){assert(c.emitted==1);c.finishIo(false);}
 assert(!c.active&&c.emitted==1&&c.ioFailures==Capture::MaxIoFailures);
 c.begin(5,m,s,2);assert(!c.active&&c.emitted==1);
 Capture max;for(unsigned i=1;i<=Capture::MaxRecords;++i){max.begin(i,m,s,2);assert(max.active);max.finishIo(true);}
 max.begin(4,m,s,2);assert(!max.active&&max.emitted==Capture::MaxRecords);
 Capture malformed;
 s[1].key=s[0].key;malformed.begin(4,m,s,2);assert(!malformed.active);
 s[1].key={5,6,7};s[0].branch=0;malformed.begin(5,m,s,2);assert(!malformed.active);
 std::puts("PASS bounded same-domain diagnostic state; no placement or final draw authority");
}
