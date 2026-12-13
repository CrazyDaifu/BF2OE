#include <cassert>
#include <cstdio>
#include <cstring>
#include <windows.h>

using u8=unsigned char;
using u32=unsigned;
struct Proxy {u32 refs;void* object;};
struct Object {u32 words[0x1d4/4];Proxy proxy;};
static void* slots[10];
static void* actor;
static u32 now,equips,foreignSelection;
static void* originEquipped;

template<class T>static T& field(void* p,u32 off){return *reinterpret_cast<T*>(static_cast<u8*>(p)+off);}
template<class T>static T method(void* p,u32 off){return reinterpret_cast<T>(field<void*>(field<void*>(p,0),off));}
static void __fastcall getProxy(void* p,void*,void** out){
    auto proxy=field<Proxy*>(p,0x7c);
    ++proxy->refs;*out=proxy;
}
static void* __fastcall getSlot(void* p,void*,u32 slot){assert(p==actor&&slot<10);return slots[slot];}
static void __cdecl unexpectedFree(void*){assert(false);}
static bool __fastcall busy(void*,void*,void*,bool){return false;}
template<class T>static T engine(u32 va){
    switch(va){
        case 0x720890:return reinterpret_cast<T>(&getProxy);
        case 0x5a9570:return reinterpret_cast<T>(&getSlot);
        case 0x402d10:return reinterpret_cast<T>(&unexpectedFree);
        case 0x5e0510:return reinterpret_cast<T>(&busy);
        default:assert(false);return nullptr;
    }
}
#include "ActionBareOwner.h"

static void* local_actor(){return actor;}
static u32 clock_ms(){return now;}
static bool other_selection(void*,u32){return foreignSelection!=0;}
static bool quick_rhythm_enabled(u32){return false;}
static bool quick_attack_playing(void*,u32){return false;}
using BusyMethod=bool (__thiscall*)(void*,void*,bool);
static void* melee_actor;
static u32 melee_pending,melee_buffered,melee_repeat_press;
static struct {u32 returns;} MeleeChainP1Debug;
static void begin_quick_equip(void* a,void* w,u32 slot,bool returning,u32){
    assert(a==actor&&slots[slot]==w&&returning);
    ++equips;originEquipped=w;
}
#include "return_state.generated.hpp"
#include "EquipmentReturnService.h"

static Object soldier,origin,attack;
static u32 ring[16],packet[66],completeFire[0x194/4];
static void* fire=reinterpret_cast<u8*>(completeFire)+0x10;
static void* vtable[7];
static void setupObject(Object& object,u32 id){
    object={};
    vtable[6]=reinterpret_cast<void*>(&getProxy);
    field<void**>(&object,0)=vtable;
    field<u32>(&object,0x10)=id;
    object.proxy={1,&object};
    field<Proxy*>(&object,0x7c)=&object.proxy;
}
static void setup(u32 actionSlot=4) {
    clear_return_action();clear_return_guard();
    assert((!soldier.proxy.refs||soldier.proxy.refs==1)&&(!origin.proxy.refs||origin.proxy.refs==1)&&
           (!attack.proxy.refs||attack.proxy.refs==1));
    setupObject(soldier,1);setupObject(origin,2);setupObject(attack,3);
    std::memset(slots,0,sizeof(slots));std::memset(packet,0,sizeof(packet));
    actor=&soldier;slots[2]=&origin;slots[actionSlot]=&attack;
    field<void*>(&attack,0x184)=fire;
    now=25;equips=foreignSelection=0;originEquipped=0;
    melee_return_actor=melee_return_origin=0;
    arm_return(actor,&attack,&origin,actionSlot);
    assert(return_action.actor==actor);
}
static void launch(){
    QuickFireState(completeFire,4);
    assert(return_action.launched);
}
static void verifyChoice(){
    assert(equips==1&&originEquipped==&origin&&packet[64]==(1u<<15)&&field<float>(packet,15*4)==1.0f);
    assert(!return_action.actor&&return_guard_live(actor));
    assert(soldier.proxy.refs==2&&origin.proxy.refs==2&&attack.proxy.refs==1);
}

static void checks(){
    setup();
    ReturnInput(ring,packet);
    assert(!equips&&return_action.actor==actor);
    launch();
    field<u32>(fire,0x120)=1;
    ReturnInput(ring,packet);
    assert(!equips&&return_action.actor==actor);
    field<u32>(fire,0x120)=0;
    ReturnInput(ring,packet);
    verifyChoice();

    setup();
    launch();
    slots[4]=nullptr;attack.proxy.object=nullptr;
    ReturnInput(ring,packet);
    verifyChoice();

    setup();
    ++field<u32>(&attack,0x10); // same address and fire component, new native identity
    QuickFireState(completeFire,4);
    assert(!return_action.launched);
    ReturnInput(ring,packet);
    assert(!equips&&!return_action.actor&&attack.proxy.refs==1);

    setup();
    launch();
    ++field<u32>(&attack,0x10);
    ReturnInput(ring,packet);
    assert(!equips&&!return_action.actor&&attack.proxy.refs==1);

    setup();
    launch();
    ++field<u32>(&origin,0x10);
    ReturnInput(ring,packet);
    assert(!equips&&!return_action.actor&&origin.proxy.refs==1);

    setup();
    launch();
    ++field<u32>(&soldier,0x10);
    prune_return_identity(actor);
    assert(!equips&&!return_action.actor&&soldier.proxy.refs==1);

    setup(1);
    launch();
    ReturnInput(ring,packet);
    verifyChoice();
    assert(melee_return_actor==actor);
    ++field<u32>(&origin,0x10);
    prune_return_identity(actor);
    assert(!return_guard.actor&&!melee_return_actor&&origin.proxy.refs==1&&soldier.proxy.refs==1);

    setup();
    launch();
    foreignSelection=1;
    ReturnInput(ring,packet);
    assert(!equips&&!return_action.actor&&soldier.proxy.refs==1&&origin.proxy.refs==1&&attack.proxy.refs==1);
}

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
    checks();
    auto result=std::fopen("return-result.txt","w");
    assert(result);
    std::fputs("PASS 8 native quick-return scenarios and proxy reference balance\n",result);
    std::fclose(result);
}
