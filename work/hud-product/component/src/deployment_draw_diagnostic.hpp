#pragma once
#include <cmath>
#include <cstdint>

// Bounded, value-only deployment-screen draw observations. Nothing here changes
// draw or mouse behavior; sampled view state is not tied to a mouse event.
namespace huddeployment {
enum class InputBranch : uint32_t { Unknown=0, Default=1, Special6=2, SpecialOther=3 };
struct InputSnapshot { bool valid=false;uint32_t manager=0,view=0;InputBranch branch=InputBranch::Unknown; };
inline InputBranch classify(uint32_t view) noexcept {
 switch(view){case 6:return InputBranch::Special6;
 case 3:case 4:case 5:case 7:case 8:case 30:case 31:return InputBranch::SpecialOther;
 default:return InputBranch::Default;}
}
// BF2's default/special choice is made by MapManager vtable+1e0. Verify that
// current slot is the native getter of +250; never invoke a game callback.
template<class Read> InputSnapshot inputSnapshot(uint32_t exe,Read& read) noexcept {
 InputSnapshot out;uint32_t manager=0,vptr=0,getter=0,view=0,again=0;
 if(!exe||exe>UINT32_MAX-0x610893||!read(exe+0x610890,manager)||!manager||manager>UINT32_MAX-0x253||
    !read(manager,vptr)||vptr!=exe+0x526130||!read(vptr+0x1e0,getter)||getter!=exe+0x351a00||
    !read(manager+0x250,view)||!read(manager,again)||again!=vptr||
    !read(exe+0x610890,again)||again!=manager)return out;
 out.valid=true;out.manager=manager;out.view=view;out.branch=classify(view);return out;
}
inline bool stable(const InputSnapshot& a,const InputSnapshot& b) noexcept {
 return a.valid&&b.valid&&a.manager==b.manager&&a.view==b.view&&a.branch==b.branch;
}
struct Event {
 uint32_t route=0,kind=0,width=0,height=0,targetWidth=0,targetHeight=0;
 bool mapRelated=false,inputValid=false,translationSame=false;InputBranch branch=InputBranch::Unknown;
 float nativeX=0,selectedX=0;
};
inline bool valid(const Event& e) noexcept {
 return e.width&&e.height&&e.width==e.targetWidth&&e.height==e.targetHeight&&
  std::isfinite(e.nativeX)&&std::isfinite(e.selectedX)&&e.nativeX!=0.f&&
  std::isfinite(e.selectedX/e.nativeX);
}
struct Gate {
 enum {MaxEvents=8,MaxFailures=4,IntervalMs=500};
 struct Key {uint32_t route,kind,width,height;bool mapRelated,inputValid,translationSame;InputBranch branch;float ratio;};
 Key keys[MaxEvents]{};unsigned count=0,failures=0;uint32_t last=0;bool attempted=false;
 bool due(uint32_t now) noexcept {
  if(count>=MaxEvents||failures>=MaxFailures)return false;
  if(attempted&&uint32_t(now-last)<IntervalMs)return false;
  attempted=true;last=now;return true;
 }
 bool pending(const Event& e) const noexcept {
  if(count>=MaxEvents||!valid(e))return false;const float ratio=e.selectedX/e.nativeX;
  for(unsigned i=0;i<count;++i){const auto& k=keys[i];if(k.route==e.route&&k.kind==e.kind&&k.width==e.width&&k.height==e.height&&
    k.mapRelated==e.mapRelated&&k.inputValid==e.inputValid&&k.translationSame==e.translationSame&&k.branch==e.branch&&k.ratio==ratio)return false;}
  return true;
 }
 void recorded(const Event& e) noexcept {if(pending(e))keys[count++]={e.route,e.kind,e.width,e.height,e.mapRelated,e.inputValid,e.translationSame,e.branch,e.selectedX/e.nativeX};}
 void failed() noexcept {if(failures<MaxFailures)++failures;}
};
}
