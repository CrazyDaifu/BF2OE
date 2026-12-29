#include "../src/leaf_layout.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <limits>
#include <map>
#include <vector>
#include <algorithm>
#ifdef HUD_LAYOUT_R27_ORACLE_HEADER
#include HUD_LAYOUT_R27_ORACLE_HEADER
#endif

using namespace hudanchor;
static const float parent[5]={-400,-300,800,600,1};
struct Memory {
 static constexpr uint32_t exe=0x400000,root=0x10000,split=exe+0x5377d0,
  transform=exe+0x535ec8,text=exe+0x5360c0,show=exe+0x5386c8,occupied=exe+0x5369e8;
 std::map<uint32_t,uint32_t> words;std::vector<uint32_t> reads;
 Memory(){words[split+0x54]=exe+0x4358f0;words[transform+0x54]=exe+0x42d340;
  words[transform+0x68]=exe+0xd2ab0;words[text+0x54]=words[occupied+0x54]=exe+0x42bc60;
  words[text+0x68]=exe+0x3d39b0;words[occupied+0x68]=exe+0x3c8d10;words[show+0x54]=exe+0x435df0;}
 bool operator()(uint32_t p,uint32_t& v){reads.push_back(p);auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}
 void real(uint32_t p,float v){std::memcpy(&words[p],&v,4);}
 void node(uint32_t p,uint32_t v,uint32_t next=0){words[p]=v;words[p+4]=next;}
 void branch(uint32_t p,uint32_t child,uint32_t next=0){node(p,split,next);words[p+8]=child;}
 void box(uint32_t p,uint32_t child,float x,float y,float w,float h,uint32_t next=0){
  node(p,transform,next);words[p+8]=child;real(p+12,x);real(p+16,y);real(p+20,w);real(p+24,h);}
};
static unsigned cases=0;
static void transformCoordinates(){
 Memory m;
 const auto node=Memory::root;
 m.box(node,0,24,-0.f,128,32);
 hudnative::Rect local{};
 uint32_t words[4]{};
 assert(hudnative::readTransformRect(node,m,local,words));
 assert((m.reads==std::vector<uint32_t>{node+12,node+16,node+20,node+24}));
 assert(local.x==24.f&&local.y==0.f&&words[1]==0x80000000u);
 assert(local.w==128.f&&local.h==32.f);
 float child[5];std::memcpy(child,parent,sizeof child);
 const uint32_t metadata=0x7fc01234u;
 std::memcpy(child+4,&metadata,4);
 hudnative::composeTransform(child,local);
 assert(child[0]==-376.f&&child[1]==-300.f&&child[2]==128.f&&child[3]==32.f);
 assert(std::memcmp(child+4,&metadata,4)==0&&parent[0]==-400.f&&parent[2]==800.f);
 ++cases;
 m.reads.clear();m.words[node+16]=0x7fc01234u;
 assert(!hudnative::readTransformRect(node,m,local,words));
 assert((m.reads==std::vector<uint32_t>{node+12,node+16}));
 m.reads.clear();
 assert(!hudnative::readTransformRect(UINT32_MAX-0x1a,m,local,words)&&m.reads.empty());
 ++cases;
}
__declspec(noinline) static void dirtyStack(unsigned seed){
 volatile unsigned char bytes[32768];for(unsigned i=0;i<sizeof bytes;++i)bytes[i]=static_cast<unsigned char>(seed+i*37u);
 (void)bytes[seed%(sizeof bytes)];
}
static void sameGroup(const Group& a,const Group& b){
 assert(a.bounds.left==b.bounds.left&&a.bounds.top==b.bounds.top&&a.bounds.right==b.bounds.right&&a.bounds.bottom==b.bounds.bottom);
 assert(a.vertices==b.vertices&&a.closed==b.closed&&a.fault==b.fault&&a.mappingEquivalent==b.mappingEquivalent);
}
static void same(const TreeLayout& a,const TreeLayout& b){
 sameGroup(a.group,b.group);sameGroup(a.left,b.left);sameGroup(a.right,b.right);
 assert(a.signature==b.signature&&a.leaves==b.leaves&&a.flowLeaves==b.flowLeaves&&a.barLeaves==b.barLeaves&&a.flowSide==b.flowSide);
 assert(a.valid==b.valid&&a.fullCanvas==b.fullCanvas&&a.weaponGui==b.weaponGui);
 const auto& x=a.evidence;const auto& y=b.evidence;
 assert(x.reason==y.reason&&x.node==y.node&&x.vptr==y.vptr&&x.draw==y.draw&&x.visited==y.visited);
 assert(x.communication.reason==y.communication.reason&&x.communication.address==y.communication.address&&
  x.communication.observed==y.communication.observed&&x.communication.expected==y.communication.expected&&x.communication.readable==y.communication.readable);
}
template<class M> static TreeLayout check(M memory,uint32_t root,const float* p=parent,uint32_t selector=0,unsigned limit=1024,bool domains=false){
 dirtyStack(cases*71+0xa5);LayoutVisitBudget actualBudget;actualBudget.limit=limit;
 const auto actual=inspectLayout(root,M::exe,p,memory,&actualBudget,domains,selector);
#ifdef HUD_LAYOUT_R27_ORACLE_HEADER
 M baseline=memory;
 // Reset any trace accumulated by the first run; compare the entire exact
 // read sequence as well as results, including all rejected-input paths.
 const auto trace=memory.reads;baseline.reads.clear();LayoutVisitBudget expectedBudget;expectedBudget.limit=limit;
 dirtyStack(cases*13+0x5a);const auto expected=inspectLayoutR27Oracle(root,M::exe,p,baseline,&expectedBudget,domains,selector);
 same(actual,expected);assert(trace==baseline.reads);
 assert(actualBudget.count==expectedBudget.count&&actualBudget.failure==expectedBudget.failure);
 for(unsigned i=0;i<actualBudget.count;++i)assert(actualBudget.seen[i]==expectedBudget.seen[i]);
#else
 same(actual,actual);
#endif
 ++cases;return actual;
}
static void boundaries(){
 Memory empty;empty.branch(Memory::root,0);assert(check(empty,Memory::root).valid);
 for(uint32_t root:{0u,0xfffffff0u})assert(!check(empty,root).valid);
 assert(!check(empty,Memory::root,nullptr).valid);
 float bad[5]={0,0,-1,1,1};assert(!check(empty,Memory::root,bad).valid);
 bad[2]=std::numeric_limits<float>::quiet_NaN();assert(!check(empty,Memory::root,bad).valid);
 Memory broken;broken.branch(Memory::root,0);broken.words.erase(Memory::root+8);assert(!check(broken,Memory::root).valid);
 // A root Split plus 255 sibling leaves is exactly the admitted visit bound.
 for(unsigned leaves:{0u,1u,254u,255u,256u}){
  Memory wide;wide.branch(Memory::root,leaves?0x20000:0);
  for(unsigned i=0;i<leaves;++i)wide.node(0x20000+0x100*i,Memory::text,i+1<leaves?0x20100+0x100*i:0);
  const auto r=check(wide,Memory::root);assert(r.valid==(leaves<=255));
  if(r.valid)assert(r.leaves==leaves);else assert(r.evidence.reason==TopologyFailure::Limit);
 }
 // No external visit budget: exercise the local cycle check with a
 // back edge to every earlier node, including the end of the live range.
 for(unsigned size:{31u,32u,33u,64u,128u,254u}){
  Memory m;m.branch(m.root,0x20000);
  for(unsigned i=0;i<size;++i)m.node(0x20000+256*i,m.text,i+1<size?0x20100+256*i:0);
  auto layout=inspectLayout(m.root,m.exe,parent,m);
  assert(layout.valid&&layout.leaves==size);++cases;
  for(unsigned i=0;i<size;++i){
   m.words[0x20004+256*(size-1)]=0x20000+256*i;
   layout=inspectLayout(m.root,m.exe,parent,m);
   assert(layout.evidence.reason==TopologyFailure::Cycle&&layout.evidence.visited==size+1);++cases;
  }
 }
 // Deep child chains, a self-cycle and a sibling cycle keep their exact gates.
 for(unsigned depth:{1u,31u,32u,33u}){
  Memory deep;for(unsigned i=0;i<depth;++i)deep.branch(Memory::root+0x100*i,i+1<depth?Memory::root+0x100*(i+1):0);
  assert(check(deep,Memory::root).valid==(depth<=32));
 }
 Memory cycle;cycle.branch(Memory::root,Memory::root);assert(check(cycle,Memory::root).evidence.reason==TopologyFailure::Cycle);
 cycle.branch(Memory::root,0x20000);cycle.node(0x20000,Memory::text,0x20000);
 assert(check(cycle,Memory::root).evidence.reason==TopologyFailure::Cycle);
 for(unsigned limit:{0u,1u,2u})check(cycle,Memory::root,parent,0,limit);
 // Both child and sibling are pushed; siblings retain the old parent index.
 Memory forks;forks.branch(Memory::root,0x20000);
 forks.box(0x20000,0x21000,25,50,20,30,0x30000);forks.node(0x21000,Memory::text);
 forks.box(0x30000,0x31000,650,60,30,40);forks.node(0x31000,Memory::text);
 const auto r=check(forks,Memory::root);assert(r.valid&&r.leaves==2&&r.left.vertices==4&&r.right.vertices==4);
}
struct WeaponMemory:Memory {
 static constexpr uint32_t manager=0x80000,model=0x90000,predicate=0xa0000,
  variable=0xb0000,literal=0xc0000,show=0x11000,box=0x12000;
 WeaponMemory(){
  words[exe+0x610890]=manager;words[manager]=exe+0x526130;words[manager+0x130]=model;
  words[model]=exe+0x531c18;words[exe+0x531c18+4]=exe+0x389480;words[model+0xa0]=53;
  words[predicate]=exe+0x5328c0;words[exe+0x5328c0+0x5c]=exe+0x42e6b0;
  words[predicate+8]=variable;words[predicate+12]=literal;words[variable]=exe+0x54b050;
  words[exe+0x54b050+0x5c]=exe+0x42dac0;words[variable+8]=model+0xa0;
  words[literal]=exe+0x54afc8;words[exe+0x54afc8+0x5c]=exe+0x42d9c0;words[literal+8]=53;
  words[exe+0x535128+0x54]=exe+0x42bc60;words[exe+0x535128+0x68]=exe+0x3acab0;
  branch(root,show);node(show,Memory::show,box);words[show+8]=predicate;real(show+0x14,1);
  Memory::box(box,box+0x100,0,0,800,600);node(box+0x100,exe+0x535128);words[box+0x10c]=0;
 }
};
// Reuse must never skip or repeat a live read, including a failing read.
static void leafReuse(){
 static LeafLayouts cache;
 constexpr uint32_t root=Memory::root,leaf=0x20000,picture=Memory::exe+0x535128;
 Memory seed;
 seed.box(root,leaf,120,40,32,24);
 seed.node(leaf,picture);
 seed.words[picture+0x54]=Memory::exe+0x42bc60;
 seed.words[picture+0x68]=Memory::exe+0x3acab0;
 seed.words[leaf+12]=0;
 auto compare=[&](Memory live,const float* bounds=parent,float width=1920){
  Memory reference=live,isolated;
  hudtextedge::Evidence edge{};
  const auto expected=inspectLayout(root,Memory::exe,bounds,reference,nullptr,false,0,nullptr,nullptr,width,1080);
  const auto actual=cache.inspect(root,Memory::exe,bounds,live,0,&edge,width,1080,nullptr,nullptr,isolated,false);
  same(actual,expected);
  assert(actual.pictureLeaves==expected.pictureLeaves&&actual.rootCornerSide==expected.rootCornerSide&&
         actual.textEdgeSide==expected.textEdgeSide&&actual.widePictureGuardSide==expected.widePictureGuardSide);
  assert(live.reads==reference.reads);++cases;
  return live.reads;
 };
 auto prime=[&](){cache.clear();return compare(seed);};
 const auto trace=prime();assert(trace.size()==14);compare(seed);
 for(auto address:trace){
  auto missing=seed;missing.words.erase(address);prime();compare(missing);
  auto changed=seed;changed.words[address]^=1;prime();compare(changed);
 }
 float shifted[5]={-200,-300,800,600,1};
 prime();compare(seed,shifted);prime();compare(seed,parent,2560);
 auto m=seed;m.words[leaf+4]=root;prime();compare(m);
 m=seed;m.node(leaf,Memory::text);prime();compare(m);cache.clear();compare(m);compare(m);
 m=seed;m.node(leaf,Memory::show,0x30000);m.node(0x30000,Memory::text);
 m.real(leaf+0x14,0);prime();compare(m);
 m.real(leaf+0x14,1);compare(m);
 m=seed;m.node(leaf,Memory::exe+0x538c88);m.words[m.words[leaf]+0x54]=Memory::exe+0x42bc60;
 m.words[m.words[leaf]+0x68]=Memory::exe+0x3d0d20;prime();compare(m);
 for(unsigned i=0;i<130;++i){m=seed;m.real(root+12,float(i));compare(m);}
}


static void dynamicInputs(){
 for(unsigned repeat=0;repeat<16;++repeat){WeaponMemory w;
  for(float alpha:{1.f,0.f,.001f,-.1f}){
   w.reads.clear();w.real(w.show+0x14,alpha);const auto r=check(w,w.root,parent,w.model+0xa0);
   assert(r.valid&&r.weaponGui==(alpha>0)&&r.leaves==(alpha>0?1u:0u));
  }
  w.reads.clear();w.real(w.show+0x14,1);w.words[w.variable+8]=w.model+0xa4;
  assert(!check(w,w.root,parent,w.model+0xa0).weaponGui);
  Memory o;o.branch(o.root,0x20000);o.node(0x20000,o.occupied);o.words[0x20008]=1;
  o.words[0x2001c]=0x30000;o.words[0x20020]=0x30004;o.real(0x20024,16);o.real(0x20028,19);
  for(uint32_t x:{0u,500u,0xfffffff0u}){o.words[0x30000]=x;o.words[0x30004]=10;
   const auto r=check(o,o.root);assert(r.valid&&r.leaves==1);int32_t sx=0;std::memcpy(&sx,&x,4);assert(r.group.bounds.left==-400+float(sx));}
  o.words[0x20008]=0;assert(!check(o,o.root).leaves);o.words[0x20008]=1;o.words.erase(0x30004);assert(!check(o,o.root).valid);
 }
}
#ifdef HUD_LAYOUT_R27_ORACLE_HEADER
struct FastMemory {
 static constexpr uint32_t exe=Memory::exe;
 volatile uint32_t width=20;
 bool operator()(uint32_t p,uint32_t& v){
  switch(p){case 0x10000:v=exe+0x535ec8;return true;case 0x10004:v=0;return true;case 0x10008:v=0x11000;return true;
   case 0x1000c:v=0;return true;case 0x10010:v=0;return true;case 0x10014:{float f=float(width);std::memcpy(&v,&f,4);return true;}
   case 0x10018:v=0x41a00000;return true;case 0x11000:v=exe+0x5360c0;return true;case 0x11004:v=0;return true;
   case exe+0x535ec8+0x54:v=exe+0x42d340;return true;case exe+0x535ec8+0x68:v=exe+0xd2ab0;return true;
   case exe+0x5360c0+0x54:v=exe+0x42bc60;return true;case exe+0x5360c0+0x68:v=exe+0x3d39b0;return true;default:return false;}
 }
};
__declspec(noinline) static TreeLayout oldLayout(FastMemory& m){return inspectLayoutR27Oracle(0x10000,m.exe,parent,m);}
__declspec(noinline) static TreeLayout newLayout(FastMemory& m){return inspectLayout(0x10000,m.exe,parent,m);}
static void benchmark(){
 FastMemory m;volatile uint64_t sink=0;std::vector<double> oldTimes,newTimes;
 for(unsigned round=0;round<10;++round)for(unsigned order=0;order<2;++order){const bool old=(order==(round&1));
  const auto start=std::chrono::steady_clock::now();
  for(unsigned i=0;i<100000;++i){const auto r=old?oldLayout(m):newLayout(m);sink=sink+r.signature+r.leaves;}
  const double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/100000;
  (old?oldTimes:newTimes).push_back(ns);
 }
 std::sort(oldTimes.begin(),oldTimes.end());std::sort(newTimes.begin(),newTimes.end());
 std::printf("FIXTURE two-node layout only: R27 %.1f ns/call, scratch %.1f ns/call, ratio %.3f; sink=%llu; no game/FPS measurement\n",oldTimes[5],newTimes[5],newTimes[5]/oldTimes[5],static_cast<unsigned long long>(sink));
}
#endif
int main(int argc,char**){transformCoordinates();boundaries();dynamicInputs();leafReuse();
 std::printf("PASS layout scratch: %u cases, dirty stack, bounds/cycles/faults and dynamic Show/weapon/Occupied inputs",cases);
#ifdef HUD_LAYOUT_R27_ORACLE_HEADER
 std::puts("; exact R27 oracle results and read traces");if(argc>1)benchmark();
#else
 (void)argc;std::puts("");
#endif
}
