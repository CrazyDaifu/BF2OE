#pragma once
#include <cstdint>
namespace hudcapture {
enum class Scene:uint32_t { Unknown, Unspawned, Dead, AliveUnarmed, Armed };
inline bool isAlive(Scene scene)noexcept {return scene==Scene::AliveUnarmed||scene==Scene::Armed;}
inline bool hasGameplayPlayer(Scene scene)noexcept {return scene==Scene::Dead||isAlive(scene);}
struct Window {
 bool armed=false;uint32_t started=0;Scene scene=Scene::Unknown;
 void observe(Scene s,uint32_t now)noexcept {scene=s;if(!armed&&s==Scene::Armed){armed=true;started=now;}}
 bool open(uint32_t now)const noexcept{return armed&&scene==Scene::Armed&&uint32_t(now-started)<30000;}
};
}
