#include "../src/layout_interval_receipt.hpp"
#include <map>
#include <cassert>
#include <cstdio>
struct Core {unsigned depth=1;bool invalid=false,stopped=false;struct Frame {unsigned node;}frames[33]{{0x2000}};};
struct Read {std::map<unsigned,unsigned> words;bool operator()(unsigned a,unsigned& v){auto p=words.find(a);if(p==words.end())return false;v=p->second;return true;}};
int main(){Core c;Read read;uint64_t serials[33]{11};const unsigned exe=0x400000,q=0x10000;
 read.words[0x2000]=exe+0x535ec8;for(unsigned i=0;i<4;++i)read.words[0x200c+i*4]=i;
 for(unsigned i=0;i<12*11;++i)read.words[q+0x64+i*4]=i;
 static hudlayout::Receipt r;r.observe(1,q,6,6,c,serials,exe,read);r.observe(1,q,9,3,c,serials,exe,read);
 r.verify(1,q,9,true,read);assert(r.uploaded&&r.complete&&r.size==2&&r.intervals[1].first==6);
 assert(r.intervals[0].scopes[0].serial==11&&r.intervals[1].words[2][10]==98);
 read.words[q+0x64+12]^=1;r.verify(1,q,9,true,read);assert(!r.uploaded); // COLOR/other attributes also checked
 r.observe(2,q,6,6,c,serials,exe,read);assert(r.size==1&&r.generation==2&&!r.uploaded);
 r.verify(1,q,6,true,read);assert(!r.uploaded);r.verify(2,q,6,false,read);assert(!r.uploaded);
 r.observe(2,q,12,3,c,serials,exe,read);assert(!r.complete); // skipped interval
 c.depth=33;r.observe(3,q,6,6,c,serials,exe,read);assert(!r.complete); // bounded ancestry cannot masquerade as complete
 c.depth=1;read.words.erase(0x200c);r.observe(4,q,6,6,c,serials,exe,read);assert(!r.complete);
 r.verify(4,q,6,true,read);assert(r.verticesComplete&&r.uploaded&&!r.complete);
 // Fix8 real outer Transform vptr: preserve unknown metadata, still compare all vertex words.
 read.words[0x2000]=0x0094aeb0;r.observe(5,q,6,6,c,serials,exe,read);
 r.verify(5,q,6,true,read);assert(!r.complete&&r.verticesComplete&&r.uploaded);
 read.words[q+0x64+40]^=1;r.verify(5,q,6,true,read);assert(!r.uploaded);
 read.words.erase(q+0x64+40);r.observe(6,q,6,6,c,serials,exe,read);
 r.verify(6,q,6,true,read);assert(!r.verticesComplete&&!r.uploaded);
 read.words[q+0x64+40]=0;read.words[0x200c]=0;
 read.words[0x0094aeb0+0x54]=exe+0x42d340;
 r.observe(7,q,6,6,c,serials,exe,read);assert(r.complete);
 read.words[0x0094aeb0+0x54]=exe+0x42d341;
 r.observe(8,q,6,6,c,serials,exe,read);assert(!r.complete&&r.verticesComplete);
 std::puts("PASS interval +6/+3 attribution, serial, all-word upload match, generation, lock, gap, ancestry cap, read fault");
}
