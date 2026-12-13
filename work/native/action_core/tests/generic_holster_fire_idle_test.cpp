// Compile the production helper with an owned FireComp interface adapter.
// No BF2 object, binary execution, memory access or asset write is performed.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <utility>
#define __thiscall
using u32=uint32_t;
using Key=std::pair<void*,u32>;
static std::map<Key,void*> memory;
static unsigned reads=0,calls=0;
static bool nativeBusy=false;
static void* expectedFire=nullptr;
template<class T> static T field(void* object,u32 offset){
 ++reads;const auto found=memory.find({object,offset});
 // A read of fire+120 or owner-4 fails: neither is part of this contract.
 assert(found!=memory.end());return reinterpret_cast<T>(found->second);
}
template<class T> static T method(void* object,u32 offset){
 assert(object==expectedFire&&offset==0x6c);
 return reinterpret_cast<T>(field<void*>(field<void*>(object,0),offset));
}
static bool fireBusy(void* receiver){assert(receiver==expectedFire);++calls;return nativeBusy;}
#include "../GenericHolsterFireIdle.h"
int main(){
 unsigned cases=0;int equipment=0,fire=0,vt[5]{};expectedFire=&fire;
 assert(!GenericHolsterFireIdle(nullptr)&&reads==0&&calls==0);++cases;
 memory[{&equipment,0x184}]=nullptr;
 assert(GenericHolsterFireIdle(&equipment)&&calls==0);++cases;
 memory[{&equipment,0x184}]=&fire;memory[{&fire,0}]=nullptr;
 assert(!GenericHolsterFireIdle(&equipment)&&calls==0);++cases;
 memory[{&fire,0}]=&vt[0];memory[{&vt[0],0x6c}]=nullptr;
 assert(!GenericHolsterFireIdle(&equipment)&&calls==0);++cases;
 // Single, burst, thrown, explosives and an implementation of the same native
 // interface all delegate to their own virtual. No class-name/slot whitelist.
 for(unsigned type=0;type<5;++type){
  memory[{&fire,0}]=&vt[type];memory[{&vt[type],0x6c}]=reinterpret_cast<void*>(&fireBusy);
  nativeBusy=false;const unsigned old=calls;assert(GenericHolsterFireIdle(&equipment)&&calls==old+1);++cases;
  nativeBusy=true;assert(!GenericHolsterFireIdle(&equipment)&&calls==old+2);++cases;
 }
 assert(calls==10);
 std::printf("PASS %u production holster FireComp cases; native virtual busy, no fire-specific field reads\n",cases);
}
