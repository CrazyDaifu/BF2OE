#define _start ordinary_fixture_start
#include "round_ammo_runtime_u13.cpp"
#undef _start
static u8 weaponTemplate[128],weaponTemplateVtable[128],weaponName[32];
static void* __thiscall templateName(void*){return weaponName;}
static void bindFixture(const char* source,unsigned mode){
 static WeaponProfile::Profile profile;
 AmmoProfile::Copy(profile.weapon,"sniper");
 profile.chamber=mode;
 profile.lensMagnification=1;
 AmmoProfile::StoreProfile(source,profile);
}
static void named(unsigned mode,unsigned cap=5,unsigned rounds=2){
 reset(cap,rounds,3);zero(weaponName,sizeof(weaponName));
 slot<void*>(weapon,0x14)=weaponTemplate;slot<void*>(weaponTemplate,0)=weaponTemplateVtable;
 slot<void*>(weaponTemplateVtable,0x28)=(void*)templateName;
 const char* name="sniper";for(unsigned i=0;i<7;i++)weaponName[4+i]=name[i];
 slot<u32>(weaponName,0x14)=6;slot<u32>(weaponName,0x18)=15;
 AmmoProfile::count=0;zero(&AmmoProfile::debug,sizeof(AmmoProfile::debug));
 bindFixture("Objects/Weapons/Handheld/different_folder/BF2OE/sniper.ini",mode);RuntimeConfig.chamberCapacityThreshold=10;
}
extern "C" void _start(){
 named(WeaponProfile::ChamberOn);fill();ck(magazines[0]==6&&reserve()==6,"explicit ON 5+1 despite threshold10 conserves12");
 named(WeaponProfile::ChamberOff,6);RuntimeConfig.chamberCapacityThreshold=3;fill();ck(magazines[0]==6&&reserve()==8,"explicit OFF six-round remains6 conserves14");
 named(WeaponProfile::ChamberDefault);fill();ck(magazines[0]==5&&reserve()==7,"omission retains threshold10");
 named(WeaponProfile::ChamberOn);RuntimeConfig.mcxChamberEnabled=0;fill();ck(magazines[0]==5&&reserve()==7,"global OFF wins");
 named(WeaponProfile::ChamberOn,5,0);fill();ck(magazines[0]==5&&reserve()==5,"empty has no retained chamber");
 named(WeaponProfile::ChamberOn);actor=0;fill();ck(magazines[0]==5&&reserve()==7,"BOT remains original no-chamber policy");
 named(WeaponProfile::ChamberOn);slot<u32>(temps,0x3c)=1;fill();ck(nativeFills==1&&magazines[0]==2,"ON never changes per-round reload model");
 named(WeaponProfile::ChamberOn);slot<u32>(temps,0x34)=0xffffffffu;fill();ck(nativeFills==1&&magazines[0]==2,"ON never changes infinite ammo model");
 named(WeaponProfile::ChamberOn,10001);fill();ck(nativeFills==1&&magazines[0]==2,"ON never bypasses maximum capacity");
 named(WeaponProfile::ChamberOn);bindFixture("Objects/Weapons/Handheld/duplicate_folder/BF2OE/sniper.ini",WeaponProfile::ChamberOn);fill();ck(magazines[0]==5&&AmmoProfile::debug.conflicts,"duplicate template source fails closed");
 // Magazine mode uses the exact same eligibility for its native can-reload hook.
 named(WeaponProfile::ChamberOn,5,5);RuntimeConfig.handheldAmmoCountingMode=0;
 ck(McxChamberCanReload((u8*)ammo-16,0),"magazine mode ON admits 5-to6 top-up");
 named(WeaponProfile::ChamberOff,6,6);RuntimeConfig.handheldAmmoCountingMode=0;RuntimeConfig.chamberCapacityThreshold=3;
 ck(!McxChamberCanReload((u8*)ammo-16,0),"magazine mode OFF preserves native full6 refusal");
 print("AMMO_PROFILE_RUNTIME_495_PASS checks=12\n");exitCode(0);
}
