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
static void commitNativeMagazineFill(unsigned cap){
 McxChamberCapture(actor,weapon,ammo,tick);
 slot<u32>(ammo,0x3c)=3;
 --slot<u32>(ammo,0x34);
 slot<u32>(ammo,0x1c)=tick+1;
 slot<u32>(ammo,0x20)=tick+2;
 McxChamberAccepted();
 magazines[0]=cap;
 slot<u32>(ammo,12)-=4;
 ++tick;
 McxChamberAfterFill((u8*)ammo-16);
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
 using namespace WeaponProfile;
 struct RangeCase{unsigned capacity,threshold,maximum,mode,keep;};
 const RangeCase ranges[]={
  {6,6,75,ChamberDefault,0}, {7,6,75,ChamberDefault,1},
  {75,6,75,ChamberDefault,1}, {76,6,75,ChamberDefault,0},
  {76,6,76,ChamberDefault,1}, {80,6,80,ChamberDefault,1}, {81,6,80,ChamberDefault,0},
  {75,75,75,ChamberDefault,0}, {76,80,75,ChamberDefault,0},
  {10000,6,10000,ChamberDefault,1}, {76,6,75,ChamberOn,1},
  {76,80,75,ChamberOn,1}, {80,6,80,ChamberOff,0}
 };
 for(const auto& c:ranges){
  auto prepare=[&](unsigned loaded,unsigned countingMode){
   named(c.mode,c.capacity,loaded);
   RuntimeConfig.chamberCapacityThreshold=c.threshold;
   RuntimeConfig.chamberCapacityMaximum=c.maximum;
   RuntimeConfig.handheldAmmoCountingMode=countingMode;
  };
  prepare(2,1);
  fill();ck(magazines[0]==c.capacity+c.keep&&reserve()==c.capacity+2-c.keep,
      "round counting honors the capacity range and conserves ammunition");
  prepare(c.capacity,0);
  ck(McxChamberCanReload((u8*)ammo-16,0)==(c.keep!=0),
      "magazine mode honors the same capacity range when admitting top-up");
  prepare(2,0);
  commitNativeMagazineFill(c.capacity);
  ck(magazines[0]==c.capacity+c.keep,
      "magazine mode honors the same capacity range at native fill commit");
 }
 print("AMMO_PROFILE_RUNTIME_495_PASS checks=51\n");exitCode(0);
}
