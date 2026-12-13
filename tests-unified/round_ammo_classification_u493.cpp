// Self-built i386 fixture only. No BF2 binary, trampoline or process is loaded.
static struct{unsigned enabled;}InputFocusTrace={1};
static long _InterlockedCompareExchange(volatile long* p,long v,long expected){long old=*p;if(old==expected)*p=v;return old;}
static long _InterlockedExchange(volatile long* p,long v){long old=*p;*p=v;return old;}
static void _ReadWriteBarrier(){asm volatile("":::"memory");}
static unsigned clock_ms();static void RoundAmmoObserveHud(void*,unsigned,bool);
#define ROUND_AMMO_DIAGNOSTICS_TEST
#define _start reference_ammo_start
#include "round_ammo_runtime_u13.cpp"
#undef _start
static unsigned clock_ms(){return tick;}
#include "../work/native/action_core/RoundAmmoDiagnostics.h"
static void printNumber(unsigned n){char digits[16];unsigned i=0;do{digits[i++]=(char)('0'+n%10);n/=10;}while(n);while(i){char c[2]={digits[--i],0};print(c);}}
static void falseConsumer(){
 reset();zero(otherWeapon,sizeof(otherWeapon));
 slot<void*>(otherWeapon,0)=vtable;
 slot<void*>(otherWeapon,0x170)=firearmVtable;
 slot<void*>(otherWeapon,0x194)=ammo; // stale consumer refers to another owner's ammo
}
#ifndef AMMO_IDENTITY_BASELINE_PROBE
static void rejected(unsigned reason,const char* label){
 RoundAmmoView v;u32 why=99;unsigned reserve=777;
 ck(!RoundAmmoScope(ammo,v,&why)&&why==reason,label);
 ck(!RoundAmmoHudReserve((u8*)weapon+0x170,reserve)&&reserve==777,"rejected HUD never publishes unvalidated reserve");
 RoundAmmoObserveLocal();
 if(RoundAmmoSnapshot.reason!=reason){print("reason mismatch: ");print(label);print(" got=");printNumber(RoundAmmoSnapshot.reason);print(" expected=");printNumber(reason);print("\n");}
 ck(RoundAmmoSnapshot.reason==reason&&RoundAmmoSnapshot.representation==RoundAmmoNativeFallback&&!(RoundAmmoSnapshot.valuesValid&4),"diagnostic rejection agrees with write and HUD gates");
}
static unsigned __thiscall notSoldier(void*){return soldierId+1;}
static u32 largeSlots[256];
static u32 tokenSlots[601];
#endif
extern "C" void _start(){
 unsigned out=999;RoundAmmoView view;
#ifdef AMMO_IDENTITY_BASELINE_PROBE
 falseConsumer();bool foreignHud=RoundAmmoHudReserve(otherWeapon+0x170,out);
 // The selected object has a stale ammo reference, while the true ammo owner
 // remains valid and still advertises that same component.
 void* trueOwner=weapon;weapon=otherWeapon;RoundAmmoObserveLocal();
 bool foreignSnapshot=RoundAmmoSnapshot.representation==1&&!(RoundAmmoSnapshot.valuesValid&4);
 print("OLD_FOREIGN_HUD_ACCEPTED=");printNumber(foreignHud);print(" reserve=");printNumber(out);
 print("\nOLD_FOREIGN_SELECTED_SNAPSHOT_ELIGIBLE=");printNumber(foreignSnapshot);print("\n");
 weapon=trueOwner;exitCode(foreignHud&&foreignSnapshot?0:2);
#else
 falseConsumer();ck(!RoundAmmoHudReserve(otherWeapon+0x170,out)&&out==999,"foreign HUD consumer must not convert another owner's pool");
 ck(RoundAmmoHudCount(otherWeapon+0x170,0)==3,"foreign HUD falls back to native count exactly, not sixty reserve rounds");
 void* trueOwner=weapon;weapon=otherWeapon;RoundAmmoObserveLocal();
 ck(RoundAmmoSnapshot.reason==RoundAmmoConsumerMismatch&&RoundAmmoSnapshot.representation==RoundAmmoNativeFallback&&!(RoundAmmoSnapshot.valuesValid&4),"selected foreign ammo cannot advertise pool eligibility");
 weapon=trueOwner;
 // Correct adjusted GenericFireArm pointers, including non-current consumers,
 // remain supported. The selected local primary must not replace a secondary.
 reset();out=0;ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==60,"correct interface-adjusted primary consumer converts");
 ck(!RoundAmmoHudReserve(weapon,out),"complete weapon is not mistaken for adjusted firearm");
 falseConsumer();trueOwner=weapon;weapon=otherWeapon;slot<void*>(otherWeapon,0x194)=0;out=0;
 ck(RoundAmmoHudReserve((u8*)trueOwner+0x170,out)&&out==60,"valid non-current secondary owner converts independently of local selection");
 ck(RoundAmmoHudCount((u8*)trueOwner+0x170,0)==61,"secondary count retains subtract-one sentinel contract");
 weapon=trueOwner;actor=0;out=0;
 ck(RoundAmmoHudReserve((u8*)trueOwner+0x170,out)&&out==60,"BOT or no local actor does not block valid owned firearm HUD");
 reset();out=777;ck(!RoundAmmoHudReserve(0,out)&&out==777,"missing firearm read stays rejected and leaves output alone");
 // Proven finite ordinary pools keep both supported FireComp implementations.
 reset();slot<void*>(fire,0)=(void*)0x8f52a0;ck(RoundAmmoScope(ammo,view),"supported projectile SingleFireComp remains admitted");
 reset(30,31,3);magazines[1]=7;magazines[2]=2;out=0;
 ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==9,"ordinary partial slots sum actual spare rounds and exclude chamber");
 RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.representation==RoundAmmoOrdinaryPool&&RoundAmmoSnapshot.reserve==out,"ordinary HUD and diagnostic use same classified reserve");
 // Unknown/repair/shared-layout components never acquire ledger permissions.
 reset();slot<void*>(ammo,0)=(void*)0x8f5798;slot<void*>(ammo,-4)=(void*)1;slot<void*>(ammo,0x4c)=(void*)1;slot<u32>(ammo,8)=1;
 rejected(RoundAmmoComponentMismatch,"repair/shared-layout vtable rejected before owner/template/vector dereference");
 fill();ck(nativeFills==1,"repair component forwards Fill to native, not ledger");
 ck(RoundAmmoSupply((u8*)ammo-16,0,2,false)==2&&nativeSupply==1,"repair component forwards Supply to native");
 reset();slot<void*>(ammo,0)=(void*)0x123456;rejected(RoundAmmoComponentMismatch,"unknown subtype remains native");
 reset();slot<void*>(ammo,-4)=0;rejected(RoundAmmoOwnerMismatch,"missing owner cannot grant ledger access");
 reset();slot<void*>(weapon,0x194)=0;u32 missingBackref=99;
 ck(!RoundAmmoScope(ammo,view,&missingBackref)&&missingBackref==RoundAmmoOwnerMismatch,"owner back-reference must match exact ammo");
 RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.reason==RoundAmmoComponentMismatch&&!(RoundAmmoSnapshot.valuesValid&4),"selected object with no ammo is correctly diagnosed as missing component");
 reset();slot<void*>(ammo,0x48)=(void*)1;slot<void*>(ammo,0x4c)=(void*)1;
 // The gameplay gate must short-circuit before even reading the template.
 u32 why=99;ck(!RoundAmmoScope(ammo,view,&why)&&why==RoundAmmoLiveShared,"live sharing rejects before template read");
 slot<void*>(ammo,0x4c)=temps;rejected(RoundAmmoLiveShared,"live shared source has its own diagnosis");
 reset();slot<u32>(temps,0x58)=4;rejected(RoundAmmoDeclaredShared,"declared sharing rejected while live source is still null");
 reset();zero(otherWeapon,sizeof(otherWeapon));zero(otherAmmo,sizeof(otherAmmo));slot<void*>(weapon,0x2c)=otherWeapon;
 slot<void*>(otherWeapon,0)=vtable;slot<void*>(otherWeapon,0x194)=otherAmmo+16;slot<void*>(otherAmmo+16,0)=(void*)0x8f5420;slot<void*>(otherAmmo+16,0x48)=(u8*)weapon+0x170;
 rejected(RoundAmmoReverseShared,"reverse shared target remains excluded");
 reset();slot<void*>(weapon,0x28)=0;rejected(RoundAmmoNotSoldier,"detached ownership cannot establish Soldier type readiness");
 reset();slot<void*>(parentTemplateVtable,0x10)=(void*)notSoldier;rejected(RoundAmmoNotSoldier,"different parent type remains excluded");
 reset();slot<void*>(parentTemplateVtable,0x10)=0;rejected(RoundAmmoNotSoldier,"type method not ready remains excluded");
 reset();query=false;rejected(RoundAmmoInterfaceMismatch,"missing GenericFireArm query remains excluded");
 reset();slot<void*>(actorVtable,0xec)=0;rejected(RoundAmmoInventoryNotReady,"inventory method not ready distinct from sharing");
 reset();slot<void*>(weapon,0x2c)=weapon;rejected(RoundAmmoInventoryNotReady,"cyclic inventory stops at bounded traversal");
 reset();slot<void*>(fire,-4)=0;rejected(RoundAmmoFireMismatch,"fire component actual owner is mandatory");
 reset();slot<void*>(fire,0)=(void*)0x8f7c98;rejected(RoundAmmoFireMismatch,"throwable stays outside projectile ledger");
 reset();slot<void*>(ammo,0x4c)=0;rejected(RoundAmmoMissingTemplate,"missing template is not a ready pool");
 reset();slot<int>(temps,0x34)=-1;rejected(RoundAmmoInfinite,"infinite-magazine sentinel distinct from malformed finite counts");
 reset();slot<u32>(temps,0x34)=1;rejected(RoundAmmoSingleSlot,"single-slot direct refill remains native");
 reset();slot<u32>(temps,0x34)=0;rejected(RoundAmmoInvalidTemplateCount,"zero total slot declaration remains invalid");
 reset();slot<u32>(temps,0x34)=256;rejected(RoundAmmoInvalidTemplateCount,"template slot bound preserved");
 reset();slot<u32>(ammo,8)=0;rejected(RoundAmmoInvalidVector,"missing vector remains rejected before slot read");
 reset();slot<u32>(ammo,12)=slot<u32>(ammo,8)+3;rejected(RoundAmmoInvalidVector,"misaligned vector length remains rejected");
 reset();slot<u32>(ammo,16)=slot<u32>(ammo,12)-4;rejected(RoundAmmoInvalidVector,"vector end outside allocated capacity remains rejected");
 reset();slot<u32>(temps,0x38)=0;rejected(RoundAmmoInvalidCapacity,"zero magazine capacity remains rejected");
 reset();slot<u32>(temps,0x38)=10001;rejected(RoundAmmoInvalidCapacity,"bounded capacity remains enforced");
 reset();slot<u32>(temps,0x34)=2;rejected(RoundAmmoExcessSlots,"actual slot count cannot exceed template declaration");
 reset();magazines[0]=32;rejected(RoundAmmoInvalidCurrent,"current cannot exceed one-chamber limit");
 reset();magazines[1]=31;rejected(RoundAmmoInvalidSpare,"spare cannot hide extra chamber round");
 reset();RuntimeConfig.handheldAmmoCountingMode=0;rejected(RoundAmmoModeDisabled,"disabled mode remains native");
 reset();gameMode="gpm_coop";out=0;
 ck(RoundAmmoScope(ammo,view)&&RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==60,"co-op admits a verified ordinary pool for read and write");
 // reloadAmount1 is a read-only count-1 capability, never a summed/write pool.
 reset(9,9,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;magazines[1]=0;magazines[2]=999;
 out=777;why=99;ck(!RoundAmmoScope(ammo,view,&why)&&why==RoundAmmoNonzeroReload,"token component cannot acquire ledger mutation");
 ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==36,"token HUD reads spare slots without summing their stored values");
 ck(RoundAmmoClassify(ammo,view,&why,&out,true,(u8*)weapon+0x170)==RoundAmmoRoundToken&&out==36&&why==RoundAmmoNonzeroReload,"token read counts entries irrespective of stored values");
 RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.representation==RoundAmmoRoundToken&&RoundAmmoSnapshot.reserve==36,"token diagnostics match native reserve unit");
 fill();ck(nativeFills==1&&magazines[0]==9&&magazines[1]==0&&magazines[2]==999,"token Fill is forwarded without conversion debit");
 reset(9,0,38);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;
 ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==37,"native supply can leave 37 tokens beside an empty loaded slot");
 ck(!RoundAmmoScope(ammo,view),"empty loaded slot exception grants display only");
 magazines[0]=1;
 ck(!RoundAmmoHudReserve((u8*)weapon+0x170,out)&&RoundAmmoClassify(ammo,view,&why,0,true)==RoundAmmoNativeFallback&&why==RoundAmmoExcessSlots,
    "populated loaded slot cannot exceed template count");
 reset(9,0,39);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;
 ck(!RoundAmmoHudReserve((u8*)weapon+0x170,out)&&RoundAmmoClassify(ammo,view,&why,0,true)==RoundAmmoNativeFallback&&why==RoundAmmoExcessSlots,
    "empty loaded slot permits only one extra slot");
 reset(9,0,38);slot<u32>(temps,0x34)=37;
 rejected(RoundAmmoExcessSlots,"ordinary magazines do not borrow the token exception");
 for(u32 maximum=465;maximum<=600;maximum+=135){
  reset(30,0,1);slot<u32>(temps,0x34)=maximum;slot<u32>(temps,0x3c)=1;
  slot<u32>(ammo,8)=(u32)tokenSlots;slot<u32>(ammo,12)=(u32)(tokenSlots+maximum+1);slot<u32>(ammo,16)=(u32)(tokenSlots+601);
  ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==maximum&&!RoundAmmoScope(ammo,view),"larger native token pools are display only");
  RoundAmmoObserveLocal();
  ck(RoundAmmoSnapshot.reserve==maximum&&RoundAmmoSnapshot.slotCount==maximum+1&&RoundAmmoSnapshot.currentRounds==0,
     "large token diagnostics use the real slot count");
 }
 reset();slot<u32>(temps,0x3c)=2;rejected(RoundAmmoNonzeroReload,"unrecognized nonzero reloadAmount retains conservative native classification");
 reset(9,9,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;slot<u32>(temps,0x58)=1;
 rejected(RoundAmmoDeclaredShared,"token read cannot bypass unresolved declared sharing");
 reset(9,9,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;magazines[0]=10;RoundAmmoObserveLocal();
 ck(RoundAmmoSnapshot.reason==RoundAmmoInvalidCurrent&&RoundAmmoSnapshot.representation==RoundAmmoNativeFallback,"token cannot borrow ordinary chamber allowance");
 reset(9,9,37);slot<int>(temps,0x34)=-1;slot<u32>(temps,0x3c)=1;RoundAmmoObserveLocal();
 ck(RoundAmmoSnapshot.reason==RoundAmmoInfinite&&RoundAmmoSnapshot.representation==RoundAmmoNativeFallback,"token read also enforces finite template count");
 // Largest admitted finite configuration remains bounded, no CRT allocation.
 reset();for(unsigned i=0;i<256;++i)largeSlots[i]=10000;
 slot<u32>(temps,0x34)=255;slot<u32>(temps,0x38)=10000;slot<u32>(ammo,8)=(u32)largeSlots;slot<u32>(ammo,12)=(u32)(largeSlots+255);slot<u32>(ammo,16)=(u32)(largeSlots+256);
 out=0;ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==2540000,"maximum finite reserve uses bounded exact arithmetic");
 RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.reserve==out,"max finite diagnostic equals HUD accounting");
 slot<u32>(ammo,12)=(u32)(largeSlots+256);rejected(RoundAmmoExcessSlots,"256th vector entry does not expand 255-slot template contract");
#endif
#ifndef AMMO_IDENTITY_BASELINE_PROBE
 print("U493_AMMO_CLASSIFICATION_PASS checks=");printNumber(checks);print("\n");exitCode(0);
#endif
}
