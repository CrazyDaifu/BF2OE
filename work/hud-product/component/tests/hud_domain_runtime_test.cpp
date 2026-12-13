#include "../src/group_edge_runtime.hpp"
#include "../src/capture_scene.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <cstring>
#include "hud_scene_layout_cases.hpp"
using namespace hudanchor;
struct Memory {
 std::map<uint32_t,uint32_t> words;
 bool operator()(uint32_t p,uint32_t& v){auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}
 void named(uint32_t node,const char* name){words[node]=0x9377d0;words[0x937824]=0x8358f0;words[node+12]=node+0x100;
  const unsigned n=unsigned(std::strlen(name))+1;
  for(unsigned i=0;i<n;i+=4){uint32_t word=0;std::memcpy(&word,name+i,n-i<4?n-i:4);words[node+0x100+i]=word;}}
};
static const float parent[5]={-400,-300,800,600,1};
static TreeLayout box(float x,float y,float w,float h){TreeLayout l;l.valid=true;l.signature=1;
 l.group.add(x,y);l.group.add(x+w,y);l.group.add(x+w,y+h);l.group.add(x,y+h);l.group.finish(true,true);return l;}
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
int main(){
 using hudcapture::Scene;
 assert(!hudcapture::isAlive(Scene::Unknown)&&!hudcapture::hasGameplayPlayer(Scene::Unknown));
 assert(!hudcapture::isAlive(Scene::Unspawned)&&!hudcapture::hasGameplayPlayer(Scene::Unspawned));
 assert(!hudcapture::isAlive(Scene::Dead)&&hudcapture::hasGameplayPlayer(Scene::Dead));
 assert(hudcapture::isAlive(Scene::AliveUnarmed)&&hudcapture::hasGameplayPlayer(Scene::AliveUnarmed));
 assert(hudcapture::isAlive(Scene::Armed)&&hudcapture::hasGameplayPlayer(Scene::Armed));
 scene_layout_cases::run();
 const char* roles[]={"GlobalHud","IngameHud","Chat","BottomRightAnimateHud","BottomRightStaticHud","BottomLeftStaticHud","BottomLeftAnimateHud"};
 Memory m;
 for(const char* role:roles){m.named(0x10000,role);assert(isNativeHudSplit(0x10000,0x400000,m));}
 for(const char* role:{"BottomRightStaticHudX","LeftHealth","GlobalHudMenu","SpawnMenu","Scoreboard","IngameChatInput"}){
  m.named(0x10000,role);assert(isNativeHudSplit(0x10000,0x400000,m));}
 m.named(0x10000,"IngameHud");m.words[0x10000]=0x935ec8;assert(!isNativeHudSplit(0x10000,0x400000,m));
 using Boundary=Runtime::ContainerBoundary;using Kind=Runtime::FrameKind;
 const auto left=box(-394,252,133,6),right=box(254,195,140,102);
 // GlobalHud and nested IngameHud are structural containers, not whole-tree
 // candidates. A Map branch cannot poison independent health/ammo siblings.
 Runtime r;r.width=1600;r.height=900;
 r.enter(1,100,{},parent,Boundary::CanonicalHud);
 r.enter(2,200,{},parent,Boundary::CanonicalHud);
 assert(r.top()->inGame&&!r.top()->blocked&&!r.top()->owner);
 TreeLayout map;map.evidence.reason=TopologyFailure::Map;
 r.enter(3,300,map,parent,Boundary::None,Kind::Map,1);near(r.top()->ownShift,400.f/3);r.leave(3,300,Kind::Map);
 r.enter(4,400,right,parent,Boundary::None);near(r.top()->ownShift,400.f/3);r.leave(4,400);
 r.leave(2,200);r.leave(1,100);assert(!r.depth&&!r.broken);
 // Independent native bottom domains start the same policy. Deliberately use
 // left geometry under a Right role via the legacy bool overload: no area
 // permission was supplied. Production named-role permissions are tested above.
 for(const char* role:roles){m.named(0x10000,role);
  r.enter(0x10000,100,{},parent,isNativeHudSplit(0x10000,0x400000,m));
  r.enter(5,500,left,parent,Boundary::None);near(r.top()->ownShift,-400.f/3);
  r.enter(6,600,{},parent,Boundary::CanonicalHud);assert(r.top()->owner&&!r.top()->ownShift);
  r.leave(6,600);r.leave(5,500);r.leave(0x10000,100);assert(!r.depth&&!r.broken);
 }
 // A nested canonical name must not cut through a true unknown/interactive
 // barrier. It also cannot revive disabled, invalid-parent or screen failures.
 for(auto reason:{TopologyFailure::Callback,TopologyFailure::UnknownDraw,TopologyFailure::Disabled,TopologyFailure::Parent,TopologyFailure::Screen}){
  Runtime denied;denied.width=1600;denied.height=900;
  denied.enter(1,100,{},parent,Boundary::CanonicalHud);
  TreeLayout bad;bad.evidence.reason=reason;
  denied.enter(2,200,bad,parent,Boundary::None);
  denied.enter(3,300,{},parent,Boundary::CanonicalHud);
  denied.enter(4,400,right,parent,Boundary::None);
  assert(denied.top()->blocked&&!denied.top()->owner&&!denied.top()->ownShift);
  denied.leave(4,400);denied.leave(3,300);denied.leave(2,200);denied.leave(1,100);
  if(reason!=TopologyFailure::Callback&&reason!=TopologyFailure::UnknownDraw){
   Runtime root;root.width=1600;root.height=900;
   root.enter(1,100,bad,parent,Boundary::CanonicalHud);root.enter(2,200,right,parent,Boundary::None);
   assert(root.top()->blocked&&!root.top()->ownShift);root.leave(2,200);root.leave(1,100);
  }
 }
 std::puts("PASS name-independent native Split domains, nested structural boundaries, independent Map/passive branches, geometry-only side, strong barrier inheritance and disabled roots");
}
