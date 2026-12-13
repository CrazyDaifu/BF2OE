#include "../src/group_edge_runtime.hpp"
#include "../src/hud_layout_viewport.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>
using namespace hudanchor;
static const float parent[5]={-400,-300,800,600,1};
static TreeLayout leftGroup(){TreeLayout out;out.valid=true;out.group.add(-390,100);out.group.add(-350,100);out.group.add(-350,140);out.group.add(-390,140);out.group.finish(true,true);return out;}
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
static void layoutViewportReads(){
 constexpr uint32_t exe=0x400000u;
 uint32_t renderer=0x2000u,width=1600,height=900,unreadable=0;
 unsigned reads=0;
 auto read=[&](uint32_t address,uint32_t& value){
  ++reads;
  if(address==unreadable)return false;
  if(address==exe+0x5a557cu)value=renderer;
  else if(address==renderer+0x24u)value=width;
  else if(address==renderer+0x28u)value=height;
  else return false;
  return true;
 };
 auto size=readHudLayoutViewport(exe,read);
 assert(size.valid()&&size.width==1600&&size.height==900&&reads==3);
 renderer=0x3000u;width=2560;height=1440;
 size=readHudLayoutViewport(exe,read);
 assert(size.valid()&&size.width==2560&&size.height==1440&&reads==6);
 for(const auto address:{exe+0x5a557cu,renderer+0x24u,renderer+0x28u}){
  unreadable=address;
  size=readHudLayoutViewport(exe,read);
  assert(!size.valid()&&!size.width&&!size.height);
 }
 unreadable=0;height=0;
 assert(!readHudLayoutViewport(exe,read).valid());
 height=1;width=32768;
 assert(readHudLayoutViewport(exe,read).valid());
 width=32769;
 assert(!readHudLayoutViewport(exe,read).valid());
 renderer=0;reads=0;
 assert(!readHudLayoutViewport(exe,read).valid()&&reads==1);
 renderer=UINT32_MAX-0x28u;reads=0;
 assert(!readHudLayoutViewport(exe,read).valid()&&reads==1);
 reads=0;
 assert(!readHudLayoutViewport(UINT32_MAX-0x5a557cu,read).valid()&&!reads);
}
int main(){
 layoutViewportReads();
 const auto viewport=hudlayoutplan::Viewport::make(1600,900);
 auto p=hudlayoutplan::Placement::resolve(parent,-1,viewport);
 assert(p.valid);near(p.shift,-400.f/3);near(p.resolved[0],parent[0]+p.shift);
 assert(!std::memcmp(p.source,parent,20)&&!std::memcmp(p.resolved+1,parent+1,16));
 p.addOffsetX(38.5f);
 near(p.shift,-400.f/3+38.5f);near(p.resolved[0],parent[0]+p.shift);
 assert(!std::memcmp(p.source,parent,20)&&!std::memcmp(p.resolved+1,parent+1,16));
 p.addOffsetX(std::numeric_limits<float>::infinity());
 assert(!p.valid);
 assert(!hudlayoutplan::Placement::resolve(parent,2,viewport).valid);
 assert(!hudlayoutplan::Placement::resolve(nullptr,0,viewport).valid);
 assert(!hudlayoutplan::Viewport::make(0,900).valid);
 float invalid[5];std::memcpy(invalid,parent,20);invalid[0]=std::numeric_limits<float>::infinity();
 assert(!hudlayoutplan::Placement::resolve(invalid,-1,viewport).valid);
 const float aspects[][2]={{800,600},{1280,800},{2520,1080},{3840,1080},{600,900}};
 for(const auto& dims:aspects){
  const auto v=hudlayoutplan::Viewport::make(dims[0],dims[1]);
  const auto value=hudlayoutplan::Placement::resolve(parent,1,v);assert(value.valid);
  near(value.shift,v.edge>0?v.edge:0);assert(!std::memcmp(value.source,parent,20));
 }
 Runtime r;unsigned reads=0;float w=1600,h=900;bool readable=true;
 auto sample=[&](float& outW,float& outH)noexcept{++reads;outW=w;outH=h;return readable;};
 assert(!r.selectViewport(false,sample)&&reads==0); // outside domains cannot sample or borrow
 assert(r.selectViewport(true,sample)&&reads==1);
 r.enter(1,100,{},parent,true);assert(r.viewportScoped&&r.top()->viewportOwner);
 w=2520;h=1080;
 assert(r.selectViewport(true,sample)&&reads==1); // nested canonical root inherits
 r.enter(2,200,{},parent,true);assert(!r.top()->viewportOwner);
 assert(r.selectViewport(false,sample)&&reads==1);
 r.enter(3,300,leftGroup(),parent,false);assert(r.top()->owner);near(r.top()->ownShift,-400.f/3);
 const auto normalShift=r.top()->ownShift;float inherited[5];std::memcpy(inherited,r.top()->adjusted,20);
 r.enter(4,400,{},inherited,false,Runtime::FrameKind::Map,-1);assert(!r.top()->ownShift);near(r.shift,normalShift);
 r.leave(4,400,Runtime::FrameKind::Map);r.leave(3,300);r.leave(2,200);
 assert(r.viewportScoped&&r.selectViewport(false,sample)&&reads==1);
 TreeLayout mapBarrier;mapBarrier.evidence.reason=TopologyFailure::Map;
 r.enter(5,500,mapBarrier,parent,false,Runtime::FrameKind::Map,-1);
 near(r.top()->ownShift,normalShift);assert(r.top()->placement.valid);
 assert(r.armRestore(0x1234,0x42,Runtime::RestoreMode::ComposedX));
 r.restored();r.leave(5,500,Runtime::FrameKind::Map);r.leave(1,100);
 assert(!r.viewportScoped&&!r.viewport.valid&&!r.hasBorrowedParent()&&!r.depth);
 assert(r.selectViewport(true,sample)&&reads==2); // independent next traversal refreshes
 r.enter(6,600,{},parent,true);r.enter(7,700,leftGroup(),parent,false);
 near(r.top()->ownShift,-300);r.leave(7,700);r.leave(6,600);
 readable=false;
 assert(!r.selectViewport(true,sample)&&reads==3);assert(r.width==0&&r.height==0);
 TreeLayout failed;failed.evidence.reason=TopologyFailure::Screen;
 r.enter(8,800,failed,parent,true);assert(r.viewportScoped&&!r.viewport.valid);
 readable=true;
 assert(!r.selectViewport(true,sample)&&reads==3); // failed root cannot be repaired by a child
 r.enter(9,900,{},parent,true);r.enter(10,1000,leftGroup(),parent,false);
 assert(!r.top()->owner&&!r.top()->ownShift);r.leave(10,1000);r.leave(9,900);r.leave(8,800);
 assert(!r.viewportScoped&&!r.viewport.valid);
 assert(r.selectViewport(true,sample)&&reads==4);r.enter(11,1100,{},parent,true);
 r.enter(12,1200,mapBarrier,parent,false,Runtime::FrameKind::Map,1);near(r.top()->ownShift,300);
 r.leave(12,1200,Runtime::FrameKind::Map);r.leave(11,1100);
 assert(!r.depth&&!r.broken&&!r.viewportScoped);
 // With a fractional X origin, undoing by subtracting the move can round
 // away source bits. The failed write must restore the original parent word.
 float source[5]={-390.1f,100.f,800.f,600.f,0.f};
 const uint32_t opaque=0x7fc12345;std::memcpy(source+4,&opaque,4);
 r.enter(13,1300,{},parent,true);
 for(const auto kind:{Runtime::FrameKind::Split,Runtime::FrameKind::Map}){
  r.enter(14,1400,kind==Runtime::FrameKind::Map?mapBarrier:leftGroup(),source,false,kind,-1);
  assert(r.top()->owner&&r.top()->ownShift&&r.top()->placement.valid);
  r.cancelShift();
  assert(!r.top()->owner&&!r.top()->ownShift&&!r.shift&&!r.top()->placement.valid);
  assert(!std::memcmp(r.top()->adjusted,source,sizeof source));
  r.leave(14,1400,kind);
 }
 r.leave(13,1300);
 std::puts("PASS layout plan: preserved source/opaque words, aspects, shared Map/group owner, one sample per outer domain, nested/failure/next-root/restore lifecycle");
}
