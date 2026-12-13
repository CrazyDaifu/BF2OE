#include "../src/weapon_gui_role.hpp"
#include "../src/deployment_background.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>
using namespace hudanchor;
struct Memory {
 uint32_t exe,manager=0x10000,model=0x20000,predicate=0x30000,variable=0x40000,literal=0x50000;
 std::map<uint32_t,uint32_t> words;std::vector<uint32_t> observed;
 uint32_t changeAddress=0,changeValue=0;unsigned changeHit=0,hits=0;
 explicit Memory(uint32_t image=0x400000):exe(image){
  words[exe+0x610890]=manager;words[manager]=exe+0x526130;words[manager+0x130]=model;
  words[model]=exe+0x531c18;words[exe+0x531c18+4]=exe+0x389480;words[model+0xa0]=30211;
  words[predicate]=exe+0x5328c0;words[exe+0x5328c0+0x5c]=exe+0x42e6b0;
  words[predicate+8]=variable;words[predicate+12]=literal;
  words[variable]=exe+0x54b050;words[exe+0x54b050+0x5c]=exe+0x42dac0;words[variable+8]=model+0xa0;
  words[literal]=exe+0x54afc8;words[exe+0x54afc8+0x5c]=exe+0x42d9c0;words[literal+8]=30211;
 }
 static uint32_t orNode(unsigned i){return 0x60000u+0x100u*i;}
 void orChain(unsigned count,const uint32_t* indices=nullptr){
  words[exe+0x532938+0x5c]=exe+0x42e7f0;
  for(unsigned i=0;i<count;++i){
   const uint32_t node=orNode(i),equal=node+0x20,v=node+0x40,constant=node+0x60;
   words[equal]=exe+0x5328c0;words[equal+8]=v;words[equal+12]=constant;
   words[v]=exe+0x54b050;words[v+8]=model+0xa0;
   words[constant]=exe+0x54afc8;words[constant+8]=indices?indices[i]:i;
   if(i){words[node]=exe+0x532938;words[node+8]=equal;words[node+12]=predicate;predicate=node;}
   else predicate=equal;
  }
 }
 bool operator()(uint32_t address,uint32_t& value)noexcept {
  observed.push_back(address);auto it=words.find(address);if(it==words.end())return false;value=it->second;
  if(address==changeAddress&&++hits==changeHit)value=changeValue;return true;
 }
 uint32_t selector(bool* fault=nullptr){return readWeaponGuiSelector(exe,*this,fault);}
 bool role(bool* fault=nullptr){return isWeaponGuiPredicate(predicate,model+0xa0,exe,*this,fault);}
};
static unsigned cases=0;
static void deploymentScope(){
 Memory m;
 const uint32_t node=0x70000,show=0x71000,splitV=m.exe+0x5377d0,showV=m.exe+0x5386c8;
 m.words[node]=splitV;m.words[splitV+0x54]=m.exe+0x4358f0;m.words[splitV+0x68]=m.exe+0xd2ab0;
 m.words[node+8]=show;m.words[show]=showV;m.words[showV+0x54]=m.exe+0x435df0;
 m.words[show+4]=0x72000;m.words[show+8]=m.predicate;m.words[show+0x14]=0x3f800000;
 const auto selector=m.selector();
 assert(hudbackground::isWeaponHudSplit(node,m.exe,selector,m));++cases;
 m.changeAddress=show+4;m.changeHit=2;m.changeValue=0x73000;
 assert(!hudbackground::isWeaponHudSplit(node,m.exe,selector,m));++cases;
 m.changeAddress=0;m.words[show+0x14]=0x3f000000;
 assert(!hudbackground::isWeaponHudSplit(node,m.exe,selector,m));++cases;
}
static void accepted(){
 for(uint32_t image:{0x400000u,0x12000000u})for(bool swapped:{false,true}){
  Memory m(image);if(swapped){m.words[m.predicate+8]=m.literal;m.words[m.predicate+12]=m.variable;}
  const auto before=m.words;bool fault=true;
  assert(m.selector(&fault)==m.model+0xa0&&!fault);assert(m.role(&fault)&&!fault);assert(m.words==before);++cases;
 }
 // Native cached show alpha controls visibility, including a positive fade
 // after a selector change. The role itself does not reevaluate the comparison.
 for(uint32_t value:{0u,53u,30211u,0xffffffffu,0x80000000u}){
  Memory m;m.words[m.literal+8]=value;assert(m.role());++cases;
 }
}
static void orCases(){
 // Native AP Show builder wraps the preceding predicate in one OR for each
 // additional GuiIndex. The selectors below exercise the PLA and USMC depths.
 const uint32_t pla[]={37,38,43,307,308,309,402,403,731,732,733};
 const uint32_t usmc[]={147,14,79,97,98,99,35,15,123,134,135,136,314,315,326,511,512,513};
 for(uint32_t image:{0x400000u,0x12000000u}){
  for(bool deep:{false,true}){
   Memory m(image);m.orChain(deep?18u:11u,deep?usmc:pla);
   m.words[m.model+0xa0]=0; // Authored Show alpha, not current index equality, controls visibility.
   const auto before=m.words;bool fault=true;assert(m.role(&fault)&&!fault&&m.words==before);++cases;
   std::swap(m.words[m.predicate+8],m.words[m.predicate+12]);
   assert(m.role(&fault)&&!fault);++cases;
  }
 }
 {Memory m;m.orChain(11,pla);m.words[Memory::orNode(0)+0x48]=m.model+0xa4;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;}
 {Memory m;m.orChain(11,pla);m.words[Memory::orNode(0)+0x20]=m.exe+0x5329b0;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;} // An AND leaf is not part of this role.
 {Memory m;m.orChain(11,pla);m.words[m.exe+0x532938+0x5c]=m.exe+0x42e6b0;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;}
 {Memory m;m.orChain(11,pla);m.words[Memory::orNode(1)+12]=m.predicate;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;}
 {Memory m;m.orChain(11,pla);m.words[m.predicate+12]=m.predicate;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;}
 for(uint32_t address:{0x932994u,Memory::orNode(7)+12,Memory::orNode(0)+0x48}){
  Memory m;m.orChain(11,pla);m.words.erase(address);
  bool fault=false;assert(!m.role(&fault)&&fault);++cases;
 }
 {Memory m;m.orChain(128);bool fault=true;assert(!m.role(&fault)&&!fault);++cases;}
}
static void selectorFailures(){
 Memory base;const std::pair<uint32_t,uint32_t> changes[]={
  {base.exe+0x610890,0},{base.exe+0x610890,UINT32_MAX},
  {base.manager,base.exe+0x526134},{base.manager+0x130,0},{base.manager+0x130,UINT32_MAX},
  {base.model,base.exe+0x534078}, // The old +12C controller is a different class.
  {base.exe+0x531c18+4,base.exe+0x389484}
 };
 for(const auto& c:changes){Memory m;m.words[c.first]=c.second;bool fault=false;assert(!m.selector(&fault));++cases;}
 Memory tracing;assert(tracing.selector());const auto required=tracing.observed;
 for(uint32_t address:required){Memory m;m.words.erase(address);bool fault=false;assert(!m.selector(&fault)&&fault);++cases;}
 for(uint32_t address:{base.exe+0x610890,base.manager+0x130,base.manager,base.model}){
  Memory m;m.changeAddress=address;m.changeValue=m.words[address]+4;m.changeHit=2;
  bool fault=true;assert(!m.selector(&fault)&&!fault);++cases;
 }
 for(uint32_t image:{0u,UINT32_MAX-0x610892u}){Memory m;m.observed.clear();assert(!readWeaponGuiSelector(image,m)&&m.observed.empty());++cases;}
}
static void predicateFailures(){
 Memory base;const std::pair<uint32_t,uint32_t> changes[]={
  {base.predicate,base.exe+0x5329b0}, // Unsupported predicate kind.
  {base.exe+0x5328c0+0x5c,base.exe+0x394d50}, // +70's setter is not the reader.
  {base.predicate+8,0},{base.predicate+12,0},{base.predicate+8,base.predicate},
  {base.predicate+12,base.variable},{base.predicate+8,UINT32_MAX},
  {base.variable,base.exe+0x54b168},{base.literal,base.exe+0x54b050},
  {base.exe+0x54b050+0x5c,base.exe+0x42d9c0},{base.exe+0x54afc8+0x5c,base.exe+0x42dac0},
  {base.variable+8,base.model+0xa4},{base.variable+8,0},
  {base.model,base.exe+0x534078},{base.manager+0x130,0}
 };
 for(const auto& c:changes){Memory m;m.words[c.first]=c.second;bool fault=false;assert(!m.role(&fault));++cases;}
 Memory tracing;assert(tracing.role());const auto required=tracing.observed;
 for(uint32_t address:required){Memory m;m.words.erase(address);bool fault=false;assert(!m.role(&fault)&&fault);++cases;}
 // An EQUAL operand must be a native integer variable or literal.
 {Memory m;m.words[m.variable]=m.exe+0x5328c0;m.words[m.variable+8]=m.variable;m.words[m.variable+12]=m.literal;
  const auto before=m.words;assert(!m.role()&&m.observed.size()<=6&&m.words==before);++cases;}
 {Memory m;assert(!isWeaponGuiPredicate(m.predicate,m.model+0xa4,m.exe,m));++cases;}
 {Memory m;bool fault=true;assert(!isWeaponGuiPredicate(0,m.model+0xa0,m.exe,m,&fault)&&!fault&&m.observed.empty());++cases;}
 {Memory m;assert(!isWeaponGuiPredicate(m.predicate,0,m.exe,m)&&m.observed.empty());++cases;}
 {Memory m;assert(!isWeaponGuiPredicate(UINT32_MAX,m.model+0xa0,m.exe,m)&&m.observed.empty());++cases;}
 // The saved selector is checked against a freshly resolved native owner.
 {Memory m;assert(m.selector());m.words[m.manager+0x130]=m.model+0x1000;assert(!m.role());++cases;}
 for(uint32_t address:{base.exe+0x610890,base.manager+0x130}){
  Memory m;m.changeAddress=address;m.changeValue=m.words[address]+4;m.changeHit=2;
  bool fault=true;assert(!m.role(&fault)&&!fault);++cases;
 }
}
int main(){accepted();orCases();selectorFailures();predicateFailures();deploymentScope();
 std::printf("PASS weapon GUI role: %u cases; native EQUAL/OR, ASLR, bounded trees, native selector identity, missing reads and stale owners; word-memory fixtures only\n",cases);return 0;
}
