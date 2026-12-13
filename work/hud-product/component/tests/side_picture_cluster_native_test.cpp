#include "../src/side_picture_cluster_bridge.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <chrono>
using namespace hudsidecluster;
struct Memory {
 static constexpr uint32_t exe=0x400000,split=exe+0x5377d0,transform=exe+0x535ec8,picture=exe+0x535128,
  show=exe+0x5386c8,map=exe+0x530188,button=exe+0x538c88,context=exe+0x530088;
 std::map<uint32_t,uint32_t> data;unsigned reads=0;uint32_t mutateAt=0;unsigned mutateRead=0;
 Memory(){data[split+0x54]=exe+0x4358f0;data[transform+0x54]=exe+0x42d340;data[transform+0x68]=exe+0xd2ab0;
  data[picture+0x54]=exe+0x42bc60;data[picture+0x68]=exe+0x3acab0;data[show+0x54]=exe+0x435df0;
  data[map+0x54]=exe+0x42d340;data[map+0x68]=exe+0x384a80;data[button+0x54]=exe+0x42bc60;data[button+0x68]=exe+0x3d0d20;
  data[context+0x54]=exe+0x42c240;data[context+0x68]=exe+0xd2ab0;}
 void word(uint32_t p,uint32_t v){data[p]=v;}
 void value(uint32_t p,float f){uint32_t u;std::memcpy(&u,&f,4);data[p]=u;}
 bool operator()(uint32_t p,uint32_t& v){auto i=data.find(p);if(i==data.end())return false;v=i->second;
  if(p==mutateAt&&++reads==mutateRead)v^=1;return true;}
 void base(uint32_t n,uint32_t v,uint32_t next){word(n,v);word(n+4,next);}
 void icon(uint32_t node,uint32_t child,float x,float y,float w,float h,uint32_t next,float alpha){
  base(node,transform,next);word(node+8,child);value(node+12,x);value(node+16,y);value(node+20,w);value(node+24,h);
  base(child,show,child+0x100);word(child+8,child+0x180);word(child+0x180,exe+0x1234);
  value(child+0x14,alpha);base(child+0x100,picture,0);word(child+0x100+12,0);
 }
};
static ScanRequest request(){ScanRequest q;q.exe=Memory::exe;q.domain=0x1000;q.frame=0x2000;q.target=0x4000;q.targetFrame=0x2200;q.targetParentPointer=0x2300;
 q.width=1600;q.height=900;
 const float parent[5]={-400,-300,800,600,1};std::memcpy(q.domainParent,parent,sizeof parent);std::memcpy(q.targetParent,parent,sizeof parent);
 q.passiveScene=q.wideViewport=true;return q;}
template<class Read> static ScanResult scan(const ScanRequest& q,Read& read){return scanNative(q,read,[]()noexcept{return true;});}
static void setup(Memory& m){m.base(0x1000,Memory::split,0);m.word(0x1008,0x3000);m.word(0x2010,0x2100);m.word(0x2210,0x2300);
 const float parent[5]={-400,-300,800,600,1};for(unsigned i=0;i<5;++i){m.value(0x2100+i*4,parent[i]);m.value(0x2300+i*4,parent[i]);}
 // Native barriers are siblings outside the target's contiguous cluster. No
 // Map/Button child memory exists: reading through one would fail the test.
 m.base(0x3000,Memory::map,0x3100);m.base(0x3100,Memory::button,0x3200);m.base(0x3200,Memory::context,0x4000);
 m.icon(0x4000,0x4100,685,255,21,28,0x5000,1);
 m.icon(0x5000,0x5100,719,255,21,28,0x6000,0);
 m.icon(0x6000,0x6100,743,255,21,28,0,0);
}
static void productionBridge(){
 // Same fresh scanner and Runtime bridge as the hook. Fake read supplies actual
 // pointer/parent snapshots; no node-name memory exists anywhere in the fixture.
 Memory m;setup(m);const auto q=request();auto l=hudanchor::inspectLayout(q.target,q.exe,q.targetParent,m);
 assert(l.valid&&l.leaves==1&&l.pictureLeaves==1);
 hudanchor::Runtime runtime;runtime.width=1600;runtime.height=900;
 runtime.enter(q.domain,q.frame,{},q.domainParent,true);runtime.top()->sourceParent=0x2100;
 unsigned freshCount=0;auto fresh=[&]()noexcept{++freshCount;return true;};
 int side=resolveCurrent(runtime,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,fresh);
 assert(side==1&&freshCount==2);l.pictureClusterSide=side;
 runtime.enter(q.target,q.targetFrame,l,q.targetParent,false,hudanchor::Runtime::FrameKind::Transform);
 assert(runtime.top()->owner&&std::fabs(runtime.top()->ownShift-400.f/3)<.001f);
 runtime.leave(q.target,q.targetFrame,hudanchor::Runtime::FrameKind::Transform);runtime.leave(q.domain,q.frame);
 // The caller's current scene/viewport gate must succeed both before and after.
 hudanchor::Runtime blocked;blocked.width=1600;blocked.height=900;blocked.enter(q.domain,q.frame,{},q.domainParent,true);blocked.top()->sourceParent=0x2100;
 unsigned n=0;auto stale=[&]()noexcept{return ++n==1;};
 assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,stale));
 auto noScene=[]()noexcept{return false;};
 assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,noScene));
 blocked.top()->blocked=true;assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,fresh));blocked.top()->blocked=false;
 blocked.top()->owner=true;assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,fresh));blocked.top()->owner=false;
 blocked.top()->argument=0x999;assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,fresh));blocked.top()->argument=0;
 assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,0xdead,q.targetParent,q.exe,1600,900,m,fresh));
 auto bad=l;bad.leaves=2;assert(!resolveCurrent(blocked,bad,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,m,fresh));
 assert(!resolveCurrent(blocked,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1920,1080,m,fresh));
 blocked.leave(q.domain,q.frame);
 hudanchor::Runtime four;four.width=800;four.height=600;four.enter(q.domain,q.frame,{},q.domainParent,true);four.top()->sourceParent=0x2100;
 assert(!resolveCurrent(four,l,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,800,600,m,fresh));
 // The same direct native structure on the left is handled symmetrically.
 Memory mirror;setup(mirror);mirror.value(0x400c,94);mirror.value(0x500c,60);mirror.value(0x600c,36);
 auto left=hudanchor::inspectLayout(q.target,q.exe,q.targetParent,mirror);assert(left.valid&&left.pictureLeaves==1);
 hudanchor::Runtime lr;lr.width=1600;lr.height=900;lr.enter(q.domain,q.frame,{},q.domainParent,true);lr.top()->sourceParent=0x2100;
 const int leftSide=resolveCurrent(lr,left,q.target,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,mirror,fresh);
 assert(leftSide==-1);left.pictureClusterSide=leftSide;lr.enter(q.target,q.targetFrame,left,q.targetParent,false,hudanchor::Runtime::FrameKind::Transform);
 assert(lr.top()->owner&&std::fabs(lr.top()->ownShift+400.f/3)<.001f);
 lr.leave(q.target,q.targetFrame,hudanchor::Runtime::FrameKind::Transform);lr.leave(q.domain,q.frame);
 // Production choice and cluster admission on every visible member: the
 // rightmost uses existing Edge while the inset pair use the cluster route.
 Memory mixed;setup(mixed);mixed.value(0x5114,1);mixed.value(0x6114,1);
 auto actualShift=[&](Memory& data,uint32_t node,bool enableHint) {
  auto layout=hudanchor::inspectLayout(node,q.exe,q.targetParent,data);assert(layout.valid&&layout.pictureLeaves==1);
  hudanchor::Runtime rt;rt.width=1600;rt.height=900;rt.enter(q.domain,q.frame,{},q.domainParent,true);rt.top()->sourceParent=0x2100;
  if(enableHint)layout.pictureClusterSide=resolveCurrent(rt,layout,node,q.targetFrame,q.targetParentPointer,q.targetParent,q.exe,1600,900,data,fresh);
  rt.enter(node,q.targetFrame,layout,q.targetParent,false,hudanchor::Runtime::FrameKind::Transform);
  const float shift=rt.top()->ownShift;rt.leave(node,q.targetFrame,hudanchor::Runtime::FrameKind::Transform);rt.leave(q.domain,q.frame);return shift;
 };
 assert(actualShift(mixed,0x4000,false)==0&&actualShift(mixed,0x5000,false)==0);
 assert(std::fabs(actualShift(mixed,0x6000,false)-400.f/3)<.001f);
 for(uint32_t node:{0x4000u,0x5000u,0x6000u})assert(std::fabs(actualShift(mixed,node,true)-400.f/3)<.001f);
 // Unknown/shared evidence disables the *new* inset authority. The established
 // Edge baseline still moves the edge member, even though this may remain
 // visually split; changing that baseline requires a separate safe proof.
 Memory ambiguous=mixed;ambiguous.word(0x5108,0x4280);
 for(uint32_t node:{0x4000u,0x5000u,0x6000u})assert(actualShift(ambiguous,node,true)==actualShift(ambiguous,node,false));
 std::puts("PASS production bridge: actual scanner -> runtime owner, current scene/viewport/parent/owner/barrier gates");
}
int main(){
 productionBridge();
 Memory m;setup(m);auto q=request();auto r=scan(q,m);assert(r.siblingChainComplete&&r.candidateSegmentComplete&&r.side==1&&r.pictures==3&&r.skippedBarriers==2);
 // The real scanner must produce the same result for all members, including
 // the 140/220/300 centre counterexample and the extent boundary.
 Memory wide=m;wide.value(0x400c,530);wide.value(0x500c,610);wide.value(0x600c,690);
 for(uint32_t node:{0x4000u,0x5000u,0x6000u}){auto member=q;member.target=node;assert(scan(member,wide).side==1);}
 wide.value(0x600c,690.01f);
 for(uint32_t node:{0x4000u,0x5000u,0x6000u}){auto member=q;member.target=node;assert(!scan(member,wide).side);}
 // Hidden Show branches still prove structure; this is not evidence that
 // hidden entries drew. Predicate identity is read, never invoked.
 m.value(0x4114,0);assert(scan(q,m).side==1);
 // Different wrappers over the same predicate are not independent evidence.
 Memory shared=m;shared.word(0x5108,0x4280);shared.word(0x6108,0x4280);assert(!scan(q,shared).side);
 Memory twoShared=m;twoShared.word(0x5108,0x4280);assert(!scan(q,twoShared).side);
 Memory missingPred=m;missingPred.data.erase(0x5108);assert(!scan(q,missingPred).side);
 Memory nullPred=m;nullPred.word(0x5108,0);assert(!scan(q,nullPred).side);
 Memory missingHead=m;missingHead.data.erase(0x5280);assert(!scan(q,missingHead).side);
 Memory zeroHead=m;zeroHead.word(0x5280,0);assert(!scan(q,zeroHead).side);
 Memory changedPred=m;changedPred.mutateAt=0x5108;changedPred.mutateRead=2;assert(!scan(q,changedPred).side);
 Memory changedHead=m;changedHead.mutateAt=0x5280;changedHead.mutateRead=2;assert(!scan(q,changedHead).side);
 // Scope, live parent, owner and interaction policy are current-call inputs.
 auto x=q;x.passiveScene=false;assert(!scan(x,m).side);x=q;x.blocked=true;assert(!scan(x,m).side);
 x=q;x.hasOwner=true;assert(!scan(x,m).side);x=q;x.wideViewport=false;assert(!scan(x,m).side);
 x=q;x.targetParent[0]+=1;assert(!scan(x,m).side);x=q;x.domainParent[0]+=1;assert(!scan(x,m).side);
 // Target branch unknown / interactive rejects it; no guessed traversal.
 Memory targetUnknown=m;targetUnknown.word(0x4200,0xdeadbeef);assert(!scan(q,targetUnknown).side);
 Memory targetButton=m;targetButton.base(0x4200,Memory::button,0);assert(!scan(q,targetButton).side);
 Memory badContext=m;badContext.word(Memory::context+0x68,Memory::exe+0x123456);assert(!scan(q,badContext).side);
 // A shared Show over a three-icon toolbar does not prove independently
 // displayed branches, even though their Transform addresses differ.
 Memory toolbar=m;toolbar.word(0x3204,0x3300);toolbar.base(0x3300,Memory::show,0x4000);toolbar.word(0x3308,0x3380);toolbar.word(0x3380,Memory::exe+0x1234);toolbar.value(0x3314,1);
 toolbar.word(0x4008,0x4200);toolbar.word(0x5008,0x5200);toolbar.word(0x6008,0x6200);
 assert(!scan(q,toolbar).side);
 // An unrelated candidate with an unchecked nested leaf is discarded. It
 // cannot silently become evidence; remaining two positions are insufficient.
 Memory unknown=m;unknown.word(0x5200,0xdeadbeef);assert(!scan(q,unknown).side);
 // A native barrier through the middle separates clusters rather than allowing
 // an unrelated same-domain component to bridge evidence across it.
 Memory boundary=m;boundary.word(0x4004,0x7000);boundary.base(0x7000,Memory::button,0x5000);assert(!scan(q,boundary).side);
 // A spatially adjacent branch behind either opaque barrier cannot veto the
 // completed local segment or be used to build its evidence.
 for(uint32_t barrierType:{Memory::map,Memory::button}){
  Memory neighbour=m;neighbour.word(0x6004,0x7000);neighbour.base(0x7000,barrierType,0x8000);
  neighbour.icon(0x8000,0x8100,720,255,21,28,0,1);
  assert(scan(q,neighbour).side==1);
  auto neighbourRequest=q;neighbourRequest.target=0x8000;
  assert(!scan(neighbourRequest,neighbour).side);
 }
 // An invalid fourth member inside the same segment must veto every member,
 // rather than letting the other three silently move as a partial cluster.
 Memory badMember=m;badMember.word(0x6004,0x7000);badMember.icon(0x7000,0x7100,710,255,21,28,0,1);
 badMember.word(0x720c,1);
 for(uint32_t node:{0x4000u,0x5000u,0x6000u,0x7000u}){auto member=q;member.target=node;assert(!scan(member,badMember).side);}
 // Domain-sibling cycles, missing pointers and children in a different Split
 // never become accepted current-call evidence.
 Memory cycle=m;cycle.word(0x6004,0x4000);assert(!scan(q,cycle).side);
 Memory missing=m;missing.data.erase(0x600c);assert(!scan(q,missing).side);
 Memory cross=m;cross.base(0x5000,Memory::split,0x6000);cross.word(0x5008,0x5100);assert(!scan(q,cross).side);
 Memory changed=m;changed.mutateAt=0x2100;changed.mutateRead=2;assert(!scan(q,changed).side);
 Memory changedNeighbour=m;changedNeighbour.mutateAt=0x500c;changedNeighbour.mutateRead=2;assert(!scan(q,changedNeighbour).side);
 unsigned freshnessChecks=0;const auto staleScene=scanNative(q,m,[&]()noexcept{return ++freshnessChecks==1;});
 assert(freshnessChecks==2&&!staleScene.side&&!staleScene.siblingChainComplete);
 // A separately invalid branch after the complete local cluster does not
 // authorize itself and does not require traversing its unknown children.
 Memory unrelated=m;unrelated.word(0x6004,0x7000);unrelated.icon(0x7000,0x7100,500,450,20,20,0,1);
 unrelated.base(0x7200,Memory::button,0);assert(scan(q,unrelated).side==1);
 // Standard BF2's three overlapping foreground/background pairs in one row.
 Memory stock=m;stock.word(0x3004,0x4000);stock.icon(0x4000,0x4100,660,250,36,36,0x5000,0);
 stock.icon(0x5000,0x5100,699,250,36,36,0x6000,0);stock.icon(0x6000,0x6100,738,250,36,36,0,0);
 assert(scan(q,stock).side==1);
 // An indistinguishable decorative trio also passes: geometry is a heuristic,
 // not proof of the creator's semantic intention.
 Memory decoration;setup(decoration);assert(scan(q,decoration).side==1);
 // At capacity, explicitly bound the whole scan and fail on the 33rd branch.
 // Extra branches are valid but far away vertically, so the original three
 // remain the only local cluster. This is a synthetic worst case, not FPS.
 Memory large=m;large.word(0x6004,0x10000);
 for(unsigned i=0;i<29;++i){const uint32_t node=0x10000+i*0x400,next=i==28?0:node+0x400;
  large.icon(node,node+0x100,685,400,21,28,next,0);}
 auto full=scan(q,large);assert(full.siblingChainComplete&&full.side==1&&full.pictures==32);
 large.word(0x10000+28*0x400+4,0x20000);large.icon(0x20000,0x20100,685,400,21,28,0,0);
 assert(!scan(q,large).siblingChainComplete);
 const auto start=std::chrono::steady_clock::now();unsigned sum=0;
 for(unsigned i=0;i<10000;++i)sum+=scan(q,m).side==1;
 const auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
 Memory bounded=m;bounded.word(0x6004,0x10000);
 for(unsigned i=0;i<29;++i){const uint32_t node=0x10000+i*0x400,next=i==28?0:node+0x400;bounded.icon(node,node+0x100,685,400,21,28,next,0);}
 const auto wideStart=std::chrono::steady_clock::now();unsigned sumWide=0;
 for(unsigned i=0;i<1000;++i)sumWide+=scan(q,bounded).side==1;
 const auto wideUs=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-wideStart).count();
 assert(sum==10000&&sumWide==1000);
 std::printf("PASS native cluster: current-domain fresh reread, Show hidden, exact opaque barriers, conservative unknown and scene gates; 10000 small scans %lld us; 1000 32-picture scans %lld us\n",static_cast<long long>(us),static_cast<long long>(wideUs));
}
