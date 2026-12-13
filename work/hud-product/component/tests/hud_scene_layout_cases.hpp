#include "../src/hud_scene_state.hpp"
#include "../src/group_edge_runtime.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <cstring>
namespace scene_layout_cases {
using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,items=0x20000,vptr=exe+0x49e968;
 std::map<uint32_t,uint32_t> words;
 bool operator()(uint32_t a,uint32_t& value){auto i=words.find(a);if(i==words.end())return false;value=i->second;return true;}
 void scene(unsigned value){words[exe+0x58734c]=items;words[items]=vptr;
  words[vptr+0x10]=exe+0x66240;words[vptr+0x14]=exe+0x682e0;words[vptr+0x18]=exe+0x681a0;
  words[items+0x1d0]=0xa5001234u|(value<<16);}
 void name(const char* value){words[0x10000]=exe+0x5377d0;words[exe+0x537824]=exe+0x4358f0;words[0x1000c]=0x11000;
  const unsigned n=unsigned(std::strlen(value))+1;
  for(unsigned i=0;i<n;i+=4){uint32_t word=0;std::memcpy(&word,value+i,n-i<4?n-i:4);words[0x11000+i]=word;}}
};
using Boundary=Runtime::ContainerBoundary;using Kind=Runtime::FrameKind;
static const float parent[5]={-400,-300,800,600,1};
static TreeLayout box(float l,float t,float r,float b){TreeLayout value;value.valid=true;value.signature=1;
 value.group.add(l,t);value.group.add(r,t);value.group.add(r,b);value.group.add(l,b);value.group.finish(true,true);return value;}
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
static void sceneIdentity(){
 Memory m;assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
 m.scene(0);assert(readHudScene(Memory::exe,m)==HudScene::Passive);
 m.scene(1);assert(readHudScene(Memory::exe,m)==HudScene::Deployment);
 assert(readHudSceneState(Memory::exe,m).items==Memory::items);
 m.scene(2);assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
 for(auto p:{Memory::exe+0x58734c,Memory::items,Memory::vptr+0x10,Memory::vptr+0x14,Memory::vptr+0x18,Memory::items+0x1d0}){
  m.scene(0);m.words.erase(p);assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
 }
 m.scene(0);m.words[Memory::items]=Memory::exe+0x530ef8; // MapManager proxy is not HudItems.
 assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
 m.scene(0);m.words[Memory::vptr+0x14]++;assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
 m.scene(0);m.words[Memory::exe+0x58734c]=0xfffffff0;assert(readHudScene(Memory::exe,m)==HudScene::Unknown);
}
static void drawPermissionCases(){
 using P=HudDrawPermission;
 for(bool corner:{false,true})for(bool cover:{false,true}){
  assert(drawPermission(HudScene::Unknown,corner,cover)==P::Native);
  assert(drawPermission(HudScene::Passive,corner,cover)==P::Gameplay);
  const auto overlay=corner?P::PassiveOverlay:cover?P::CoverOverlay:P::Native;
  assert(drawPermission(HudScene::Deployment,corner,cover)==overlay);
 }
}
static void canonicalAreas(){
 Memory m;
 for(const auto* name:{"GlobalHud","IngameHud","Chat","BottomRightAnimateHud","BottomRightStaticHud",
   "BottomLeftStaticHud","BottomLeftAnimateHud","BottomRightStaticHudX","RightAmmo","SpawnMenu"}){
  m.name(name);assert(isNativeHudSplit(0x10000,Memory::exe,m));
 }
 m.name("BottomRightStaticHud");m.words[0x10000]=Memory::exe+0x535ec8;
 assert(!isNativeHudSplit(0x10000,Memory::exe,m));
}
static void deploymentCoordinates(){
 // AP kit icons and the spawn close picture are native siblings of the menu.
 // All must retain their shared centered deployment canvas, regardless of X.
 for(const auto& rect:{box(-385,-204,-235,-163),box(370,-269,386,-253),box(170,-300,419,-90)}){
  Runtime r;r.width=1600;r.height=900;
  r.enter(1,1,{},parent,Boundary::CanonicalHud,Kind::Split,0,0,false);
  r.enter(2,2,rect,parent,Boundary::None,Kind::Split,0,1,true,1);
  assert(r.top()->blocked&&r.top()->barrierReason==TopologyFailure::InteractionScene);
  assert(!r.top()->owner&&!r.top()->ownShift);near(r.top()->adjusted[0],-400);
  r.enter(3,3,{},parent,Boundary::CanonicalHud,Kind::Split,0,1,true);
  r.enter(4,4,{},parent,Boundary::None,Kind::Map,1);
  assert(r.top()->blocked&&!r.top()->ownShift&&!r.top()->owner);
  r.leave(4,4,Kind::Map);r.leave(3,3);r.leave(2,2);r.leave(1,1);
  assert(!r.depth&&!r.broken&&!r.viewportScoped);
 }
}
static void sharedAreaCoordinates(){
 // Actual bf2/AP primary ammo extent includes a 400-wide decorative picture.
 // At 1600x900 a single logical +133 1/3 moves the entire group +200 pixels.
 const auto ammo=box(238,262,638,301);
 assert(choose(ammo.group,1600,900).reason==Reason::ManualOrOverscan);
 const float sizes[][2]={{800,600},{1280,1024},{1600,900},{1920,1200},{2520,1080},{3840,1080}};
 for(const auto& size:sizes)for(int side:{-1,1}){
  const auto component=side>0?ammo:box(-638,262,-238,301);
  Runtime r;r.width=size[0];r.height=size[1];
  r.enter(1,1,{},parent,Boundary::CanonicalHud,Kind::Split,0,side,true);
  r.enter(2,2,component,parent,Boundary::None);
  const float rawDelta=float(Bf2oeHudLayout::EdgeDelta(size[0],size[1]));
  const float delta=rawDelta>0?rawDelta:0; // Narrow canvases retain authored X.
  near(r.top()->ownShift,side*delta);assert(r.top()->owner==(delta>0));
  if(delta>0){
   float inherited[5];std::memcpy(inherited,r.top()->adjusted,20);
   r.enter(3,3,box(262,270,341,278),inherited,Boundary::None);
   near(r.top()->ownShift,0);near(r.shift,side*delta);r.leave(3,3);
   assert(r.armRestore(0x30000,0x12345678,Runtime::RestoreMode::ArgumentPointer));
   assert(r.hasBorrowedParent());r.restored();
  }
  r.leave(2,2);near(r.shift,0);r.leave(1,1);assert(!r.depth&&!r.broken&&!r.hasBorrowedParent());
 }
 // Wide complete overscan derives the same side from geometry even when the
 // obsolete area hint is absent or disagrees. No name grants authority.
 for(int area:{0,-1}){Runtime r;r.width=1600;r.height=900;
  r.enter(1,1,{},parent,Boundary::CanonicalHud,Kind::Split,0,area,true);
  r.enter(2,2,ammo,parent,Boundary::None);near(r.top()->ownShift,400.f/3);assert(r.top()->owner&&!r.top()->blocked);
  r.leave(2,2);r.leave(1,1);}
}
static void companionAndBarriers(){
 Runtime r;r.width=1600;r.height=900;
 r.enter(1,1,{},parent,Boundary::CanonicalHud);
 r.enter(2,2,box(170,-300,419,-90),parent,Boundary::None,Kind::Split,0,0,true,1);
 near(r.top()->ownShift,400.f/3);r.leave(2,2);r.leave(1,1);
 for(auto reason:{TopologyFailure::Callback,TopologyFailure::UnknownDraw,TopologyFailure::Disabled,TopologyFailure::Screen}){
  Runtime denied;denied.width=1600;denied.height=900;TreeLayout bad;bad.evidence.reason=reason;
  denied.enter(1,1,{},parent,Boundary::CanonicalHud,Kind::Split,0,1,true);
  denied.enter(2,2,bad,parent,Boundary::None,Kind::Split,0,0,true,1);
  assert(denied.top()->blocked&&!denied.top()->owner&&!denied.top()->ownShift);
 }
 Runtime full;full.width=1600;full.height=900;auto canvas=box(-400,-300,400,300);canvas.fullCanvas=true;
 full.enter(1,1,{},parent,Boundary::CanonicalHud,Kind::Split,0,1,true);
 full.enter(2,2,canvas,parent,Boundary::None,Kind::Split,0,0,true,1);
 assert(full.top()->blocked&&!full.top()->ownShift&&!full.top()->owner);
}
inline void run(){sceneIdentity();drawPermissionCases();canonicalAreas();deploymentCoordinates();sharedAreaCoordinates();companionAndBarriers();
 std::puts("PASS native deployment identity, AP panel/icon coordinates, ammo shared-area placement across six aspect ratios, typed Map companion and strong barriers");}

} // namespace scene_layout_cases
