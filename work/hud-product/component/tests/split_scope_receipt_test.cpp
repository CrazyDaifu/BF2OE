#include "../src/layout_sample_bucket.hpp"
#include <cassert>
#include <map>
#include <cstdio>
struct Read {std::map<uint32_t,uint32_t> data;bool operator()(uint32_t p,uint32_t& v){auto i=data.find(p);if(i==data.end())return false;v=i->second;return true;}};
struct Core {unsigned depth=0;bool invalid=false,stopped=false;struct {unsigned node=0;}frames[8];};
int main(){Read r;const uint32_t exe=0x400000,node=0x2000,frame=0x3000,q=0x10000;
 r.data[node]=exe+0x5377d0;r.data[node+4]=0x2100;r.data[node+8]=0x2200;r.data[node+12]=0x5000;
 r.data[frame+16]=0x4000;for(unsigned i=0;i<5;++i)r.data[0x4000+4*i]=100+i;r.data[0x5000]=0x00434241;
 hudlayout::SplitStack s;s.enter(node,frame,exe,1,r);assert(s.depth==1&&s.frames[0].readable);
 s.leave(node+100,frame-100);assert(s.depth==1&&!s.fault); // no-child nested sibling has no enter
 Core c;uint64_t serial[8]{};static hudlayout::Receipt receipt;
 for(unsigned i=0;i<783*11;++i)r.data[q+0x64+4*i]=i;
 for(unsigned i=0;i<261;++i)receipt.observe(1,q,(i+1)*3,3,c,serial,exe,r,&s);
 receipt.verify(1,q,783,true,r);assert(receipt.complete&&receipt.uploaded&&receipt.size==261&&receipt.splitSize==1);
 assert(receipt.intervals[260].splitCount==1&&receipt.intervals[260].splitIndex[0]==0&&receipt.splits[0].child==0x2200);
 s.leave(node,frame);assert(s.depth==0); // BEFORE sibling traversal
 // Nameless base Split: +0xC may be absent; common native Draw is sufficient.
 r.data[node]=0x900000;r.data[0x900054]=exe+0x4358f0;r.data.erase(node+12);
 s.enter(node,frame,exe,90,r);assert(s.frames[0].readable&&s.frames[0].name[0]==0);s.leave(node,frame);
 r.data[0x900054]=exe+0x4358f1;s.enter(node,frame,exe,91,r);assert(!s.frames[0].readable);s.leave(node,frame);
 r.data[node]=exe+0x5377d0;r.data[node+12]=0x5000;
 receipt.observe(2,q,6,6,c,serial,exe,r,&s);assert(receipt.intervals[0].splitCount==0&&receipt.splitSize==0);
 s.enter(node,frame,exe,2,r);s.enter(node,frame-32,exe,3,r);s.leave(node,frame);assert(s.fault&&s.depth==0);
 hudlayout::SplitStack overflow;for(unsigned i=0;i<33;++i)overflow.enter(node,frame-i*32,exe,i+1,r);assert(overflow.fault&&overflow.overflow);
 // Partial ancestry must not starve geometry-only sampling (Fix8 regression).
 receipt.complete=false;receipt.verticesComplete=receipt.uploaded=true;receipt.size=1;receipt.intervals[0].count=6;
 const float xy[][2]={{-250,250},{250,250},{0,0},{-550,-600},{200,-250}};
 for(unsigned b=0;b<5;++b){for(unsigned v=0;v<6;++v){std::memcpy(&receipt.intervals[0].words[v][0],&xy[b][0],4);std::memcpy(&receipt.intervals[0].words[v][1],&xy[b][1],4);}assert(hudlayout::sampleBucket(receipt)==b);}
 // Exercise the production observe -> upload verify -> ordinary sample path,
 // not just manually set status bits. Unknown Split must remain unknown.
 hudlayout::SplitStack unknown;unknown.enter(node+0x100,frame,exe,99,r);
 for(unsigned b=0;b<4;++b){for(unsigned v=0;v<6;++v){
  std::memcpy(&r.data[q+0x64+44*v],&xy[b][0],4);
  std::memcpy(&r.data[q+0x64+44*v+4],&xy[b][1],4);}
  receipt.observe(10+b,q,6,6,c,serial,exe,r,&unknown);
  receipt.verify(10+b,q,6,true,r);
  assert(!receipt.complete&&receipt.verticesComplete&&receipt.uploaded);
  assert(receipt.splitSize==1&&!receipt.splits[0].readable);
  assert(hudlayout::sampleBucket(receipt)==b);
  r.data[q+0x64+40]^=1;receipt.verify(10+b,q,6,true,r);
  assert(!receipt.uploaded&&hudlayout::sampleBucket(receipt)==4);
 }
 std::puts("PASS Split subtree membership, no-child exit, sibling pop, 783 vertices/261 intervals, dedup, mismatch and overflow");
}
