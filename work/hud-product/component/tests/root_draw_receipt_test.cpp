#include "../src/root_draw_receipt.hpp"
#include "../src/diagnostic_core.hpp"
#include "../src/group_edge_runtime.hpp"
#include "../src/split_scope_receipt.hpp"
#include "../src/capture_scene.hpp"
#include <cassert>
#include <cstdio>
#include <map>

static constexpr uint32_t Exe=0x400000,Manager=0x10000,System=0x20000,Child=0x30000,
 ChildVptr=0x40000,Descendant=0x50000,FrameA=0x60000,FrameB=0x61000,Parent=0x70000,Quad=0x80000,Thread=19;
static hudanchor::Runtime runtime;
static hud::Core state;
static hudlayout::SplitStack splits;
static uint64_t serials[64]{};
struct Memory {
 std::map<uint32_t,uint32_t> words;unsigned reads=0;uint32_t fail=0;
 bool operator()(uint32_t address,uint32_t& value) {
  ++reads;const auto at=words.find(address);if(address==fail||at==words.end())return false;value=at->second;return true;
 }
};
static Memory setup(bool splitRoot=false) {
 runtime.depth=0;runtime.broken=false;state={};splits={};for(auto& s:serials)s=0;
 Memory m;m.words={{Exe+0x610890,Manager},{Manager,Exe+0x526130},{Manager+0xf4,System},
  {System,Exe+0x535410},{System+0x18,Child},{Child,ChildVptr},
  {ChildVptr+0x50,0x11111111},{ChildVptr+0x54,Exe+(splitRoot?0x4358f0:0x42d340)},
  {ChildVptr+0x58,0x22222222},{ChildVptr+0x6c,0x33333333},
  {FrameA+8,System},{FrameA+0x10,Parent},{FrameB+8,System},{FrameB+0x10,Parent+0x20}};
 for(unsigned i=0;i<5;++i){m.words[Parent+4*i]=100+i;m.words[Parent+0x20+4*i]=200+i;}
 state.thread=Thread;state.depth=1;state.frames[0].node=splitRoot?Descendant:Child;serials[0]=41;
 runtime.depth=splitRoot?2:1;runtime.frames[0].node=Child;runtime.frames[0].frame=FrameA;
 runtime.frames[0].kind=splitRoot?hudanchor::Runtime::FrameKind::Split:hudanchor::Runtime::FrameKind::Transform;
 if(splitRoot){runtime.frames[1].node=Descendant;runtime.frames[1].frame=FrameB;runtime.frames[1].kind=hudanchor::Runtime::FrameKind::Transform;
  splits.depth=1;splits.frames[0].node=Child;splits.frames[0].frame=FrameA;splits.frames[0].serial=31;}
 return m;
}
static hudroot::Producer capture(Memory& m) {
 return hudroot::capture(Exe,Manager,Thread,0,6,runtime,state,serials,splits,m);
}
static void directAndAncestor() {
 auto m=setup();auto p=capture(m);
 assert(p.root.status==hudroot::ReadStatus::Complete&&p.root.systemCandidate&&p.pairedRoot&&p.currentIsChild&&p.contextIsSystem);
 assert(p.current.node==Child&&p.current.frame==FrameA&&p.current.serial==41&&p.current.parentRead&&p.current.parent[4]==104);
 assert(p.root.slots[0]==0x11111111&&p.root.slots[2]==0x22222222&&p.root.slots[3]==0x33333333);
 m=setup(true);p=capture(m);
 assert(p.pairedRoot&&!p.currentIsChild&&p.rootMatches==1&&p.rootScope.node==Child&&p.rootScope.frame==FrameA&&p.rootScope.serial==31);
 assert(p.current.node==Descendant&&p.current.frame==FrameB&&p.current.serial==41&&p.current.parent[0]==200);
 m.words[System]=0x99999999;p=capture(m);assert(!p.root.systemCandidate&&p.root.status==hudroot::ReadStatus::Complete);
 m.words[ChildVptr+0x54]=0x87654321;p=capture(m);assert(!p.pairedRoot&&p.root.slots[1]==0x87654321);
}
static void pairingUnknowns() {
 auto m=setup();state.thread=Thread+1;auto p=capture(m);assert(!p.scopeHealthy&&!p.pairedRoot&&!p.current.serial);
 m=setup();state.frames[0].node=Descendant;p=capture(m);assert(p.scopeHealthy&&!p.current.serial&&!p.current.contextRead&&!p.pairedRoot);
 m=setup(true);splits.frames[0].frame=FrameB;p=capture(m);assert(!p.rootScope.serial&&!p.pairedRoot);
 m=setup();runtime.depth=state.depth=2;runtime.frames[1]=runtime.frames[0];runtime.frames[1].frame=FrameB;
 state.frames[1].node=Child;serials[1]=42;p=capture(m);
 assert(p.current.serial==42&&p.current.frame==FrameB&&p.current.parent[0]==200&&p.rootMatches==2&&!p.pairedRoot);
 m=setup();runtime.depth=state.depth=0;p=capture(m);
 assert(p.root.status==hudroot::ReadStatus::Complete&&!p.pairedRoot&&!p.current.node&&!p.rootMatches); // no no-HUD conclusion
}
static void pairedProducerScopes() {
 using Kind=hudanchor::Runtime::FrameKind;
 auto current=[](){return hudroot::pairedProducerScope(runtime,state,serials,Thread);};
 setup();const auto direct=current();
 assert(direct.node==Child&&direct.frame==FrameA&&direct.serial==41&&direct.activeFrames==1&&
        direct.transformDepth==1&&direct.stackIndex==0&&!direct.trailingSplit);
 setup(true);runtime.depth=3;runtime.frames[2].node=Child+4;runtime.frames[2].frame=FrameB+4;runtime.frames[2].kind=Kind::Split;
 const auto underSplit=current();
 assert(underSplit.node==Descendant&&underSplit.frame==FrameB&&underSplit.serial==41&&underSplit.activeFrames==3&&
        underSplit.transformDepth==1&&underSplit.stackIndex==1&&underSplit.trailingSplit);
 setup();runtime.depth=state.depth=2;runtime.frames[1]=runtime.frames[0];runtime.frames[1].frame=FrameB;
 runtime.frames[1].kind=Kind::Map;state.frames[1].node=Child;serials[1]=42;
 const auto recursive=current();
 assert(recursive.node==direct.node&&recursive.frame==FrameB&&recursive.serial==42&&recursive.activeFrames==2&&
        recursive.transformDepth==2&&recursive.stackIndex==1&&!recursive.trailingSplit);
 assert(direct.frame==FrameA&&direct.serial==41); // prior value is a copy
 state.frames[0].node=Descendant;assert(!current().serial); // latest node alone still matches
 setup();state.thread=0;assert(!current().serial);
 state.thread=Thread+1;assert(!current().serial);
 setup();serials[0]=0;assert(!current().serial);
 setup();runtime.frames[0].frame=0;assert(!current().serial);
 setup();runtime.broken=true;assert(!current().serial);
 setup();state.stopped=true;assert(!current().serial);
 setup();state.invalid=true;assert(!current().serial);
 setup();runtime.depth=65;assert(!current().serial);
 setup();state.depth=65;assert(!current().serial);
 setup();state.depth=0;runtime.frames[0].kind=Kind::Split;assert(!current().serial);
 setup();assert(!hudroot::pairedProducerScope(runtime,state,nullptr,Thread).serial);
}
static void faultsAndOwnerMismatch() {
 auto m=setup();const auto expected=hudroot::readRoot(Exe,Manager+4,m);
 assert(expected.status==hudroot::ReadStatus::OwnerMismatch&&m.reads==2);
 m=setup();m.words[Manager]=0;assert(hudroot::readRoot(Exe,Manager,m).status==hudroot::ReadStatus::ManagerType&&m.reads==2);
 const uint32_t faultAt[]={Exe+0x610890,Manager,Manager+0xf4,System,System+0x18,Child,ChildVptr+0x50,ChildVptr+0x54,ChildVptr+0x58,ChildVptr+0x6c};
 for(auto address:faultAt){m=setup();m.fail=address;assert(hudroot::readRoot(Exe,Manager,m).status!=hudroot::ReadStatus::Complete);}
 m=setup();m.words[System+0x18]=0;assert(capture(m).root.status==hudroot::ReadStatus::Child);
 m=setup();m.fail=Parent+8;const auto p=capture(m);assert(p.pairedRoot&&!p.current.parentRead&&p.current.contextRead);
 m=setup();m.reads=0;assert(hudroot::readRoot(UINT32_MAX,Manager,m).status==hudroot::ReadStatus::Exe&&!m.reads);
}
static void observe(hudroot::Journal& j,Memory& m,bool open,uint64_t gen,uint32_t count,uint32_t delta=6,uint32_t q=Quad) {
 j.observe(open,gen,q,count,delta,Exe,Manager,Thread,runtime,state,serials,splits,m);
}
static void frozenMixedAndFlush() {
 auto m=setup(true);hudroot::Journal j;observe(j,m,true,1,6);
 const auto frozen=j.producers[0];m.words[System+0x18]=Descendant;m.words[Descendant]=ChildVptr;
 m.words[ChildVptr+0x54]=Exe+0x42d340;observe(j,m,true,1,9,3);
 assert(j.size==2&&j.producers[0].root.child==Child&&j.producers[1].root.child==Descendant);
 assert(j.producers[0].first==0&&j.producers[0].count==6&&j.producers[1].first==6&&j.producers[1].count==3&&!j.flags);
 // Producer/native scopes have ended; their memory can disappear before flush.
 runtime.depth=state.depth=splits.depth=0;m.words.clear();const auto reads=m.reads;
 j.upload(1,Quad,9,FrameB,true,true);assert(j.finalDraw(1,Quad,9,FrameB));
 assert(m.reads==reads&&j.uploadSeen&&j.uploadSucceeded&&j.vertexReceiptMatched&&!j.flags);
 assert(j.producers[0].rootScope.frame==frozen.rootScope.frame&&j.producers[0].rootScope.serial==31&&j.producers[0].rootScope.parent[0]==100);
 j.finish();assert(!j.finalDraw(1,Quad,9,FrameB));
}
static void budgetsWindowAndUnknownCoverage() {
 auto m=setup();hudroot::Journal j;hudcapture::Window window;window.observe(hudcapture::Scene::Armed,100);
 observe(j,m,window.open(100),1,6);const auto reads=m.reads;
 observe(j,m,window.open(30100),1,12);assert(m.reads==reads&&j.size==1); // no post-window chain/frame reads
 j.upload(1,Quad,12,FrameA,true,false);assert(j.flags&hudroot::Journal::UploadMismatch);
 assert(j.finalDraw(1,Quad,12,FrameB)&&(j.flags&hudroot::Journal::FinalMismatch));j.finish();
 const auto before=m.reads;observe(j,m,false,2,6);assert(m.reads==before&&j.batches==1);
 j={};
 for(unsigned batch=1;batch<=9;++batch){const auto initial=m.reads;
  for(unsigned i=1;i<=17;++i){const auto prior=m.reads;observe(j,m,true,batch,6*i);
   if(i==17||batch==9)assert(m.reads==prior);}
  if(batch<=8){assert(j.size==16&&j.covered==102&&(j.flags&hudroot::Journal::Truncated)&&m.reads>initial);j.finish();}
  else assert(m.reads==initial&&!j.active&&j.batches==8);
 }
 j={};observe(j,m,true,99,9,3);assert(!j.active); // unknown prefix is not fabricated
 observe(j,m,true,99,6);observe(j,m,true,99,15,3);assert(j.flags&hudroot::Journal::Noncontiguous);
 const auto prior=m.reads;observe(j,m,true,100,6,6,Quad+4);assert(m.reads==prior); // owner/generation replacement must be explicit
 assert(!j.finalDraw(100,Quad+4,6,FrameA));
}
static void budgetClockGate() {
 auto m=setup();hudroot::Journal j;unsigned clockReads=0;
 auto append=[&](uint64_t gen,uint32_t count){
  const bool window=j.wantsSnapshot(gen,Quad,count,6)&&([&](){++clockReads;return true;})();
  observe(j,m,window,gen,count);
 };
 for(unsigned gen=1;gen<=8;++gen){
  for(unsigned i=1;i<=16;++i)append(gen,6*i);
  const auto clocks=clockReads,reads=m.reads;append(gen,102);
  assert(clockReads==clocks&&m.reads==reads&&j.covered==102&&(j.flags&hudroot::Journal::Truncated));
  j.upload(gen,Quad,102,FrameA,true,false);assert(j.finalDraw(gen,Quad,102,FrameA));j.finish();
 }
 const auto clocks=clockReads,reads=m.reads;
 append(9,6);assert(clockReads==clocks&&m.reads==reads&&!j.active&&j.batches==8);
 assert(clockReads==8*16);
}
static void paintAncestorIsDiagnosticOnly() {
 auto m=setup();
 const uint32_t stack=0x90000,callee=0x90100,paint=0x90200;
 m.words[stack]=callee;m.words[stack+4]=0x1234;
 m.words[callee]=paint;m.words[callee+4]=Exe+0x42a290;
 m.words[callee+8]=System;m.words[callee+12]=System+0x28;m.words[callee+16]=System+4;
 m.words[callee+20]=0;m.words[callee+24]=paint-0x1c;
 auto p=hudroot::capture(Exe,Manager,Thread,0,6,runtime,state,serials,splits,m,stack,stack,0x91000);
 assert(p.pairedRoot&&p.paintStack.status==hudpaintstack::Status::Match&&p.paintStack.frame==callee);
 m.words[callee+8]=System+4;
 const auto bad=hudroot::capture(Exe,Manager,Thread,0,6,runtime,state,serials,splits,m,stack,stack,0x91000);
 assert(bad.pairedRoot==p.pairedRoot&&bad.paintStack.status==hudpaintstack::Status::ArgumentMismatch);
 hudroot::Journal j;const auto reads=m.reads;
 j.observe(false,1,Quad,6,6,Exe,Manager,Thread,runtime,state,serials,splits,m,stack,stack,0x91000);
 assert(!j.active&&m.reads==reads);
 m.words[callee+8]=System;
 j.observe(true,1,Quad,6,6,Exe,Manager,Thread,runtime,state,serials,splits,m,stack,stack,0x91000);
 assert(j.size==1&&j.producers[0].paintStack.status==hudpaintstack::Status::Match);
 const auto frozen=j.producers[0].paintStack;const auto prior=m.reads;m.words.clear();
 j.upload(1,Quad,6,FrameA,true,true);assert(j.finalDraw(1,Quad,6,FrameA));
 assert(m.reads==prior&&j.producers[0].paintStack.frame==frozen.frame);
}
int main() {
 directAndAncestor();pairingUnknowns();pairedProducerScopes();faultsAndOwnerMismatch();frozenMixedAndFlush();budgetsWindowAndUnknownCoverage();budgetClockGate();paintAncestorIsDiagnosticOnly();
 std::puts("HUD_ROOT_RECEIPT_PASS direct/ancestor=4 pairing-unknown=5 paired-producer-scope=16 read-fault=11 owner-mismatch=2 frozen-mixed-exit-before-flush=1 budget=8x16 window-expiry/no-next-window-read=2 prefix/gap/mismatched-generation=3 budget-clock-gate=9 paint-ancestor-diagnostic-only=1");
}
