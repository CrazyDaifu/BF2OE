// Freestanding 32-bit host fixture: real production header, explicit engine mocks.
typedef unsigned int u32;typedef unsigned char u8;
#define __cdecl
#define __thiscall __attribute__((thiscall))
#define __fastcall __attribute__((fastcall))
#define CHAMBER_HOST_TEST
static_assert(sizeof(void*)==4,"native object field widths");
template<class T>T& slot(void* p,int n){return *(T*)((u8*)p+n);}
// Match runtime.cpp read-by-value accessor; fixture setup uses slot().
template<class T>T field(void* p,int n){return slot<T>(p,n);}
struct {u32 mcxChamberEnabled,chamberCapacityThreshold,chamberCapacityMaximum,handheldAmmoCountingMode;} RuntimeConfig={1,3,75,1};
static u8 otherWeapon[1024],otherAmmo[512],otherActor[1024];
static u8 gameObject[512],gameVtable[512],parentTemplate[128],parentTemplateVtable[128],actorVtable[512],firearmVtable[256];
static void* game=gameObject;static unsigned soldierId=42,nativeFills=0,nativeSupply=0;
static const char* gameMode="sp1";
static u8 actors[1024],weapons[1024],ammos[512],fires[512],temps[256],vtable[64];
static void* actor=actors;static void* weapon=weapons;static void* ammo=ammos+16;static void* fire=fires+16;
static u32 magazines[64],tick=100,queryId=71,checks=0;static bool owner=true,alive=true,native=false,query=true,melee=false;
template<class T>T method(void* p,int offset){return (T)slot<void*>(slot<void*>(p,0),offset);}
static void* melee_for(void*){return melee?weapon:0;}
static void* local_actor(){return actor;}static void* inspect_weapon(void*){return weapon;}
namespace LocalInfantryAccess{static bool aliveAndControlled(void*){return alive;}}
static void* reload_ammo(void* w){void* a=w?slot<void*>(w,0x194):0;return a&&slot<void*>(a,0)==(void*)0x8f5420&&slot<void*>(a,-4)==w?a:0;}
struct ActionOwnerSession{void* actor;void* weapon;};
static void ActionOwnerClear(ActionOwnerSession& s){s.actor=s.weapon=0;}
static bool ActionOwnerLive(const ActionOwnerSession& s,void* a,void* w){return owner&&s.actor==a&&s.weapon==w;}
static bool ActionOwnerCapture(ActionOwnerSession& s,void* a,void* w){s.actor=a;s.weapon=w;return owner;}
// U13 exercises ordinary reloads only. U19 supplies an explicit mock of the
// existing accepted-playback receipt API; its producer has its own fixture.
#ifndef ROUND_AMMO_FAST_RECEIPT_TEST
static bool ReloadAcceptedFast(void*,void*,void*,u32&,u32&,u32&){return false;}
#else
struct FastReceiptMock {void *actor,*weapon,*ammo;u32 start,commit,end;bool accepted,applied,fast;};
static FastReceiptMock fastReceipt={0};
static bool ReloadAcceptedFast(void* a,void* w,void* m,u32& start,u32& commit,u32& end){
 if(!owner||!fastReceipt.accepted||!fastReceipt.applied||!fastReceipt.fast||
    fastReceipt.actor!=a||fastReceipt.weapon!=w||fastReceipt.ammo!=m)return false;
 start=fastReceipt.start;commit=fastReceipt.commit;end=fastReceipt.end;return true;
}
#endif
static void* __thiscall fakeQuery(void* w,u32 id){return query&&id==queryId?(u8*)w+0x170:0;}
static u32 fakeTick(){return tick;}static bool __thiscall fakeNative(void*){return native;}
static void* __thiscall fakeMode(void*){return const_cast<char*>(gameMode);}
static bool fakeEqual(const void* lhs,const char* rhs){
 const char* mode=(const char*)lhs;
 while(*mode&&*mode==*rhs){++mode;++rhs;}
 return *mode==*rhs;
}
static bool (*equalPtr)(const void*,const char*)=fakeEqual;
static unsigned __thiscall fakeType(void*){return soldierId;}
static void* __thiscall firstChild(void*){return weapon;}
static void __thiscall fakeFill(void*){++nativeFills;}
static unsigned __thiscall fakeMagCount(void* f){void* a=slot<void*>(f,0x24);return (slot<u32>(a,12)-slot<u32>(a,8))/4;}
static bool __thiscall fakeNeed(void*){return native;}
static unsigned __thiscall fakeSupply(void*,unsigned n,bool){++nativeSupply;return n;}
static void __thiscall fakeInsert(void* vector,void* end,unsigned n,const unsigned* value){
 for(unsigned i=0;i<n;++i)((unsigned*)end)[i]=*value;
 slot<void*>(vector,8)=(unsigned*)end+n;
}
template<class T>T engine(u32 va){
 if(va==0x4c4420)return (T)fakeTick;if(va==0x622b40)return (T)fakeNative;
 if(va==0x91c3dc)return (T)&queryId;if(va==0x91c240)return (T)&soldierId;
 if(va==0x99e348)return (T)&game;if(va==0x87f338)return (T)&equalPtr;
 if(va==0x89b200)return (T)(const void*)"sp1";
 if(va==0x8a19c0)return (T)(const void*)"sp2";
 if(va==0x8a19c4)return (T)(const void*)"sp3";
 if(va==0x622f80)return (T)fakeFill;if(va==0x622d40)return (T)fakeNeed;
 if(va==0x623210)return (T)fakeSupply;if(va==0x4751a0)return (T)fakeInsert;
 return (T)va;
}
#include "../work/native/action_core/McxChamber.h"
#include "../work/native/action_core/RoundAmmoRuntime.h"
#define ROUND_AMMO_HOST_TEST
#include "../work/native/action_core/RoundAmmoHud.h"
static void exitCode(u32 n){asm volatile("int $0x80"::"a"(1),"b"(n));__builtin_unreachable();}
static void print(const char* s){u32 n=0;while(s[n])++n;u32 result=4;asm volatile("int $0x80":"+a"(result):"b"(1),"c"(s),"d"(n):"memory");}
static void ck(bool v,const char* why){++checks;if(!v){print("FAIL: ");print(why);print("\n");exitCode(2);}}
static void zero(void* p,u32 n){for(u32 i=0;i<n;++i)((u8*)p)[i]=0;}
static void reset(u32 cap=30,u32 rounds=7,u32 count=3){
 zero(actors,sizeof(actors));zero(weapons,sizeof(weapons));zero(ammos,sizeof(ammos));zero(fires,sizeof(fires));zero(temps,sizeof(temps));
 actor=actors;weapon=weapons;ammo=ammos+16;fire=fires+16;owner=alive=query=true;melee=false;native=false;tick=100;RuntimeConfig.mcxChamberEnabled=1;RuntimeConfig.chamberCapacityThreshold=3;RuntimeConfig.chamberCapacityMaximum=75;RuntimeConfig.handheldAmmoCountingMode=1;gameMode="sp1";nativeFills=nativeSupply=0;game=gameObject;
 slot<void*>(gameObject,0)=gameVtable;slot<void*>(gameVtable,0xf0)=(void*)fakeMode;
 slot<void*>(actors,0)=actorVtable;slot<void*>(actorVtable,0xec)=(void*)firstChild;
 slot<void*>(actors,0x14)=parentTemplate;slot<void*>(parentTemplate,0)=parentTemplateVtable;slot<void*>(parentTemplateVtable,0x10)=(void*)fakeType;slot<void*>(weapon,0x28)=actors;
 slot<void*>(weapon,0)=vtable;slot<void*>(vtable,12)=(void*)fakeQuery;
 slot<void*>(weapon,0x170)=firearmVtable;slot<void*>(firearmVtable,0xa0)=(void*)fakeMagCount;slot<void*>(weapon,0x194)=ammo;slot<void*>(ammo,0)=(void*)0x8f5420;slot<void*>(ammo,-4)=weapon;
 slot<void*>(weapon,0x184)=fire;slot<void*>(fire,0)=(void*)0x8f4fb0;slot<void*>(fire,-4)=weapon;slot<u8>(weapon,0x1cc)=1;
 slot<void*>(ammo,0x4c)=temps;slot<int>(temps,0x34)=8;slot<u32>(temps,0x38)=cap;
 slot<u32>(ammo,8)=(u32)magazines;slot<u32>(ammo,12)=(u32)(magazines+count);slot<u32>(ammo,16)=(u32)(magazines+64);slot<u32>(ammo,0x34)=8;slot<u32>(ammo,0x3c)=2;
 for(u32 i=0;i<64;++i)magazines[i]=cap;magazines[0]=rounds;mcx_chamber.actor=0;ActionOwnerClear(mcx_chamber_owner);
}

static unsigned reserve(){RoundAmmoPlan p;RoundAmmoRead(magazines,(slot<u32>(ammo,12)-(u32)magazines)/4,slot<u32>(temps,0x38),p);return p.reserve;}
static void fill(){RoundAmmoFill((u8*)ammo-16,0);}
extern "C" void _start(){
 reset(30,7,3);RoundAmmoView v;ck(RoundAmmoScope(ammo,v),"scope admits local finite firearm");
 unsigned out=0;ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==60,"HUD spare pool excludes current");
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==61,"HUD adapter matches native subtract-one");
 ck(McxChamberCanReload((u8*)ammo-16,0),"admission");fill();ck(magazines[0]==31&&reserve()==36,"local chamber consumes actual 24-round deficit");
 fill();ck(magazines[0]==31&&reserve()==36,"duplicate fill does not award");
 reset(30,7,3);actor=0;ck(RoundAmmoScope(ammo,v),"BOT independent of local actor");fill();ck(magazines[0]==30&&reserve()==37,"BOT receives base capacity no chamber bonus");
 reset(30,0,2);magazines[1]=4;fill();ck(magazines[0]==4&&reserve()==0,"low reserve empty reload");
 reset(30,29,2);magazines[1]=1;fill();ck(magazines[0]==30&&reserve()==0,"no extra chamber round without reserve");
 reset(30,7,3);RuntimeConfig.handheldAmmoCountingMode=0;fill();ck(nativeFills==1&&magazines[0]==7&&reserve()==60,"mode zero untouched");
 reset();gameMode="gpm_coop";
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==61,"co-op reads the same verified reserve");
 fill();ck(nativeFills==0&&magazines[0]==31&&reserve()==36,"co-op uses the same round transfer");
 reset();gameMode="sp2";
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==61,"32-player single-player retains reserve count");
 gameMode="sp3";
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==61,"64-player single-player retains reserve count");
 fill();ck(nativeFills==0&&magazines[0]==31&&reserve()==36,"64-player single-player uses the same round transfer");
 gameMode="gpm_cq";ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"conquest reads the current round reserve");
 gameMode="custom_coop";ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"custom mode reads the current round reserve");
 game=0;ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"verified ammo does not need a game mode object");
 reset();slot<void*>(ammo,0x48)=(void*)42;fill();ck(nativeFills==1,"linked source excluded");
 reset();slot<void*>(ammo,0x48)=(u8*)weapon+0x170;fill();ck(nativeFills==1,"shared loop excluded");
 reset();slot<u32>(temps,0x3c)=1;fill();ck(nativeFills==1,"per-round model native");
 reset();slot<int>(temps,0x34)=-1;fill();ck(nativeFills==1,"infinite model native");
 reset();slot<void*>(weapon,0x28)=0;fill();ck(nativeFills==1,"detached dropped object not modified");
 reset();slot<void*>(fire,0)=(void*)0x8f7c98;fill();ck(nativeFills==1,"throwable excluded");
 reset(30,10,3);gameMode="gpm_coop";slot<u32>(temps,0x34)=3;magazines[1]=8;magazines[2]=2;
 ck(RoundAmmoSupplyNeeded((u8*)ammo-16,0),"partial full slot count can receive supply");
 ck(RoundAmmoSupply((u8*)ammo-16,0,1,true)==0&&reserve()==10&&magazines[0]==10,"supply preview no mutation");
 ck(RoundAmmoSupply((u8*)ammo-16,0,1,false)==0&&reserve()==40&&magazines[0]==10,"one supply unit adds at most capacity not current");
 ck(RoundAmmoSupply((u8*)ammo-16,0,5,false)==4&&reserve()==60&&magazines[0]==10,"supply clamps fixed reserve budget");
 ck(!RoundAmmoSupplyNeeded((u8*)ammo-16,0),"supply full uses actual total");
 reset(30,0,1);slot<u32>(temps,0x34)=3;ck(RoundAmmoSupply((u8*)ammo-16,0,3,false)==1&&reserve()==60&&magazines[0]==0,"empty current does not expand spare slot limit");
 fill();ck(magazines[0]==30&&reserve()==30,"reload after empty supply conserves 60");
 reset(3,2,2);fill();ck(magazines[0]==3&&reserve()==2,"threshold default three excludes chamber");
 // Switching/cancelling before actual callback is read-only; no global receipt.
 reset(30,7,3);for(unsigned i=0;i<20;++i){bool allowed;RoundAmmoTryCanReload((u8*)ammo-16,allowed);RoundAmmoHudReserve((u8*)weapon+0x170,out);}
 ck(magazines[0]==7&&reserve()==60,"admission HUD cancellation never debit");


 reset(30,7,3);zero(otherWeapon,sizeof(otherWeapon));zero(otherAmmo,sizeof(otherAmmo));
 slot<void*>(weapon,0x2c)=otherWeapon;slot<void*>(otherWeapon,0)=vtable;
 slot<void*>(otherWeapon,0x194)=otherAmmo+16;slot<void*>(otherAmmo+16,0)=(void*)0x8f5420;
 slot<void*>(otherAmmo+16,0x48)=(u8*)weapon+0x170;
 ck(!RoundAmmoScope(ammo,v),"reverse linked target excluded before mutation");fill();ck(nativeFills==1&&reserve()==60,"reverse linked target native fallback");
 reset(30,31,3);slot<u32>(temps,0x34)=3;magazines[1]=20;magazines[2]=10;
 ck(RoundAmmoSupply((u8*)ammo-16,0,1,false)==0&&magazines[0]==31&&reserve()==60,"chamber does not shrink fixed reserve supply budget");
 ck(!RoundAmmoSupplyNeeded((u8*)ammo-16,0),"chamber full reserve supply bounded");
 reset(30,7,3);fill();unsigned kept=reserve();
 zero(otherActor,sizeof(otherActor));slot<void*>(otherActor,0)=actorVtable;slot<void*>(otherActor,0x14)=parentTemplate;
 slot<void*>(weapon,0x28)=0;ck(!RoundAmmoScope(ammo,v)&&reserve()==kept,"drop retains native vector while detached");
 slot<void*>(weapon,0x28)=otherActor;actor=0;ck(RoundAmmoScope(ammo,v)&&reserve()==kept,"BOT pickup same object retains partial spare");
 magazines[0]-=5;slot<u8>(ammos,0x50)=0;fill();ck(magazines[0]==30&&reserve()==kept-4,"BOT reload after transfer conserves chamber-inclusive total");

 reset(30,5,6);slot<u32>(temps,0x34)=6;
 ck(!RoundAmmoSupplyNeeded((u8*)ammo-16,0),"partial current plus150 reserve cannot expand to175");
 ck(RoundAmmoSupply((u8*)ammo-16,0,3,false)==3&&reserve()==150&&slot<u32>(ammo,12)==(u32)(magazines+6),"fixed reserve keeps native max slot count");
 reset(30,5,1);slot<u32>(temps,0x34)=1;ck(!RoundAmmoScope(ammo,v),"single-mag direct-refill model native fallback");
 reset();slot<u32>(temps,0x58)=4;ck(!RoundAmmoScope(ammo,v),"unresolved linked source template excluded before pointer binding");
 // User's SCAR/M26 already encode spare bullets as native one-round tokens.
 reset(25,25,6);slot<u32>(temps,0x3c)=1;slot<u32>(temps,0x34)=6;
 ck(!RoundAmmoScope(ammo,v),"SCAR reloadAmount1 not converted despite ammoType default");
 fill();ck(nativeFills==1&&magazines[0]==25&&RoundAmmoHudCount((u8*)weapon+0x170,0)==6,"SCAR preserves current25 and spare-token HUD5");
 reset(6,6,37);slot<u32>(temps,0x3c)=1;slot<u32>(temps,0x34)=37;slot<u32>(temps,8)=1;
 ck(!RoundAmmoScope(ammo,v),"M26 reloadAmount1 not multiplied by magSize6");
 fill();ck(nativeFills==1&&magazines[0]==6&&RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"M26 preserves current6 and spare-token HUD36");
 print("U13_ROUND_AMMO_RUNTIME_PASS checks=");char digits[16];u32 n=checks,i=0;do{digits[i++]=(char)('0'+n%10);n/=10;}while(n);while(i){char c[2]={digits[--i],0};print(c);}print("\n");exitCode(0);
}
