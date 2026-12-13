#include "../src/capture_scene.hpp"
#include "../src/capture_declaration.hpp"
#include "../src/layout_sample_bucket.hpp"
#include <cassert>
#include <cstdio>
int main(){using namespace hudcapture;Window w;unsigned consumed=0;
 for(unsigned t=0;t<90000;t+=100){w.observe(Scene::Unspawned,t);if(w.open(t))++consumed;}
 assert(!w.armed&&!consumed);w.observe(Scene::Dead,90001);assert(!w.open(90001));
 w.observe(Scene::AliveUnarmed,90002);assert(!w.open(90002));
 w.observe(Scene::Armed,90003);assert(w.open(90003)&&w.started==90003);
 for(unsigned b=0;b<4;++b){assert(w.open(90004+b));++consumed;}assert(consumed==4);
 w.observe(Scene::Dead,90010);assert(!w.open(90010));
 w.observe(Scene::Unknown,90011);assert(!w.open(90011));
 w.observe(Scene::Armed,90012);assert(w.open(90012));assert(!w.open(120003));
 Declaration d;d.valid=true;d.stride=44;d.count=1;d.elements[0]={0,12,3,0,10,0};
 uint32_t words[11]{},out[4]{};float color[4]={.25f,.5f,.75f,.01f};std::memcpy(words+3,color,16);
 assert(d.color(words,out)&&!std::memcmp(out,words+3,16));
 d.elements[0].offset=20;float moved[4]={1,0,0,.49f};std::memcpy(words+5,moved,16);
 assert(d.color(words,out)&&!std::memcmp(out,words+5,16));
 d.elements[0]={0,12,4,0,10,0};words[3]=0xff804020;assert(d.color(words,out));
 float decoded[4];std::memcpy(decoded,out,16);assert(decoded[0]==128.f/255&&decoded[3]==1);
 d.elements[0].type=17;assert(!d.color(words,out));d.elements[0]={0,40,3,0,10,0};assert(!d.color(words,out));
 d.elements[0]={1,12,3,0,10,0};assert(!d.color(words,out));d.valid=false;assert(!d.color(words,out));
 std::puts("PASS unspawned/dead/unarmed consume zero; armed preserves four opportunities; death stops; same-record FLOAT4 relocated COLOR and packed ARGB; invalid declarations rejected");
}
