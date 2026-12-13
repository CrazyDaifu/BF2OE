#include "../src/diagnostic_recording.hpp"
#include <cassert>
#include <map>
#include <cstring>
using U=uint32_t;
static_assert(sizeof(hud_log::RecordT<U>)==136,"Protocol 3 portable record layout");
struct Frame { U edi,esi,ebp,ebx; };
int main(){
 hud_log::SnapshotT<U> log={};hud::Core core;
 const U b=0x400000,r=0x10000000,n=0x20000,m=0x30000,c=0x40000,p=0x50000,q=0x60000,cam=0x70000,renderer=0x80000,stack=0x90000;
 std::map<U,U> memory={{b+0x610890,m},{m,b+0x526130},{m+0x12c,c},{c,b+0x534078},
 {n,b+0x535ec8},{n+0x34,0},{n+0x38,c+0x10c},{n+8,p},{p,b+0x535128},{p+4,0},
 {renderer,r+0x1e0468},{renderer+0xf8,cam},{cam,r+0x21c968},{cam+0x34,0x44480000},{cam+0x38,0x44160000},{cam+0x18,7},
 {q,r+0x20b640},{q+0x11,0},{q+0x54,1},{q+0x5c,1},{q+0x60,12},{stack+0xc,4},{stack+0x10,9}};
 auto word=[&](U addr,U& v){auto i=memory.find(addr);if(i==memory.end())return false;v=i->second;return true;};
 auto byte=[&](U addr,U& v){return word(addr,v);};
 Frame f={4,renderer,stack,q};
 auto record=[&](U event,U caller){
  if(event==0)core.enter(word,1,b,n);else if(event==1)core.leave(1,n);else core.draw(word,1,b,r,caller);
  hud_log::Record(log,core,b,r,event,event==2?U(0):n,caller,&f,U(1),word,byte);
 };
 record(0,0);record(2,r+0x8d19a);record(1,0);
 auto first=log.drawRecords[0];assert(first.sequence==2&&first.eventSequence==1&&first.event==2);
 assert(first.scopeDepth==1&&first.scopeTopNode==n&&first.caller==r+0x8d19a);
 assert(first.quad==q&&first.quad54==1&&first.quadCount==12&&first.camera==cam&&first.mode==7);
 assert(first.canvasWidthBits==0x44480000&&first.canvasHeightBits==0x44160000&&(first.valid&57)==57);
 assert(first.primitiveCount==4&&first.primitiveType==4&&first.startVertex==9);
 // The real production recorder: 10,000 scope events cannot evict this draw.
 for(unsigned i=0;i<5000;++i){record(0,0);record(1,0);}
 assert(std::memcmp(&first,&log.drawRecords[0],sizeof first)==0);
 assert(log.scopeCount==256&&log.scopeRecordsWritten==10002&&log.ringNext==10002%256);
 assert(log.drawCount==1&&log.drawRingNext==1&&log.recordsWritten==10003);
 auto scope=log.records[log.ringNext];assert(scope.sequence==10003-255);
 // Draw overflow independent of scope capacity. Preserve scope evidence too.
 auto scopeCopy=log;for(unsigned i=0;i<300;++i)record(2,r+0x8d19a);
 assert(log.drawCount==64&&log.drawRingNext==301%64&&log.drawRecordsWritten==301);
 assert(std::memcmp(scopeCopy.records,log.records,sizeof log.records)==0);
 for(U i=0;i<log.drawCount;++i){auto& a=log.drawRecords[(log.drawRingNext+i)%64];assert(a.eventSequence==238+i);assert(a.sequence==10240+i);}
 // Cached/unknown callers retained as observations but never decode EBX as quad.
 record(2,r+0x8d8bc);assert(log.otherDrawRecords[(log.otherDrawRingNext+63)%64].quad==0);
 record(2,r+123);assert(log.otherDrawRecords[(log.otherDrawRingNext+63)%64].quad==0);
 memory.erase(cam+0x34);record(2,r+0x8d19a);assert(!(log.drawRecords[(log.drawRingNext+63)%64].valid&16));
 assert(core.stats.canvas800x600==303&&core.stats.canvasUnreadable==1);
 assert(core.stats.entries==5001&&core.stats.exits==5001&&core.stats.draws==304);
 assert(core.stats.topology==5002&&core.stats.drawAncestorMatches[0]==1);
 // Unknown-caller flood cannot evict ordinary draws, or scope records.
 auto ordinaryCopy=log;
 for(unsigned i=0;i<10000;++i)record(2,r+123);
 assert(std::memcmp(ordinaryCopy.drawRecords,log.drawRecords,sizeof log.drawRecords)==0);
 assert(std::memcmp(ordinaryCopy.records,log.records,sizeof log.records)==0);
 assert(log.otherDrawCount==64&&log.otherDrawRingNext==10002%64&&log.otherDrawRecordsWritten==10002);
 for(U i=0;i<64;++i){auto& a=log.otherDrawRecords[(log.otherDrawRingNext+i)%64];assert(a.eventSequence==10241+i);assert(a.caller==r+123&&a.quad==0);}
 // Totals/sequence do not wrap at 32 bits; positions/counts remain bounded.
 auto otherCopy=log;log.recordsWritten=0xffffffffULL;log.eventCounts[2]=0xffffffffULL;record(2,r+0x8d19a);
 assert(std::memcmp(otherCopy.otherDrawRecords,log.otherDrawRecords,sizeof log.otherDrawRecords)==0);
 auto& last=log.drawRecords[(log.drawRingNext+63)%64];assert(last.sequence==0x100000000ULL&&last.eventSequence==0x100000000ULL);
 // Production metadata seal and immutable copied snapshot after stop. Windows
 // transaction/authority/active/setup/core gates are source-contract tested.
 core.stop();hud_log::SealStopped(log,core,U(3),U(0),U(0));const auto snapshot=log;
 assert(snapshot.stopped&&snapshot.active==0&&snapshot.version==3&&snapshot.size==sizeof snapshot);
 assert(snapshot.stats.draws==10305&&snapshot.drawRecordsWritten==303&&snapshot.otherDrawRecordsWritten==10002&&snapshot.scopeRecordsWritten==10002);
 assert(snapshot.stats.entries==snapshot.eventCounts[0]&&snapshot.stats.exits==snapshot.eventCounts[1]);
 assert(!hud::Core::apply_enabled&&!hud::Core::whole_tree_synchronized);
}
