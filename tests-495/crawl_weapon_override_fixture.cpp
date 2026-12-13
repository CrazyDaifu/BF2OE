#define P17_FIXTURE
#include "../work/crawl/directional.cpp"

static u32 weaponData[0x1a8 / 4],weaponTemplate[0x24c / 4],actorData[0x2bc / 4];
static u32 component[2],context[0x60 / 4];
static u32 overrideMode;
static u32 __cdecl LookupOverride(void* weapon){
 return weapon==weaponData?overrideMode:WeaponProfile::CrawlInherit;
}

extern "C" __declspec(dllexport) int __cdecl verify_crawl_weapon_override(){
 using namespace WeaponProfile;
 *(void**)((unsigned char*)weaponData+0x14)=weaponTemplate;
 for(u32 slot=1;slot<=8;slot++){
  weaponTemplate[0x248/4]=slot;
  if(EquipmentMode(weaponData)!=(slot<=3?1u:0u))return 15+slot;
 }
 CrawlWeaponOverride=LookupOverride;
 CrawlConfigReady=true;CrawlEnabled=0;CrawlMode=2;
 weaponTemplate[0x248/4]=3;
 if(EquipmentMode(weaponData)!=0)return 1;
 overrideMode=CrawlOff;if(EquipmentMode(weaponData)!=0)return 2;
 overrideMode=CrawlGrounded;if(EquipmentMode(weaponData)!=2)return 3;
 overrideMode=CrawlReplacement;if(EquipmentMode(weaponData)!=1)return 4;
 CrawlEnabled=1;if(EquipmentMode(weaponData)!=1)return 5;
 overrideMode=CrawlInherit;if(EquipmentMode(weaponData)!=2)return 6;
 CrawlMode=1;if(EquipmentMode(weaponData)!=1)return 7;
 overrideMode=CrawlGrounded;if(EquipmentMode(weaponData)!=2)return 8;
 overrideMode=CrawlOff;if(EquipmentMode(weaponData)!=0)return 9;
 overrideMode=CrawlReplacement;CrawlConfigReady=false;
 if(EquipmentMode(weaponData)!=0)return 10;
 CrawlConfigReady=true;CrawlEnabled=0;
 weaponData[0]=0x8ed768;weaponData[0x1a4/4]=(u32)component;
 component[0]=0x8f6ca0;component[1]=(u32)context;
 PlaneFixtureActor=actorData;PlaneFixtureWeapon=weaponData;
 void* held=0;u32 mode=0;
 if(!PlaneEligible(actorData,held,mode)||held!=weaponData||mode!=1)return 11;
 overrideMode=CrawlGrounded;
 if(!PlaneEligible(actorData,held,mode)||mode!=2)return 12;
 *(unsigned char*)((unsigned char*)context+0x59)=1;
 if(PlaneEligible(actorData,held,mode))return 13;
 *(unsigned char*)((unsigned char*)context+0x59)=0;
 overrideMode=CrawlOff;
 if(PlaneEligible(actorData,held,mode))return 14;
 actorData[0x2b8/4]=1;overrideMode=CrawlReplacement;
 if(PlaneEligible(actorData,held,mode))return 15;
 return 0;
}
