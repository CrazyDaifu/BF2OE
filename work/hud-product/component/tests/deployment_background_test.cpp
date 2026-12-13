#include "../src/deployment_background.hpp"
#include "../src/group_edge_runtime.hpp"
#include "vehicle_armor_panel_cases.hpp"
#include "../src/vehicle_hud_bindings.hpp"
#include <cassert>
#include <map>
#include <cstdio>
#include <limits>
struct Mem {
 static constexpr uint32_t exe=0x400000,node=0x10000,splitV=0x20000,show=0x30000,pred=0x50000,items=0x60000;
 std::map<uint32_t,uint32_t> data;uint32_t changed=0;unsigned count=0;
 bool operator()(uint32_t p,uint32_t& v){auto it=data.find(p);if(it==data.end())return false;v=it->second;if(p==changed&&++count>1)v^=1;return true;}
 Mem(){const auto iv=exe+0x49e968,sv=exe+0x5386c8,pv=exe+0x54b168;
  data[exe+0x58734c]=items;data[items]=iv;data[iv+0x10]=exe+0x66240;data[iv+0x14]=exe+0x682e0;data[iv+0x18]=exe+0x681a0;
  data[items+0x1d0]=0x10000;data[items+0x198]=1;
  data[node]=splitV;data[splitV+0x54]=exe+0x4358f0;data[splitV+0x68]=exe+0xd2ab0;data[node+8]=show;
  data[show]=sv;data[sv+0x54]=exe+0x435df0;data[show+4]=0x40000;data[show+8]=pred;data[show+0x14]=0x3f800000;
  data[pred]=pv;data[pv+0x5c]=exe+0x42dec0;data[pred+8]=items+0x198;
 }
};
static bool test(Mem& m){return hudbackground::isIngameHudSplit(Mem::node,Mem::exe,hudanchor::readHudSceneState(Mem::exe,m),m);}
static hudanchor::TreeLayout panel(float left,float top,float right,float bottom){
 hudanchor::TreeLayout layout;
 layout.valid=true;layout.nativeSplit=true;layout.leaves=1;layout.pictureLeaves=1;
 layout.group.add(left,top);layout.group.add(right,top);
 layout.group.add(right,bottom);layout.group.add(left,bottom);
 layout.group.finish(true,true);
 layout.pictureBounds=layout.group.bounds;
 return layout;
}
static int cornerSide(const float* parent,const hudanchor::TreeLayout& layout){
 return hudbackground::cornerSide(parent,layout,hudlayoutplan::Viewport::make(1600,900));
}
static void cornerCases(){
 const float animatedLeft[]={-346.3333f,263,400,64,0};
 const float animatedRight[]={-63,197,600,100,0};
 const float mirroredLeft[]={-537,197,600,100,0};
 const float cornerLeft[]={-401,263,400,64,0};
 const float cornerRight[]={1,263,400,64,0};
 const auto left=panel(-449.3333f,261,-49.3333f,300);
 const auto right=panel(238,261,638,300);
 assert(hudbackground::isBottomCarrier(animatedLeft));
 assert(hudbackground::isBottomCarrier(animatedRight));
 assert(hudbackground::isBottomCarrier(mirroredLeft));
 assert(!hudanchor::cornerCanvasSide(animatedLeft)&&!hudanchor::cornerCanvasSide(animatedRight));
 assert(cornerSide(animatedLeft,left)==-1);
 assert(cornerSide(animatedRight,right)==1);
 assert(cornerSide(mirroredLeft,panel(-638,261,-238,300))==-1);
 assert(cornerSide(cornerLeft,panel(-395,268,-262,295))==-1);
 assert(cornerSide(cornerRight,panel(262,268,395,295))==1);
 assert(!cornerSide(animatedLeft,panel(-449,261,16,300)));
 assert(!cornerSide(animatedRight,panel(-5,261,638,300)));
 assert(!cornerSide(animatedLeft,panel(-340,261,-39,300)));
 assert(!cornerSide(animatedRight,panel(20,261,315,300)));
 assert(!cornerSide(animatedLeft,panel(-449,200,-49,239)));
 auto mixed=left;mixed.flowLeaves=1;
 assert(!cornerSide(animatedLeft,mixed));
 auto unknown=left;unknown.valid=false;
 assert(!cornerSide(animatedLeft,unknown));
 auto fullscreen=right;fullscreen.fullCanvas=true;
 assert(!cornerSide(animatedRight,fullscreen));
 const float tall[]={-346.3333f,150,400,151,0};
 const float tooWide[]={-400,197,800,100,0};
 const float wideRight[]={-63,197,710,100,0};
 const float wideLeft[]={-647,197,710,100,0};
 assert(cornerSide(wideRight,right)==1);
 assert(cornerSide(wideLeft,panel(-638,261,-238,300))==-1);
 assert(cornerSide(wideRight,panel(360,240,398,270))==1);
 assert(cornerSide(wideLeft,panel(-398,240,-360,270))==-1);
 assert(!cornerSide(wideLeft,panel(-398,120,-360,270)));
 const float touchesLeft[]={-402,263,2,64,0},touchesRight[]={400,263,2,64,0};
 const auto insetLeft=panel(-395,268,-262,295),insetRight=panel(262,268,395,295);
 assert(hudanchor::cornerCanvasSide(touchesLeft)==-1&&hudanchor::cornerCanvasSide(touchesRight)==1);
 // A gameplay corner may touch the old canvas. Deployment requires overlap
 // before the content can qualify as a passive bottom branch.
 assert(!hudbackground::isBottomCarrier(touchesLeft)&&!cornerSide(touchesLeft,insetLeft));
 assert(!hudbackground::isBottomCarrier(touchesRight)&&!cornerSide(touchesRight,insetRight));
 const float lowerBoundary[]={-400,150,400,110,0},upperBoundary[]={-400,190,400,150,0};
 for(const auto* rect:{lowerBoundary,upperBoundary}){
  assert(hudanchor::cornerCanvasSide(rect)==-1);
  assert(hudbackground::isBottomCarrier(rect)&&cornerSide(rect,insetLeft)==-1);
 }
 const float lowTop[]={-400,149,400,111,0},lowBottom[]={-400,150,400,109,0};
 const float highBottom[]={-400,191,400,150,0},highHeight[]={-400,189,400,151,0};
 const float zeroHeight[]={-400,263,400,0,0},zeroWidth[]={-400,263,0,64,0};
 for(const auto* rect:{lowTop,lowBottom,highBottom,highHeight,zeroHeight,zeroWidth}){
  assert(!hudanchor::cornerCanvasSide(rect));
  assert(!hudbackground::isBottomCarrier(rect)&&!cornerSide(rect,insetLeft));
 }
 const float outside[]={400,197,100,100,0};
 const float tooHigh[]={-346.3333f,130,400,64,0};
 const float notBottom[]={-346.3333f,150,400,80,0};
 const float nonfinite[]={-346.3333f,263,400,std::numeric_limits<float>::infinity(),0};
 for(const auto* rect:{tall,tooWide,outside,tooHigh,notBottom,nonfinite}){
  assert(!hudbackground::isBottomCarrier(rect));
  assert(!cornerSide(rect,left));
 }
 assert(!hudbackground::isBottomCarrier(nullptr));
}
static void placementInBothScenes(){
 using hudanchor::Runtime;
 const float canvas[]={-400,-300,800,600,0};
 const float left[]={-346,263,400,64,0},right[]={-63,197,600,100,0};
 for(const auto width:{800.f,1600.f,2520.f})for(bool overlay:{false,true})for(int side:{-1,1}){
  Runtime r;r.width=width;r.height=width==800?600.f:900.f;
  const auto* carrier=side<0?left:right;
  const auto content=side<0?panel(-449,261,-49,300):panel(238,261,638,300);
  r.enter(1,1,{},canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,!overlay);
  const auto viewport=hudlayoutplan::Viewport::make(r.width,r.height);
  const int provenSide=overlay?hudbackground::cornerSide(carrier,content,viewport):0;
  r.enter(2,2,content,carrier,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,0,provenSide,true,0,0,0.f,overlay);
  const auto placed=r.top()->placement;
  const float delta=viewport.edge;
  assert(r.top()->owner==(delta>0.f));
  assert(std::fabs(r.top()->ownShift-side*delta)<.001f);
  const auto expectedX=carrier[0]+side*delta;
  assert(std::fabs(r.top()->adjusted[0]-expectedX)<.001f);
  for(unsigned j=1;j<4;++j)assert(r.top()->adjusted[j]==carrier[j]);
  if(delta>0.f)assert(placed.valid);
  r.leave(2,2);r.leave(1,1);
 }
}
static void outboardPanelKeepsNativePosition(){
 using hudanchor::Runtime;
 const float canvas[]={-400,-300,800,600,0};
 const float rightCarrier[]={1,263,400,64,0},leftCarrier[]={-401,263,400,64,0};
 const auto bothSides=panel(-506,216,506,292);
 auto partition=bothSides;
 partition.independentSides=true;
 for(const int side:{-1,1}){
  const auto content=side>0?panel(228,216,506,292):panel(-506,216,-228,292);
  const auto* carrier=side>0?rightCarrier:leftCarrier;
  for(const float width:{1600.f,2520.f})for(const bool overlay:{false,true})for(const bool splitSides:{false,true}){
   Runtime runtime;runtime.width=width;runtime.height=900;
   runtime.enter(1,1,{},canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,!overlay);
   if(splitSides){
    runtime.enter(2,2,partition,canvas,false);
    if(!overlay)assert(runtime.top()->sidePartition);
   }
   const int provenSide=overlay?hudbackground::cornerSide(carrier,content,runtime.viewport):0;
   runtime.enter(3,3,content,carrier,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,
                 0,provenSide,!overlay,0,0,0.f,provenSide!=0);
   assert(runtime.top()->ownShift==0&&!runtime.top()->owner);
   assert(runtime.top()->authoredCornerVeto==(!overlay&&!splitSides));
   assert(!std::memcmp(runtime.top()->adjusted,carrier,sizeof rightCarrier));
  }
  // An in-canvas Picture with a slightly overlong Text rectangle should
  // keep ordinary anchoring in both scenes. Only the group extends past 400.
  auto textOverhang=side>0?panel(262,216,407,292):panel(-407,216,-262,292);
  textOverhang.pictureBounds=side>0?hudanchor::Bounds{262,216,396,292}:hudanchor::Bounds{-396,216,-262,292};
  textOverhang.leaves=2;
  for(const bool overlay:{false,true}){
   Runtime runtime;runtime.width=1600;runtime.height=900;
   runtime.enter(1,1,{},canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,!overlay);
   const int provenSide=overlay?hudbackground::cornerSide(carrier,textOverhang,runtime.viewport):0;
   runtime.enter(3,3,textOverhang,carrier,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,
                 0,provenSide,!overlay,0,0,0.f,provenSide!=0);
   assert(runtime.top()->owner&&!runtime.top()->authoredCornerVeto);
   assert(std::fabs(runtime.top()->ownShift-side*runtime.viewport.edge)<.001f);
  }
  const auto padding=side>0?panel(228,216,402,292):panel(-402,216,-228,292);
  assert(cornerSide(carrier,padding)==side);
  // The captured BOH ammo Split extends slightly past the physical edge
  // before any correction. The proposed shift would hide most of its plate.
  auto ammo=side>0?panel(371,-580,556,324):panel(-556,-580,-371,324);
  ammo.pictureBounds=side>0?hudanchor::Bounds{375.5f,210,555.5f,324}:hudanchor::Bounds{-555.5f,210,-375.5f,324};
  Runtime ammoRuntime;ammoRuntime.width=1600;ammoRuntime.height=900;
  for(const bool overlay:{false,true,false}){
   ammoRuntime.enter(1,1,{},canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,!overlay);
   const int provenSide=overlay?hudbackground::cornerSide(carrier,ammo,ammoRuntime.viewport):0;
   ammoRuntime.enter(3,3,ammo,carrier,Runtime::ContainerBoundary::None,Runtime::FrameKind::Split,
                     0,provenSide,!overlay,0,0,0.f,provenSide!=0);
   assert(ammoRuntime.top()->blocked&&!ammoRuntime.top()->owner&&!ammoRuntime.top()->ownShift);
   assert(ammoRuntime.top()->authoredCornerVeto==!overlay);
   ammoRuntime.leave(3,3);ammoRuntime.leave(1,1);
  }
  // A narrower viewport doesn't prove the complete authored group fits.
  assert(hudbackground::cornerSide(carrier,content,hudlayoutplan::Viewport::make(1440,900))==side);
 }
}
static void vehicleRosterBinding(){
 constexpr auto exe=Mem::exe;
 constexpr uint32_t manager=0x71000,model=0x72000;
 const auto modelType=exe+0x531c18u;
 Mem m;
 m.data[Mem::node+4]=0;
 m.data[Mem::splitV+0x54]=exe+0x42d340u;
 m.data[exe+0x610890u]=manager;
 m.data[manager]=exe+0x526130u;
 m.data[manager+0x130]=model;
 m.data[model]=modelType;
 m.data[modelType+4]=exe+0x389480u;
 m.data[model+0xa0]=0;
 m.data[Mem::pred+8]=model+0x24e;
 m.data[Mem::show+0x14]=0x3f000000;
 assert(hudvehicle::passengerRosterSelector(Mem::node,exe,m)==model+0xa0);
 auto wrong=m;wrong.data[Mem::pred+8]=model+0x24f;
 assert(!hudvehicle::passengerRosterSelector(Mem::node,exe,wrong));
 auto moving=m;moving.changed=Mem::pred+8;
 assert(!hudvehicle::passengerRosterSelector(Mem::node,exe,moving));
 auto hidden=m;hidden.data[Mem::show+0x14]=0;
 assert(!hudvehicle::passengerRosterSelector(Mem::node,exe,hidden));
}
static void vehicleOverlayPlacement(){
 using hudanchor::Runtime;
 const float canvas[]={-400,-300,800,600,0};
 const float carrier[]={-401,263,400,64,0};
 for(const bool deployment:{false,true}){
  Runtime r;r.width=1600;r.height=900;
  r.enter(1,1,{},canvas,Runtime::ContainerBoundary::ObservedCanvas,Runtime::FrameKind::Split,0,0,!deployment);
  auto roster=panel(-265,215,-146,245);
  roster.nativeSplit=false;roster.vehicleOverlaySide=-1;
  r.enter(2,2,roster,canvas,Runtime::ContainerBoundary::None,Runtime::FrameKind::Transform,0,-1,!deployment,0,0,0.f,deployment);
  assert(r.top()->owner&&std::fabs(r.top()->ownShift+400.f/3.f)<.001f);
  r.leave(2,2,Runtime::FrameKind::Transform);
  auto armor=panel(284,215,351,224);
  armor.nativeSplit=false;armor.barLeaves=1;armor.pictureLeaves=0;armor.vehicleOverlaySide=1;
  r.enter(3,3,armor,carrier,Runtime::ContainerBoundary::None,Runtime::FrameKind::Transform,0,1,!deployment,0,0,0.f,deployment);
  assert(r.top()->owner&&std::fabs(r.top()->ownShift-400.f/3.f)<.001f);
  r.leave(3,3,Runtime::FrameKind::Transform);
  armor.vehicleOverlaySide=0;
  r.enter(4,4,armor,carrier,false,Runtime::FrameKind::Transform);
  assert(!r.top()->owner&&!r.top()->ownShift);
 }
}
int main(){
 cornerCases();
 vehicle_armor_panel_cases::run();
 placementInBothScenes();
 outboardPanelKeepsNativePosition();
 vehicleRosterBinding();
 vehicleOverlayPlacement();
 {Mem m;assert(test(m));}
 {Mem m;m.data[Mem::items+0x1d0]=0;assert(!test(m));}
 {Mem m;m.data[Mem::items+0x198]=0;assert(!test(m));}
 {Mem m;m.data[Mem::show+0x14]=0x3f000000;assert(!test(m));}
 {Mem m;m.data[Mem::show+4]=0;assert(!test(m));}
 {Mem m;m.data[Mem::pred+8]=Mem::items+0x199;assert(!test(m));}
 {Mem m;m.data[Mem::splitV+0x68]=Mem::exe+0x1234;assert(!test(m));}
 {Mem m;m.data[Mem::node+8]=0x90000;assert(!test(m));}
 {Mem m;m.changed=Mem::show+4;assert(!test(m));}
 {Mem m;m.changed=Mem::exe+0x58734c;assert(!test(m));}
 {Mem m;m.changed=Mem::items+0x198;assert(!test(m));}
 {Mem m;m.data.erase(Mem::pred+8);assert(!test(m));}
 std::puts("PASS native direct Show evidence and complete shallow bottom panel geometry");
}
