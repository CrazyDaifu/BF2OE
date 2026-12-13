#include "../src/deployment_cursor_phase.hpp"
#include <cassert>
#include <map>
#include <cstdio>
using namespace phaseprobe;
struct Memory {std::map<uint32_t,uint32_t> words;unsigned reads=0;bool fail=false;
 bool operator()(uint32_t p,uint32_t& v){++reads;if(fail)return false;auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}};
// Compile and exercise the exact producer-hook call from diagnostic_dll.cpp.
static Probe deploymentCursorPhase;static Memory* seamMemory=nullptr;
struct Read {bool operator()(uint32_t p,uint32_t& v){return seamMemory&&(*seamMemory)(p,v);}};
static uint32_t GetTickCount(){return 101;}static uint32_t fakeFs(uint32_t slot){return slot==8?0x1000:0x9000;}
#define __readfsdword fakeFs
static void productionSeam(Memory& memory,uint32_t frame,hud_batch::Core& batch,const hud_batch::Production& p){
 seamMemory=&memory;struct Frame{uint32_t ebp;};const Frame saved{frame};const Frame* f=&saved;const uint32_t exeBase=0x400000;
 #include "cursor_phase_producer.inc"
}
#undef __readfsdword
static hud_batch::Identity owner(){hud_batch::Identity i;i.manager=1;i.controller=2;i.renderer=3;i.device=4;i.cameraToken=5;i.canvasWidthBits=6;i.canvasHeightBits=7;i.mode=8;return i;}
static hud_batch::Production packet(uint32_t count){hud_batch::Production p;p.valid=true;p.quad=0x10000;p.thread=9;p.count=count;p.delta=6;p.packet=p.quad+0x64+(count-6)*44;p.producer=owner();return p;}
static hud_batch::Upload upload(){hud_batch::Upload u;u.valid=true;u.quad=0x10000;u.thread=9;u.flushFrame=10;u.wrapper=11;u.nativeVB=12;u.start=20;u.count=12;u.stride=44;u.lockCount=1;u.lockResult=1;return u;}
static hud_batch::Draw draw(){hud_batch::Draw d;d.valid=d.ordinary=d.streamChecked=d.declarationFloat3=d.ordinaryFrequency=true;d.quad=0x10000;d.thread=9;d.flushFrame=10;d.wrapper=11;d.nativeVB=12;d.start=20;d.count=12;d.primitiveCount=4;d.type=4;d.lockCount=0;d.owner=owner();d.streamVB=12;d.streamStride=44;return d;}
int main(){
 const Identity id{1,2,3,4,5};const uint32_t low=0x1000,high=0x9000,root=0x5000,paint=0x5040,ret=0x82a290;Memory m;m.words[root+4]=ret;
 hudpaintstack::Evidence ev;ev.status=hudpaintstack::Status::Match;ev.system=id.system;ev.currentRoot=id.root;ev.frame=root;ev.paintFrame=paint;
 Scheduler s;assert(s.begin(ev,low,high,9,ret,100,id));
 for(int i=0;i<80;++i)assert(s.next(101,9,low,high,m)==Step::SkipLikelyUi);
 // Pointer Paint writes 1.0 to the old UI return slot; this merely triggers a strict probe.
 m.words[root+4]=0x3f800000;assert(s.next(102,9,low,high,m)==Step::ProbeStrictCursor);
 for(unsigned i=1;i<Scheduler::MaxHeavyProbes;++i)assert(s.next(102,9,low,high,m)==Step::ProbeStrictCursor);
 assert(s.next(102,9,low,high,m)==Step::Stop);
 assert(s.begin(ev,low,high,9,ret,100,id));Identity changed=id;changed.pointer=8;
 assert(s.next(101,10,low,high,m)==Step::Stop);
 assert(s.begin(ev,low,high,9,ret,100,id));assert(s.next(351,9,low,high,m)==Step::Stop);
 assert(s.begin(ev,low,high,9,ret,100,id));m.fail=true;
 assert(s.next(101,9,low,high,m)==Step::ProbeStrictCursor);m.fail=false;
 assert(s.begin(ev,low,high,9,ret,100,id,4));m.words[root+4]=ret;unsigned base=m.reads;
 for(unsigned i=0;i<100;++i)assert(s.next(101,9,low,high,m)==Step::SkipLikelyUi);
 assert(m.reads-base==25);
 hud_batch::Core c;auto a=packet(6),b=packet(12);assert(c.production(a)==hud_batch::MixedProducer);assert(c.production(b)==hud_batch::MixedProducer);
 LateCursor r;assert(!r.begin(c,b,id,false));assert(r.begin(c,b,id,true));assert(r.first==6&&r.end==12&&!r.wholeBatchOriginKnown(12));
 auto u=upload();assert(c.upload(u)==hud_batch::Ok);auto d=draw();assert(c.preliminary(d,c.ticket,false)==hud_batch::Ok);
 assert(r.finish(c,d,id,true,12,false,true,true,true)==Result::CursorIntervalSubmitted);
 assert(r.begin(c,b,id,true));assert(r.finish(c,d,id,true,12,true,false,false,false)==Result::CursorIntervalNativePending);
 assert(r.begin(c,b,id,true));assert(r.finish(c,d,changed,true,12,false,true,true,true)==Result::Unknown);
 assert(r.begin(c,b,id,true));d.streamVB=13;assert(r.finish(c,d,id,true,12,false,true,true,true)==Result::Unknown);d.streamVB=12;
 assert(r.begin(c,b,id,true));d.count=6;assert(r.finish(c,d,id,true,12,false,true,true,true)==Result::Unknown);d.count=12;
 assert(r.begin(c,b,id,true));assert(r.finish(c,d,id,false,12,false,true,true,true)==Result::Unknown);
 // A successful decision may consume the original ticket before reporting;
 // only the validated pre-draw snapshot survives that consumption.
 assert(r.begin(c,b,id,true));const bool beforeConsume=c.preliminary(d,c.ticket,false)==hud_batch::Ok;
 const uint32_t beforeVB=c.ticket.source.nativeVB;(void)c.consumeCompleteBatchProvenance(d);assert(!c.ticket.valid);
 assert(r.finish(c,d,id,beforeConsume,beforeVB,false,true,true,true)==Result::CursorIntervalSubmitted);
 assert(r.begin(c,b,id,true));++c.batch.generation;assert(r.finish(c,d,id,true,12,false,true,true,true)==Result::Unknown);
 // Exercise the exact Probe used by the native entry, not a lookalike
 // scheduler: arm from an authenticated UI chain, then attach a verified
 // pointer interval after its old UI-return slot has been reused.
 {
  Memory live;const uint32_t exe=0x400000,manager=0x10000,system=0x11000,uiRoot=0x12000,
   pointer=0x13000,pointerV=0x14000,pointerChild=0x15000,items=0x16000,itemsV=exe+0x49e968;
  live.words[exe+0x610890]=manager;live.words[manager]=exe+0x526130;live.words[manager+0xf4]=system;
  live.words[system]=exe+0x535410;live.words[system+0x18]=uiRoot;live.words[system+0x20]=pointer;
  live.words[pointer]=pointerV;live.words[pointerV+0x40]=exe+0x428e70;live.words[pointer+0x10]=1;live.words[pointer+0xc]=pointerChild;
  live.words[exe+0x58734c]=items;live.words[items]=itemsV;live.words[itemsV+0x10]=exe+0x66240;
  live.words[itemsV+0x14]=exe+0x682e0;live.words[itemsV+0x18]=exe+0x681a0;live.words[items+0x1d0]=0x10000;
  live.words[root]=paint;live.words[root+4]=exe+0x42a290;live.words[root+8]=system;
  live.words[root+12]=system+0x28;live.words[root+16]=system+4;live.words[root+20]=0;live.words[root+24]=paint-0x1c;
  live.words[paint]=0;live.words[paint+4]=0;
  deploymentCursorPhase=Probe{};auto& probe=deploymentCursorPhase;assert(probe.arm(100,root,low,high,9,exe,manager,live));
  hud_batch::Core batch;auto prefix=packet(6),cursor=packet(12);assert(batch.production(prefix)==hud_batch::MixedProducer);
  assert(batch.production(cursor)==hud_batch::MixedProducer);
  const uint32_t cursorFrame=0x4e00,pointerFrame=0x5010;
  live.words[root+4]=0x3f800000;live.words[cursorFrame]=pointerFrame;live.words[cursorFrame+4]=exe+0x428f32;
  live.words[cursorFrame+8]=system;live.words[cursorFrame+12]=pointerFrame-0x10;
  live.words[cursorFrame+16]=pointerFrame-0x2c;live.words[cursorFrame+20]=0;live.words[cursorFrame+24]=pointerFrame-0x48;
  live.words[pointerFrame]=paint;live.words[pointerFrame+4]=exe+0x428d82;
  live.words[pointerFrame+8]=system;live.words[pointerFrame+12]=exe+0x42a29b;
  productionSeam(live,cursorFrame,batch,cursor);assert(probe.late.active);
  assert(probe.late.first==6&&probe.late.end==12&&!probe.late.wholeBatchOriginKnown(12));
  auto up=upload();assert(batch.upload(up)==hud_batch::Ok);auto final=draw();
  const bool validTicket=batch.preliminary(final,batch.ticket,false)==hud_batch::Ok;
  assert(validTicket&&probe.finish(exe,batch,final,validTicket,up.nativeVB,true,false,false,false,live)==Result::CursorIntervalNativePending);
  // A fake marker, broken cursor chain, scene swap and ticket failure never
  // confer a cursor interval even when their geometry resembles the fixture.
  live.words[root+4]=exe+0x42a290;live.words[root+16]=system+4;live.words[root+20]=0;live.words[root+24]=paint-0x1c;
  Probe broken;assert(broken.arm(200,root,low,high,9,exe,manager,live));
  live.words[root+4]=0x3f800000;live.words[pointerFrame]=paint;live.words[pointerFrame+4]=exe+0x428d82;
  live.words[pointerFrame+8]=system;live.words[pointerFrame+12]=0;
  assert(!broken.producer(201,cursorFrame,low,high,exe,batch,cursor,live));
  live.words[pointerFrame+12]=exe+0x42a29b;live.words[items+0x1d0]=0;
  assert(!broken.producer(202,cursorFrame,low,high,exe,batch,cursor,live));
 }
 std::puts("PASS: scheduling only, cursor late interval, actual BatchCore/upload/final contract, mixed prefix and native pending");
}
