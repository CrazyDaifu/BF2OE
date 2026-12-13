// Diagnostic code is compiled into our own i386 fixture only.
static struct{unsigned enabled;}InputFocusTrace={0};
static long _InterlockedCompareExchange(volatile long* p,long v,long expected){long old=*p;if(old==expected)*p=v;return old;}
static long _InterlockedExchange(volatile long* p,long v){long old=*p;*p=v;return old;}
static void _ReadWriteBarrier(){asm volatile("":::"memory");}
static unsigned clock_ms();static void RoundAmmoObserveHud(void*,unsigned,bool);
#define ROUND_AMMO_DIAGNOSTICS_TEST
#define _start reference_ammo_start
#define local_actor source_local_actor
#define inspect_weapon source_inspect_weapon
#include "round_ammo_runtime_u13.cpp"
#undef local_actor
#undef inspect_weapon
static unsigned actorGetterCalls=0,weaponGetterCalls=0;
static void* local_actor(){++actorGetterCalls;return source_local_actor();}
static void* inspect_weapon(void* a){++weaponGetterCalls;return source_inspect_weapon(a);}
#undef _start
static unsigned clock_ms(){return tick;}
#include "../work/native/action_core/RoundAmmoDiagnostics.h"
static_assert(__builtin_offsetof(RoundAmmoSnapshotData,reservedMode)==52&&__builtin_offsetof(RoundAmmoSnapshotData,reason)==56&&__builtin_offsetof(RoundAmmoSnapshotData,weaponName)==188,"snapshot offsets stay fixed");
static u8 weaponTemplate[128],weaponTemplateVtable[128],weaponName[128],hudData[64],hudTemplate[320];
static unsigned nativeCountCalls=0;
static unsigned __thiscall countedMagCount(void* f){++nativeCountCalls;return fakeMagCount(f);}
static void* __thiscall nameGetter(void*){return weaponName;}
static bool same(const void* x,const void* y,u32 n){const u8* a=(const u8*)x;const u8* b=(const u8*)y;for(u32 i=0;i<n;i++)if(a[i]!=b[i])return false;return true;}
static void name(const char* text){
 nativeCountCalls=0;slot<void*>(firearmVtable,0xa0)=(void*)countedMagCount;
 slot<void*>(weapon,0x14)=weaponTemplate;slot<void*>(weaponTemplate,0)=weaponTemplateVtable;slot<void*>(weaponTemplateVtable,0x28)=(void*)nameGetter;
 u32 n=0;while(text[n]){weaponName[4+n]=(u8)text[n];++n;}weaponName[4+n]=0;slot<u32>(weaponName,0x14)=n;slot<u32>(weaponName,0x18)=15;
 slot<void*>(weapon,0x5c)=hudData;slot<void*>(hudData,0)=(void*)0x90ba20;slot<void*>(hudData,8)=hudTemplate;slot<u8>(hudTemplate,0xff)=1;slot<u8>(hudTemplate,0x102)=1;slot<u8>(hudTemplate,0x103)=1;slot<u32>(hudTemplate,0xd4)=5;slot<u32>(hudTemplate,0xd8)=0xffffffffu;
}
extern "C" void _start(){
 reset(10,10,6);slot<u32>(temps,0x34)=6;name("bf4_usas12");u8 before[sizeof(RoundAmmoSnapshot)];for(u32 i=0;i<sizeof(before);i++)before[i]=((u8*)&RoundAmmoSnapshot)[i];
 actor=(void*)1;actorGetterCalls=weaponGetterCalls=0;InputFocusTrace.enabled=0;RoundAmmoObserveLocal();RoundAmmoObserveHud((void*)1,123,false);ck(same(before,&RoundAmmoSnapshot,sizeof(before)),"disabled diagnostic does not look up actor or mutate snapshot");ck(actorGetterCalls==0&&weaponGetterCalls==0,"disabled diagnostic performs zero actor and weapon getters");actor=actors;
 InputFocusTrace.enabled=1;u8 vectorBefore[sizeof(magazines)];for(u32 i=0;i<sizeof(magazines);i++)vectorBefore[i]=((u8*)magazines)[i];u8 state[512];for(u32 i=0;i<512;i++)state[i]=ammos[i];RoundAmmoObserveLocal();
 ck(RoundAmmoSnapshot.magic==0x31444d41&&RoundAmmoSnapshot.bytes==284&&!(RoundAmmoSnapshot.revision&1),"snapshot coherent fixed independent ABI");
 ck(RoundAmmoSnapshot.reason==0&&RoundAmmoSnapshot.representation==1&&RoundAmmoSnapshot.reserve==50,"ordinary actual scope and reserve");
 ck(same(RoundAmmoSnapshot.weaponName,"bf4_usas12",11)&&RoundAmmoSnapshot.valuesValid==63,"actual name and WeaponHud flags captured");
 ck(RoundAmmoSnapshot.hudGuiIndex==5&&RoundAmmoSnapshot.hudAltGuiIndex==0xffffffffu,"native signed guiIndex/altGuiIndex captured");
 ck(same(state,ammos,512),"diagnostics leave entire ammo object unchanged");
 ck(same(vectorBefore,magazines,sizeof(magazines)),"diagnostics leave separate magazine-vector storage unchanged");
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==51,"actual HUD adapter result unchanged");
 ck(nativeCountCalls==0,"converted path never adds a native count-getter call");
 ck(RoundAmmoSnapshot.hudCalls==1&&RoundAmmoSnapshot.hudInput==6&&RoundAmmoSnapshot.hudOutput==51&&RoundAmmoSnapshot.hudConverted==1,"native slot input vs converted HUD output");
 RoundAmmoObserveHud(otherWeapon+0x170,8,false);ck(RoundAmmoSnapshot.hudAnyFirearm==(u32)(otherWeapon+0x170)&&RoundAmmoSnapshot.hudAnyOwner==(u32)otherWeapon&&RoundAmmoSnapshot.hudCalls==1,"non-current HUD consumer not hidden or mistaken for selected");
 reset(9,9,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;name("bf4_saiga12");ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"token HUD reads 36 reserve rounds");
 ck(nativeCountCalls==0,"validated token count does not need a native getter");
 ck(RoundAmmoSnapshot.reason==11&&RoundAmmoSnapshot.representation==2&&RoundAmmoSnapshot.reserve==36&&RoundAmmoSnapshot.rawSpareSum==324&&RoundAmmoSnapshot.hudConverted,"AlreadyRoundToken versus raw stored slot values");
 slot<u32>(temps,0x3c)=2;RoundAmmoHudCount((u8*)weapon+0x170,0);
 ck(nativeCountCalls==1,"fallback count getter called exactly once, never replayed for diagnostics");
 ck(RoundAmmoSnapshot.reason==11&&RoundAmmoSnapshot.representation==3&&!(RoundAmmoSnapshot.valuesValid&4),"unknown nonzero reloadAmount not mislabeled token");
 RuntimeConfig.handheldAmmoCountingMode=0;RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.reason==1&&RoundAmmoSnapshot.representation==3,"disabled mode identified without changing config");
 // An engine-mode access would fault on this fixture pointer. Neither
 // diagnostic entry should need the game object to report local ammo.
 RuntimeConfig.handheldAmmoCountingMode=1;slot<u32>(temps,0x3c)=0;game=(void*)1;RoundAmmoSnapshot.reservedMode=1;RoundAmmoObserveLocal();
 ck(RoundAmmoSnapshot.reservedMode==0&&RoundAmmoSnapshot.reason==0&&RoundAmmoSnapshot.representation==1,"input snapshot clears the old mode slot without querying the game");
 RoundAmmoSnapshot.reservedMode=1;RoundAmmoObserveHud((u8*)weapon+0x170,325,true);
 ck(RoundAmmoSnapshot.reservedMode==0&&RoundAmmoSnapshot.reason==0&&RoundAmmoSnapshot.representation==1&&RoundAmmoSnapshot.hudOutput==325,"HUD snapshot ignores the game and retains fields after the reserved slot");
 slot<u32>(temps,0x3c)=0;slot<u32>(temps,0x58)=4;RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.reason==10,"linked template not relaxed");
 slot<u32>(temps,0x58)=0;slot<u32>(ammo,12)=slot<u32>(ammo,8)+3;RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.reason==13&&!(RoundAmmoSnapshot.valuesValid&2),"malformed vector not read");
 round_ammo_diagnostic_writer=1;u32 old=RoundAmmoSnapshot.revision;RoundAmmoObserveLocal();ck(RoundAmmoSnapshot.revision==old,"concurrent writer drops without blocking");round_ammo_diagnostic_writer=0;
 actor=0;RoundAmmoObserveHud(otherWeapon+0x170,8,false);ck(!RoundAmmoSnapshot.actor&&!RoundAmmoSnapshot.weapon&&!RoundAmmoSnapshot.hudCalls&&RoundAmmoSnapshot.hudAnyOwner==(u32)otherWeapon,"no local actor retains foreign HUD evidence without selected claim");
 // Final golden snapshot for the independent host-layout fixture.
 actor=actors;reset(9,9,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;name("bf4_saiga12");RoundAmmoHudCount((u8*)weapon+0x170,0);
 print("U19_AMMO_SNAPSHOT_PASS checks=24\n");exitCode(0);
}
