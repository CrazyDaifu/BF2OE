#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <map>
#include "../src/root_paint_stack.hpp"
extern "C" void FixturePaint(void* root,void* system);
extern "C" void FixtureRoot();extern "C" unsigned char FixtureReturn[];
struct Node { void** vtable; };
static void* vtable[22]{};static Node node{vtable};static uint32_t systemWords[32]{},otherWords[32]{};
static hudpaintstack::Evidence observed{},nested{};static unsigned calls=0,level=0;static bool argsOK=true,nest=false;
struct NativeRead {bool operator()(uint32_t p,uint32_t& v) {__try{v=*reinterpret_cast<volatile uint32_t*>(p);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}};
extern "C" __declspec(noinline) void __cdecl FixtureCapture(void* root,void* system) {
 // The compiler establishes an EBP frame (/Oy-); use _AddressOfReturnAddress
 // to find its saved-EBP word, independently of the C++ function's locals.
 uint32_t start=reinterpret_cast<uint32_t>(_AddressOfReturnAddress())-4;
 uint32_t low=__readfsdword(8),high=__readfsdword(4);NativeRead read;
 ++calls;argsOK&=root==&node&&(system==systemWords||system==otherWords);
 auto found=hudpaintstack::scan(start,low,high,reinterpret_cast<uint32_t>(FixtureReturn),reinterpret_cast<uint32_t>(systemWords),reinterpret_cast<uint32_t>(&node),read);
 if(level)nested=found;else {observed=found;if(nest){++level;FixturePaint(&node,otherWords);--level;}}
}
struct MapRead {std::map<uint32_t,uint32_t> words;bool operator()(uint32_t p,uint32_t& v){auto i=words.find(p);if(i==words.end())return false;v=i->second;return true;}};
struct ChangingRead {MapRead& memory;unsigned reads=0;bool operator()(uint32_t p,uint32_t& v){if(p==0x5018&&++reads==2){v=0x7004;return true;}return memory(p,v);}};
static void setup(MapRead& r) {
 r.words={{0x2000,0x2100},{0x2004,0x111},{0x2100,0x2200},{0x2104,0xabc},
 {0x2108,0x5000},{0x210c,0x5028},{0x2110,0x5004},{0x2114,0},{0x2118,0x21e4},
 {0x2200,0},{0x2204,0},{0x5018,0x7000}};
}
static bool ck(bool b,const char* name){std::printf("%s %s\n",b?"PASS":"FAIL",name);return b;}
int main(){
 bool ok=true;MapRead r;setup(r);auto run=[&]{return hudpaintstack::scan(0x2000,0x1000,0x4000,0xabc,0x5000,0x7000,r);};
 auto a=run();ok&=ck(a.status==hudpaintstack::Status::Match&&a.frame==0x2100&&a.paintFrame==0x2200,"nearest live frame and all five native arguments match");
 r.words[0x2108]=0x5004;ok&=ck(run().status==hudpaintstack::Status::ArgumentMismatch,"nested/different system refuses outer association");setup(r);
 r.words[0x2118]++;ok&=ck(run().status==hudpaintstack::Status::ArgumentMismatch,"wrong native local transform pointer refused");setup(r);
 r.words[0x5018]=0x7004;ok&=ck(run().status==hudpaintstack::Status::RootChanged,"current System root changed");setup(r);
 r.words[0x2000]=0x2000;ok&=ck(run().status==hudpaintstack::Status::InvalidChain,"cycle stops with unknown");setup(r);
 r.words[0x2000]=0x4004;ok&=ck(run().status==hudpaintstack::Status::InvalidChain,"frame outside thread stack stops with unknown");setup(r);
 r.words.erase(0x2104);ok&=ck(run().status==hudpaintstack::Status::ReadFault,"unreadable frame stops with unknown");setup(r);
 r.words[0x2104]=0;ok&=ck(run().status==hudpaintstack::Status::NoMatch,"no System paint caller remains unknown");
 setup(r);ChangingRead change{r};ok&=ck(hudpaintstack::scan(0x2000,0x1000,0x4000,0xabc,0x5000,0x7000,change).status==hudpaintstack::Status::RootChanged,"root changing during walk refuses association");
 r.words.clear();r.words[0x5018]=0x7000;for(unsigned i=0;i<129;++i){r.words[0x2000+8*i]=0x2008+8*i;r.words[0x2004+8*i]=0x111;}
 auto bounded=hudpaintstack::scan(0x2000,0x1000,0x4000,0xabc,0x5000,0x7000,r);
 ok&=ck(bounded.status==hudpaintstack::Status::Limit&&bounded.frames==128,"EBP walk has a strict 128-frame budget");
 vtable[0x54/4]=reinterpret_cast<void*>(&FixtureRoot);systemWords[0x18/4]=otherWords[0x18/4]=reinterpret_cast<uint32_t>(&node);
 FixturePaint(&node,systemWords);
 ok&=ck(calls==1&&argsOK&&observed.status==hudpaintstack::Status::Match,"real x86 stdcall virtual paint yields live frame witness");
 calls=0;nest=true;FixturePaint(&node,systemWords);nest=false;
 ok&=ck(calls==2&&observed.status==hudpaintstack::Status::Match&&nested.status==hudpaintstack::Status::ArgumentMismatch,"real nested second System cannot bind its outer paint");
 return ok?0:1;
}
