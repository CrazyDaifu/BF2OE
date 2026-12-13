#include "../src/group_edge_runtime.hpp"
#include "../src/batch_math_capture.hpp"
#include "fixtures/canvas_scope_before_r36.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <limits>
using hudanchor::TreeLayout;
static unsigned checks=0;
static const float parent[5]={-400,-300,800,600,1};
static TreeLayout box(float l,float r){TreeLayout out;out.valid=true;out.leaves=1;
 out.group.add(l,100);out.group.add(r,100);out.group.add(r,140);out.group.add(l,140);out.group.finish(true,true);return out;}
template<class A,class B> static void sameFrame(const A& a,const B& b){
 assert(a.node==b.node&&a.frame==b.frame&&unsigned(a.kind)==unsigned(b.kind)&&unsigned(a.restoreMode)==unsigned(b.restoreMode));
 assert(a.inGame==b.inGame&&a.domain==b.domain&&a.owner==b.owner&&a.blocked==b.blocked&&a.viewportOwner==b.viewportOwner);
 assert(a.ownShift==b.ownShift&&a.shift==b.shift&&a.sidePermissions==b.sidePermissions&&a.areaSide==b.areaSide);
 assert(a.passiveAllowed==b.passiveAllowed&&a.weaponGui==b.weaponGui&&a.weaponGuiSelector==b.weaponGuiSelector);
 assert(unsigned(a.barrierReason)==unsigned(b.barrierReason)&&a.argument==b.argument&&a.savedWord==b.savedWord&&a.savedParent==b.savedParent);
 assert(a.sourceParent==b.sourceParent);
 assert(!std::memcmp(a.adjusted,b.adjusted,20)&&a.observed.group.fault==b.observed.group.fault);
 assert(a.placement.valid==b.placement.valid&&a.placement.shift==b.placement.shift);
 assert(!std::memcmp(a.placement.source,b.placement.source,20)&&!std::memcmp(a.placement.resolved,b.placement.resolved,20));
}
template<class A,class B> static void same(const A& a,const B& b);
static void reusedSlots(){
 // Reusing a Frame must reset stale restore/owner/diagnostic state, including
 // when the next entry has no readable parent. Compare the prior assignment
 // implementation rather than object padding.
 auto current=std::make_unique<hudanchor::Runtime>();auto prior=std::make_unique<legacy_hudanchor::Runtime>();
 auto& a=*current;auto& b=*prior;a.width=b.width=1600;a.height=b.height=900;
 for(unsigned round=0;round<32;++round){
  const auto layout=box(round&1?350.f:-390.f,round&1?390.f:-350.f);
  a.enter(1,100,layout,parent,true);b.enter(1,100,layout,parent,true);same(a,b);
  a.top()->sourceParent=b.top()->sourceParent=0xabcde;
  a.top()->savedParent=b.top()->savedParent=0x11223344;
  a.top()->savedWord=b.top()->savedWord=0x55667788;
  a.top()->observed.drawn=b.top()->observed.drawn=round+3;
  a.leave(1,100);b.leave(1,100);same(a,b);
  a.enter(2,200,{},nullptr,true);b.enter(2,200,{},nullptr,true);same(a,b);
  assert(!a.top()->sourceParent&&!a.top()->savedParent&&!a.top()->savedWord&&!a.top()->argument);
  assert(!a.top()->observed.drawn&&!a.top()->layout.signature&&!a.top()->layout.leaves);
  a.leave(2,200);b.leave(2,200);same(a,b);
 }
}
template<class A,class B> static void same(const A& a,const B& b){
 assert(a.depth==b.depth&&a.active==b.active&&a.broken==b.broken&&a.shift==b.shift&&a.viewportScoped==b.viewportScoped);
 assert(a.candidateGroups==b.candidateGroups&&a.stableGroups==b.stableGroups&&a.closedGroups==b.closedGroups&&a.shiftedGroups==b.shiftedGroups);
 assert(a.argument==b.argument&&a.savedParent==b.savedParent&&!std::memcmp(a.adjusted,b.adjusted,20));
 for(unsigned i=0;i<a.depth;++i)sameFrame(a.frames[i],b.frames[i]);++checks;
}
static void owners(float w,float h,unsigned scenario){
 auto current=std::make_unique<hudanchor::Runtime>();auto prior=std::make_unique<legacy_hudanchor::Runtime>();
 auto& a=*current;auto& b=*prior;a.width=b.width=w;a.height=b.height=h;
 a.enter(1,100,{},parent,true);b.enter(1,100,{},parent,true);same(a,b);
 auto group=box(-390,-350);int side=0,companion=0;float offset=0;
 switch(scenario){case 0:break;case 1:group=box(350,390);break;case 2:group=box(385,430);break;
 case 3:group=box(-20,20);break;case 4:group.flowLeaves=group.leaves;group.flowSide=-1;break;
 case 5:group=box(350,390);group.flowLeaves=group.leaves;group.flowSide=1;break;
 case 6:group=box(-260,-210);a.top()->sidePermissions=b.top()->sidePermissions=3;break;
 case 7:group.valid=false;group.evidence.reason=hudanchor::TopologyFailure::Callback;break;
 case 8:group.fullCanvas=true;break;case 9:group.partitionable=true;group.nativeSplit=true;break;
 case 10:side=-1;group.evidence.reason=hudanchor::TopologyFailure::Map;break;
 case 11:group=box(350,390);companion=1;offset=7;break;default:assert(false);}
 using A=hudanchor::Runtime;using B=legacy_hudanchor::Runtime;
 const auto ak=side?A::FrameKind::Map:A::FrameKind::Split;const auto bk=side?B::FrameKind::Map:B::FrameKind::Split;
 a.enter(2,200,group,parent,A::ContainerBoundary::None,ak,side,0,true,companion,0,offset);
 b.enter(2,200,group,parent,B::ContainerBoundary::None,bk,side,0,true,companion,0,offset);same(a,b);
 float inherited[5];std::memcpy(inherited,a.top()->adjusted,20);
 a.enter(3,300,group,inherited,false,A::FrameKind::Transform);b.enter(3,300,group,inherited,false,B::FrameKind::Transform);same(a,b);
 assert(!a.top()->ownShift||!a.frames[1].owner); // descendants never gain a second owner
 a.leave(3,300,A::FrameKind::Transform);b.leave(3,300,B::FrameKind::Transform);same(a,b);
 if(a.top()->ownShift){const bool aa=a.armRestore(0x1234,0xdeadbeef,side?A::RestoreMode::ComposedX:A::RestoreMode::ArgumentPointer);
  const bool bb=b.armRestore(0x1234,0xdeadbeef,side?B::RestoreMode::ComposedX:B::RestoreMode::ArgumentPointer);assert(aa==bb);same(a,b);
  a.restored();b.restored();same(a,b);}
 a.leave(2,200,ak);b.leave(2,200,bk);same(a,b);a.leave(1,100);b.leave(1,100);same(a,b);
 assert(!a.depth&&!a.viewportScoped&&!a.hasBorrowedParent());
}
static void rowChecks(unsigned w,unsigned h){
 Bf2oeHudLayout::Canvas old;const bool valid=Bf2oeHudLayout::ViewportCanvas(w,h,0,0,old);
 const auto viewport=hudlayoutplan::Viewport::make(float(w),float(h));assert(valid==viewport.valid);
 if(valid)assert(viewport.edgeNdcOffset==float(Bf2oeHudLayout::EdgeNdcOffset(old)));
 hudmath::Matrix rows{};rows[0][0]=valid?float(Bf2oeHudLayout::CenteredNdcScaleX(old)):0;
 rows[1][1]=-1.f/300;rows[3][3]=1;
 for(unsigned fault=0;fault<10;++fault){auto changed=rows;
  switch(fault){case 0:break;case 1:changed[0][0]*=-1;break;case 2:changed[0][1]=.01f;break;
  case 3:changed[0][3]=w?2.f/w:0;break;case 4:changed[0][3]=w?3.f/w:0;break;
  case 5:changed[1][3]=h?2.f/h:0;break;case 6:changed[1][3]=h?3.f/h:0;break;
  case 7:changed[3][3]=0;break;case 8:changed[0][0]=std::numeric_limits<float>::quiet_NaN();break;case 9:changed[1][1]=0;break;}
  const bool expected=legacy_hudanchor::centeredRows(changed,w,h);
  assert(expected==hudanchor::centeredRows(changed,w,h)&&expected==hudanchor::centeredRows(changed,viewport));++checks;
 }
}
static void certificate(){
 hudbatchmath::Source source;source.renderer=1;source.camera=2;source.epoch=1;source.mode=1;source.domainSites=hudbatchmath::NativeDomainMask;
 source.width=800;source.height=600;source.nearPlane=.01f;source.farDistance=1;
 source.world=source.view=hudmath::identity();source.world[1][1]=-1;
 source.projection[0][0]=2.f/800;source.projection[1][1]=2.f/600;source.projection[2][2]=1;source.projection[3][2]=-.01f;source.projection[3][3]=1;
 hudbatchmath::Emission emission;emission.observe(1,0,6,&source);
 hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=3;evidence.width=evidence.targetWidth=1600;evidence.height=evidence.targetHeight=900;
 hudlayoutplan::Viewport viewport;
 const auto result=hudbatchmath::certify(emission,1,6,&source,evidence,&viewport);assert(result&&viewport.valid);
 assert(viewport.width==1600&&viewport.height==900&&hudanchor::centeredRows(result.rows,viewport));++checks;
 evidence.x=1;const auto rejected=hudbatchmath::certify(emission,1,6,&source,evidence,&viewport);assert(!rejected&&!viewport.valid);++checks;
 viewport=hudlayoutplan::Viewport::make(1600,900);
 const auto missing=hudbatchmath::certify(emission,1,6,nullptr,evidence,&viewport);assert(!missing&&!viewport.valid);++checks;
 viewport=hudlayoutplan::Viewport::make(1600,900);evidence.x=0;evidence.viewportObserved=false;
 const auto unobserved=hudbatchmath::certify(emission,1,6,&source,evidence,&viewport);assert(!unobserved&&!viewport.valid);++checks;
 viewport=hudlayoutplan::Viewport::make(1600,900);evidence.viewportObserved=true;++evidence.targetWidth;
 const auto wrongTarget=hudbatchmath::certify(emission,1,6,&source,evidence,&viewport);assert(!wrongTarget&&!viewport.valid);++checks;
}
int main(){
 const unsigned dimensions[][2]={{800,600},{1280,1024},{1600,900},{1280,800},{2520,1080},{3840,1080},{1919,1079},{600,900},{65536,1},{1,65536},{0,900},{1600,0},{65537,900}};
 for(const auto& dims:dimensions){rowChecks(dims[0],dims[1]);for(unsigned scenario=0;scenario<12;++scenario)owners(float(dims[0]),float(dims[1]),scenario);}
 for(unsigned w=639;w<=2561;w+=37)for(unsigned h=479;h<=1441;h+=53)rowChecks(w,h);
 certificate();reusedSlots();std::printf("PASS canvas scope reuse: %u exact R35 Runtime/row checks; flow, inherited side, single owner, Map, restore, invalid/aspect/odd/extreme dimensions, certified viewport, reused Frame slots\n",checks);
}
