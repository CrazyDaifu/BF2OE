#include "../src/diagnostic_core.hpp"
#include "../src/batch_observation.hpp"
#include "../src/map_companion.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include <chrono>
#ifdef HUD_CORE_BASELINE
#define hud legacy_hud
#include HUD_CORE_BASELINE
#undef hud
namespace legacy_batch {using Identity=hud_batch::Identity;}
#define hud_batch legacy_batch
#include HUD_BATCH_BASELINE
#undef hud_batch
namespace legacy_anchor {using namespace hudanchor;}
#define hudanchor legacy_anchor
#include HUD_MAP_BASELINE
#undef hudanchor
#endif

struct Memory {
 std::map<uint32_t,uint32_t> words;uint64_t reads=0;
 bool operator()(uint32_t address,uint32_t& value){++reads;const auto it=words.find(address);if(it==words.end())return false;value=it->second;return true;}
};
static constexpr uint32_t Exe=0x400000,Manager=0x10000,Controller=0x11000,Node=0x20000,Picture=0x40000;
static Memory ordinary(unsigned depth){
 Memory m;m.words={{Exe+0x610890,Manager},{Manager,Exe+0x526130},{Manager+0x12c,Controller},{Controller,Exe+0x534078}};
 for(unsigned i=0;i<depth;++i){const auto n=Node+0x100*i,p=Picture+0x100*i;
  m.words[n]=Exe+0x535ec8;m.words[n+0x34]=0;m.words[n+0x38]=Controller+0x10c;m.words[n+8]=p;
  m.words[p]=Exe+0x535128;m.words[p+4]=0;m.words[p+0x3c]=0;
 }return m;
}
template<class Core> static void frames(Core& core,unsigned depth){core.depth=depth;core.thread=7;for(unsigned i=0;i<depth;++i)core.frames[i].node=Node+0x100*i;}
#ifdef HUD_CORE_BASELINE
static void assertIdentity(const hud_batch::Identity& a,const hud_batch::Identity& b){
 assert(a.producerToken==b.producerToken&&a.manager==b.manager&&a.controller==b.controller&&a.fieldIndex==b.fieldIndex&&
  a.scopeSerial==b.scopeSerial&&a.renderer==b.renderer&&a.device==b.device&&a.cameraToken==b.cameraToken&&
  a.canvasWidthBits==b.canvasWidthBits&&a.canvasHeightBits==b.canvasHeightBits&&a.mode==b.mode&&a.axis==b.axis);
}
#endif
static unsigned cases=0;
static void wordFloat(Memory& m,uint32_t address,float value){std::memcpy(&m.words[address],&value,4);}
static void drawCases(){
 for(unsigned depth:{0u,1u,2u,8u,32u,64u})for(unsigned failure=0;failure<14;++failure){
  auto m=ordinary(depth);hud::Core core;frames(core,depth);
  if(failure==1)m.words.erase(Exe+0x610890);
  if(failure==2)m.words[Exe+0x610890]=0;
  if(failure==3)m.words[Manager]=123;
  if(failure==4)m.words.erase(Manager+0x12c);
  if(failure==5)m.words[Controller]=123;
  if(failure==6)m.words[Node]=123;
  if(failure==7)m.words[Node+0x38]=123;
  if(failure==8)m.words[Node+0x34]=Controller+0x10c;
  if(failure==9)m.words[Picture+4]=Picture;
  if(failure==10)m.words.erase(Node+8);
  if(failure==11)core.invalid=true;
  if(failure==12)core.stopped=true;
  if(failure==13)core.thread=8;
#ifdef HUD_CORE_BASELINE
  auto oldMemory=m;legacy_hud::Core old;frames(old,depth);old.invalid=core.invalid;old.stopped=core.stopped;old.thread=core.thread;
  old.draw(oldMemory,7,Exe,0x10000000,0x1008d19a);
#endif
  core.draw(m,7,Exe,0x10000000,0x1008d19a);
  const unsigned expectedTopology=failure==0?depth:(failure>=6&&failure<=10&&depth?depth-1:0);
  assert(core.stats.draws==1&&core.stats.ordinary==1&&core.stats.topology==expectedTopology);
  assert(core.stats.failures[hud::BatchUnproven]==1);
  assert(core.stats.failures[hud::CanvasUnknown]==unsigned(depth&&failure<11));
#ifdef HUD_CORE_BASELINE
  static_assert(sizeof(core.stats)==sizeof(old.stats),"diagnostic statistics unchanged");
  assert(!std::memcmp(&core.stats,&old.stats,sizeof(core.stats)));
  assert(core.depth==old.depth&&core.invalid==old.invalid&&core.stopped==old.stopped&&core.thread==old.thread);
  if(depth&&!failure)assert(oldMemory.reads-m.reads==4*(depth-1));
#endif
  ++cases;
 }
 for(unsigned mode=0;mode<10;++mode){Memory m;m.words[Node]=Exe+0x530188;m.words[Exe+0x530188+0x54]=Exe+0x42d340;
  m.words[Exe+0x530188+0x68]=Exe+0x384a80;m.words[Node+0x690]=0;
  for(unsigned off:{0x780u,0x788u})wordFloat(m,Node+off,mode==1?230.f:-390.f);
  for(unsigned off:{0x784u,0x78cu})wordFloat(m,Node+off,170.f);
  for(unsigned off:{0x778u,0x798u})wordFloat(m,Node+off,160.f);
  for(unsigned off:{0x77cu,0x79cu})wordFloat(m,Node+off,120.f);
  if(mode==2)m.words[Node+0x690]=1;
  if(mode==3)m.words[Node+0x788]^=1;
  if(mode==4)m.words.erase(Node+0x780);
  if(mode==5)m.words[Exe+0x530188+0x68]=123;
  if(mode==6)m.words[Exe+0x530188+0x54]=123;
  if(mode==7)wordFloat(m,Node+0x780,0.f),wordFloat(m,Node+0x788,0.f);
  if(mode==8)wordFloat(m,Node+0x780,-390.f),wordFloat(m,Node+0x788,-390.f),wordFloat(m,Node+0x778,800.f),wordFloat(m,Node+0x798,800.f);
  if(mode==9)m.words[Node]=123;
#ifdef HUD_CORE_BASELINE
  auto oldMemory=m;const auto old=legacy_anchor::readMiniMapLayout(Node,Exe,oldMemory);
#endif
  const auto header=hud_batch::readScopeHeader(m,Node);const auto mini=hudanchor::readMiniMapLayoutFromHeader(Node,Exe,header.vptr,m);
#ifdef HUD_CORE_BASELINE
  assert(mini.node==old.node&&mini.mask==old.mask&&mini.side==old.side&&!std::memcmp(mini.rect,old.rect,16));
#endif
  if(mode<2)assert(mini.mask==12&&mini.side==(mode==1?1:-1));++cases;
 }
 // The next callback must resolve ownership again, including an owner error.
 auto m=ordinary(4);hud::Core core;frames(core,4);core.draw(m,7,Exe,0x10000000,0x1008d19a);
 const auto matched=core.stats.topology;m.words[Manager]=123;core.draw(m,7,Exe,0x10000000,0x1008d19a);
 assert(core.stats.topology==matched&&core.stats.failures[hud::ManagerClass]==4);
 m.words[Manager]=Exe+0x526130;core.draw(m,7,Exe,0x10000000,0x1008d19a);assert(core.stats.topology==matched+4);++cases;
}
static void appendCases(){
 for(unsigned fault=0;fault<19;++fault){auto m=ordinary(1);hud_batch::Identity id;id.controller=Controller;
  if(fault==1)m.words[Node]=Exe+0x530188;
  if(fault==2)m.words[Node]=123;
  if(fault==3)m.words.erase(Node);
  if(fault==4)m.words.erase(Node+0x34);
  if(fault==5)m.words.erase(Node+0x38);
  if(fault==6)m.words[Node+0x38]=123;
  if(fault==7)m.words[Node+0x34]=Controller+0x10c;
  if(fault==8)m.words[Node+8]=0;
  if(fault==9)m.words[Picture]=123;
  if(fault==10)m.words[Picture+4]=Picture;
  if(fault==11)m.words[Picture+0x3c]=1;
  if(fault==12)m.words.erase(Picture+4);
  if(fault==13)m.words[Node+0x34]=Controller+0x10c,m.words[Node+0x38]=0;
  if(fault==14)m.words[Node+0x34]=Controller+0x114,m.words[Node+0x38]=0;
  m.words[Exe+0x530188+0x54]=fault==15?123:Exe+0x42d340;
  m.words[Exe+0x530188+0x68]=Exe+0x384a80;
  const uint64_t serial=fault==16?0:17;const bool healthy=fault!=17;
  const uint32_t node=fault==18?UINT32_MAX-2:Node;
#ifdef HUD_CORE_BASELINE
  auto oldMemory=m;auto oldId=id;
  const bool oldGui=legacy_batch::observedGuiScope(oldMemory,Exe,node,serial,healthy);
  const bool oldProducer=legacy_batch::producer(oldMemory,oldMemory,Exe,node,serial,oldId);
  const auto oldMap=legacy_anchor::readMiniMapLayout(node,Exe,oldMemory);
#endif
  const auto header=hud_batch::readScopeHeader(m,node);
  const bool gui=hud_batch::observedGuiScopeFromHeader(m,Exe,header,serial,healthy);
  const bool producer=hud_batch::producerFromHeader(m,m,Exe,header,serial,id);
  const auto mini=header.readable?hudanchor::readMiniMapLayoutFromHeader(node,Exe,header.vptr,m):hudanchor::MiniMapLayout{};
  assert(gui==(fault!=2&&fault!=3&&fault!=16&&fault!=17&&fault!=18));
  assert(producer==(fault==0||fault==14||fault==15||fault==17));
  assert(mini.mask==(fault==1?4u:0u));
#ifdef HUD_CORE_BASELINE
  assert(gui==oldGui&&producer==oldProducer);assertIdentity(id,oldId);
  assert(mini.node==oldMap.node&&mini.mask==oldMap.mask&&mini.side==oldMap.side&&!std::memcmp(mini.rect,oldMap.rect,16));
#else
  if(!fault)assert(gui&&producer&&id.producerToken==Picture&&id.scopeSerial==17&&!mini.node);
#endif
  ++cases;
 }
 // A local fact may be shared in one append, not reused by the next append.
 auto m=ordinary(1);auto first=hud_batch::readScopeHeader(m,Node);assert(hud_batch::observedGuiScopeFromHeader(m,Exe,first,1,true));
 m.words[Node]=123;auto second=hud_batch::readScopeHeader(m,Node);assert(!hud_batch::observedGuiScopeFromHeader(m,Exe,second,1,true));++cases;
}
#ifdef HUD_CORE_BASELINE
static void benchmark(){
 constexpr unsigned rounds=15000;volatile uint64_t sink=0;
 for(unsigned depth:{1u,8u,32u,64u}){auto a=ordinary(depth),b=a;hud::Core current;legacy_hud::Core old;frames(current,depth);frames(old,depth);
  const auto start=std::chrono::steady_clock::now();for(unsigned i=0;i<rounds;++i)old.draw(a,7,Exe,0x10000000,0x1008d19a);
  const auto middle=std::chrono::steady_clock::now();for(unsigned i=0;i<rounds;++i)current.draw(b,7,Exe,0x10000000,0x1008d19a);
  const auto end=std::chrono::steady_clock::now();sink+=current.stats.topology+old.stats.topology;
  const double oldNs=double(std::chrono::duration_cast<std::chrono::nanoseconds>(middle-start).count())/rounds;
  const double newNs=double(std::chrono::duration_cast<std::chrono::nanoseconds>(end-middle).count())/rounds;
  std::printf("owned-map-read fixture depth=%u reads/draw=%llu->%llu ns/draw=%.1f->%.1f ratio=%.3f\n",depth,
   static_cast<unsigned long long>(a.reads/rounds),static_cast<unsigned long long>(b.reads/rounds),oldNs,newNs,newNs/oldNs);
 }
 assert(sink);
}
#endif
int main(int argc,char** argv){drawCases();appendCases();std::printf("HUD same-observation facts: %u cases PASS\n",cases);
#ifdef HUD_CORE_BASELINE
 if(argc>1&&!std::strcmp(argv[1],"--benchmark"))benchmark();
#else
 (void)argc;(void)argv;
#endif
}
