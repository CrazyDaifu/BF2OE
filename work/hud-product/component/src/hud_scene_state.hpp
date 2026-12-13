#pragma once
#include <cstdint>
namespace hudanchor {
enum class HudScene { Unknown, Passive, Deployment };
struct HudSceneState {
 HudScene scene=HudScene::Unknown;
 uint32_t items=0;
};
enum class HudDrawPermission { Native, Gameplay, PassiveOverlay, CoverOverlay, MixedPassiveOverlay };
inline HudDrawPermission drawPermission(HudScene scene,bool passiveBatch,bool coverBatch,bool mixedCorner=false)noexcept {
 if(scene==HudScene::Passive)return HudDrawPermission::Gameplay;
 if(scene==HudScene::Deployment){
  if(passiveBatch)return HudDrawPermission::PassiveOverlay;
  if(coverBatch)return HudDrawPermission::CoverOverlay;
  if(mixedCorner)return HudDrawPermission::MixedPassiveOverlay;
 }
 return HudDrawPermission::Native;
}
// Stock B420 registers SpawnShow against HudItems+1D2 at 46A2B0..46A2CB.
// MapManager+104 is only a proxy; its getter also uses this actual global owner.
// Read only the authenticated current instance. No retained pointer or guessed
// Map flag is used as a substitute for the native deployment state.
template<class Read> HudSceneState readHudSceneState(uint32_t exe,Read& read)noexcept {
 uint32_t items=0,v=0,method=0,state=0,again=0;
 if(!exe||exe>UINT32_MAX-0x58734fu||
    !read(exe+0x58734cu,items)||!items||items>UINT32_MAX-0x1d3u||
    !read(items,v)||v!=exe+0x49e968u)return {};
 const uint32_t offsets[]={0x10u,0x14u,0x18u};
 const uint32_t methods[]={0x66240u,0x682e0u,0x681a0u};
 for(unsigned i=0;i<3;++i)if(!read(v+offsets[i],method)||method!=exe+methods[i])return {};
 if(!read(items+0x1d0u,state)||!read(exe+0x58734cu,again)||again!=items)return {};
 const unsigned shown=(state>>16)&255u;
 return shown<=1?HudSceneState{shown?HudScene::Deployment:HudScene::Passive,items}:HudSceneState{};
}
template<class Read> HudScene readHudScene(uint32_t exe,Read& read)noexcept {
 return readHudSceneState(exe,read).scene;
}
}
