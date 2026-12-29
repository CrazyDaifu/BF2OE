// Compile the current production Observe body, not a second dispatch implementation.
// The runner extracts it to its --output directory and supplies that include path.
#include "../src/diagnostic_core.hpp"
#include "../src/batch_core.hpp"
#include "../abi/live_stubs.hpp"
#include <cassert>
#include <cstdio>
#include <map>

namespace hudapply {
enum class Disposition { NativeFallback, Submitted, RestorationFailed, Busy };
struct Outcome { Disposition disposition=Disposition::NativeFallback;HRESULT draw=S_OK,restore=S_OK; };
}
namespace hudanchor {struct Runtime {enum class FrameKind {Transform};};}

static constexpr DWORD Exe=0x400000,Renderer=0x10000000,Node=0x20000,
 Manager=0x30000,Controller=0x40000,Picture=0x50000;
static hud::Core state;
static hud_batch::Core batch;
static volatile LONG authority=1,gate=0,acquisitionFault=0,cacheLive=0;
static DWORD owner=0,exeBase=Exe,rendererBase=Renderer;
static bool stopRequested=false,correctiveRequested=true;
static uint64_t scopeSerial=0,scopeSerials[64]{};
static std::map<uint32_t,uint32_t> words;
static unsigned reads=0,edgeCalls=0,edgeEntries=0,edgeExits=0,genericCalls[6]{},
 recordCalls=0,recordEvents[6]{},published=0,drainCalls=0,groupEnds=0;
static bool lastEdgeEnabled=false,drainResult=true;
struct Read {
 bool operator()(hud::U address,hud::U& value) {
  ++reads;const auto at=words.find(address);if(at==words.end())return false;value=at->second;return true;
 }
};
static bool ReadWord(DWORD address,DWORD& value) {Read r;hud::U v=0;const bool ok=r(address,v);value=v;return ok;}
static bool ReadByte(DWORD address,DWORD& value) {return ReadWord(address,value);}
struct LogData {struct {uint64_t drainAcknowledged=0;} corrective;} logData;
struct Monitor {
 bool sampling=false;unsigned sampleCalls=0,stopCalls=0;
 bool sample() {++sampleCalls;return sampling;}
 void stop(bool) {++stopCalls;}
} runtimeMonitor;
struct GroupCapture {bool active=false;void abandon(){active=false;}} groupCapture;
struct ApplyManagerStub {
 LONG cached=0;bool fallbackSafe=true;
 LONG cacheLive()const{return cached;}
 bool nativeFallbackSafe()const{return fallbackSafe;}
} ownedApplyManager;
static ApplyManagerStub* applyManager=&ownedApplyManager;
static bool plainExit=false;
static bool TryPlainTransformExit(const HudSavedFrame*){return plainExit;}
static void EdgeLayout(const HudSavedFrame*,bool entering,bool enabled,hudanchor::Runtime::FrameKind) {
 ++edgeCalls;if(entering)++edgeEntries;else ++edgeExits;lastEdgeEnabled=enabled;
}
static void GroupBoundary(bool,bool) {++groupEnds;}
static void BindWideMapReceipt(uint32_t,uint32_t,uint32_t,uint64_t serial) {
 assert(state.depth&&scopeSerials[state.depth-1]==serial);
}
static bool DrainSafe(DWORD) {++drainCalls;return drainResult;}
static void PublishMonitor(DWORD) {++published;}
// Deliberately only an observable dependency: scope dispatch must never reach it.
static void BatchObserve(DWORD event,const HudSavedFrame*,DWORD,DWORD,hudapply::Outcome&) {
 assert(event<6);++genericCalls[event];
}
namespace hud_log {
static void Record(LogData&,const hud::Core&,DWORD,DWORD,DWORD event,DWORD,DWORD,
 const HudSavedFrame*,DWORD,bool(*)(DWORD,DWORD&),bool(*)(DWORD,DWORD&)) {
 assert(event<6);++recordCalls;++recordEvents[event];
}
}

#include "hud_scope_dispatch_observe.inc"

static void reset() {
 state={};batch={};authority=1;gate=acquisitionFault=cacheLive=0;owner=0;
 stopRequested=false;correctiveRequested=true;scopeSerial=0;
 for(auto& value:scopeSerials)value=0;
 reads=edgeCalls=edgeEntries=edgeExits=recordCalls=published=drainCalls=groupEnds=0;
 for(auto& value:genericCalls)value=0;for(auto& value:recordEvents)value=0;
 plainExit=false;lastEdgeEnabled=false;drainResult=true;logData={};runtimeMonitor={};groupCapture={};ownedApplyManager={};
 words={{Exe+0x610890,Manager},{Manager,Exe+0x526130},{Manager+0x12c,Controller},
  {Controller,Exe+0x534078},{Node,Exe+0x535ec8},{Node+0x34,0},
  {Node+0x38,Controller+0x10c},{Node+8,Picture},{Picture,Exe+0x535128},{Picture+4,0}};
}
static DWORD observe(DWORD event,DWORD node=Node,HudSavedFrame* result=nullptr) {
 HudSavedFrame frame{};frame.esi=node;
 return Observe(event,node,Renderer+0x8d19a,&frame,result);
}
static uint64_t faults() {return batch.stats.reasons[hud_batch::SessionFault];}
static unsigned allGeneric() {unsigned result=0;for(auto count:genericCalls)result+=count;return result;}
static void healthyScopes() {
 reset();ownedApplyManager.cached=3;
 assert(observe(0)==0&&state.depth==1&&scopeSerials[0]==1&&owner==GetCurrentThreadId());
 assert(observe(1)==0&&!state.depth&&!state.invalid&&state.stats.entries==1&&state.stats.exits==1);
 assert(edgeCalls==2&&edgeEntries==1&&edgeExits==1&&lastEdgeEnabled);
 assert(!allGeneric()&&!faults()&&!reads&&!gate&&cacheLive==3);
 assert(runtimeMonitor.sampleCalls==2&&!recordCalls);
 reset();plainExit=true;observe(0);observe(1);
 assert(edgeEntries==1&&edgeExits==0&&!state.depth&&state.stats.exits==1&&!gate);
 assert(!allGeneric()&&!faults()&&runtimeMonitor.sampleCalls==2);
 reset();plainExit=true;observe(0);stopRequested=true;observe(1);
 assert(edgeExits==1&&!lastEdgeEnabled&&drainCalls==1&&!gate);
}
static void otherEventsStillDispatch() {
 reset();observe(0);
 for(DWORD event=2;event<=5;++event)assert(observe(event)==0&&genericCalls[event]==1);
 observe(1);assert(allGeneric()==4&&!genericCalls[0]&&!genericCalls[1]&&!faults());
 assert(state.stats.draws==1&&state.stats.ordinary==1&&published==1&&!gate);
}
static void unhealthyScopes() {
 for(unsigned mask:{1u,2u,4u,7u})for(DWORD event:{0u,1u}) {
  reset();state.invalid=(mask&1)!=0;state.stopped=(mask&2)!=0;acquisitionFault=(mask&4)!=0;
  batch.ticket.valid=true;batch.batch.poisoned=false;
  assert(observe(event)==0);assert(faults()==1&&batch.stats.samples==1&&batch.disabled);
  assert(batch.batch.poisoned&&!batch.ticket.valid);
  assert(batch.samples[0].event==hud_batch::FaultEvent&&!allGeneric()&&edgeCalls==1&&!gate);
 }
}
static void unpairedAndOverflow() {
 reset();batch.batch.poisoned=false;batch.ticket.valid=true;
 observe(1);assert(state.stats.failures[hud::UnpairedExit]==1&&!state.invalid);
 assert(batch.batch.poisoned&&!batch.ticket.valid&&!batch.disabled&&!faults()&&!allGeneric());
 reset();scopeSerial=UINT64_MAX;observe(0);
 assert(state.depth==1&&state.invalid&&scopeSerial==UINT64_MAX&&!scopeSerials[0]);
 assert(faults()==2&&batch.stats.samples==2&&!allGeneric());
 observe(1);assert(!state.depth&&faults()==3&&!allGeneric());
}
static void diagnosticsAndSampling() {
 reset();correctiveRequested=false;runtimeMonitor.sampling=true;
 observe(0);assert(reads>0&&state.stats.topology==1&&recordEvents[0]==1&&!allGeneric());
 const auto before=reads;observe(2);
 assert(reads>before&&state.stats.topology==2&&genericCalls[2]==1&&recordEvents[2]==1);
 observe(1);assert(!state.depth&&recordEvents[1]==1&&recordCalls==3&&!faults());
 reset();runtimeMonitor.sampling=true;observe(0);observe(1);
 assert(!reads&&!state.stats.topology&&recordCalls==2&&recordEvents[0]==1&&recordEvents[1]==1&&!allGeneric());
}
static void earlyReturnsStillRestoreDispatchState() {
 reset();stopRequested=true;groupCapture.active=true;observe(1);
 assert(edgeExits==1&&!lastEdgeEnabled&&drainCalls==1&&groupEnds==1&&!groupCapture.active);
 assert(logData.corrective.drainAcknowledged==1&&runtimeMonitor.stopCalls==1&&published==1&&!gate&&!allGeneric());
 reset();authority=0;observe(0);assert(!edgeCalls&&!state.depth&&!allGeneric()&&!gate);
 reset();gate=1;HudSavedFrame output{};assert(observe(2,Node,&output)==1);
 assert(acquisitionFault==1&&output.eax==DWORD(E_PENDING)&&gate==1&&!allGeneric()&&!edgeCalls);
}
int main() {
 healthyScopes();otherEventsStillDispatch();unhealthyScopes();unpairedAndOverflow();
 diagnosticsAndSampling();earlyReturnsStillRestoreDispatchState();
 std::puts("HUD_SCOPE_DISPATCH_PASS production-Observe healthy-scope=2 draw-production-upload=4 unhealthy-scope=8 unpaired=1 serial-overflow=2 sampling-modes=2 early-return=3");
}
