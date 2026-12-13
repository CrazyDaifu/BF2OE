#include "slot_sources.hpp"
#include "../native/action_core/WeaponCrawlMode.h"
extern "C" __declspec(dllexport) u32 CrawlSlotModes[9]={0,1,1,1,0,0,0,0,0};
struct SlotStats{char magic[8];u32 reads,lastSlot,lastMode,lastSource,lastNative,lastDeclared,lastGetter,denied;};
extern "C" __declspec(dllexport) SlotStats SlotTelemetry={{'C','R','S','L','0','0','1','7'}};
static_assert(sizeof(SlotStats)==40,"slot telemetry ABI");

static u32 SlotMode(u32 index){return index>=1&&index<=8&&CrawlSlotModes[index]<=2?CrawlSlotModes[index]:0;}
static bool LeafGetterOffset(const unsigned char* code,u32& offset){
 if(code[0]==0x8b&&code[1]==0x41&&code[3]==0xc3&&code[2]<0x40){offset=code[2];return true;}
 if(code[0]==0x8b&&code[1]==0x81&&code[6]==0xc3){offset=*(const u32*)(code+2);return offset<0x40;}
 return false;
}
static u32 EquippedSlot(void* weapon){
 ++SlotTelemetry.reads;SlotTelemetry.lastGetter=0;void* tpl=weapon?Field<void*>(weapon,0x14):0;if(!tpl){++SlotTelemetry.denied;return 0;}
#ifdef P17_FIXTURE
 u32 native=Field<u32>(tpl,0x248),declared=native;SlotTelemetry.lastSource=1;
#else
 u32 native=0,declared=0;void* item=(unsigned char*)tpl+0x244;u32 vt=Field<u32>(item,0);
 // Exact native itemIndex console route: active template+244, virtual getter+14.
 if(vt>=0x880000&&vt<0x9b0000){u32 getter=*(u32*)(vt+0x14);SlotTelemetry.lastGetter=getter;
  if(getter>=0x401000&&getter<0x87f000){u32 offset=0;if(LeafGetterOffset((const unsigned char*)getter,offset))native=Field<u32>(item,offset);}
 }
 // Prototype fallback requires exact itemIndex declarations checked by check_slot_sources.py.
 // Product integration must preserve a validated mod-specific fallback or use only the native getter.
 // The native getter is authoritative; a resource disagreement is separately surfaced.
 SlotTelemetry.lastSource=native>=1&&native<=8?(declared&&native!=declared?3u:1u):(declared?2u:0u);
#endif
 u32 index=SlotTelemetry.lastSource==1||SlotTelemetry.lastSource==3?native:declared;SlotTelemetry.lastNative=native;SlotTelemetry.lastDeclared=declared;
 if(index<1||index>8){++SlotTelemetry.denied;index=0;}SlotTelemetry.lastSlot=index;SlotTelemetry.lastMode=SlotMode(index);return index;
}
static u32 EquipmentMode(void* weapon){
 if(!CrawlConfigReady||!weapon)return 0;
#ifndef P17_FIXTURE
 void* tpl=weapon?Field<void*>(weapon,0x14):0;if(tpl&&Same((EngineString*)((unsigned char*)tpl+0xc),"grapplinghook"))return 0;
#endif
 const u32 mode=CrawlWeaponOverride?CrawlWeaponOverride(weapon):WeaponProfile::CrawlInherit;
 if(mode!=WeaponProfile::CrawlInherit)return CrawlPolicy::OverrideMode((WeaponProfile::CrawlOverride)mode);
 return CrawlEnabled?CrawlPolicy::GlobalMode(CrawlMode,SlotMode(EquippedSlot(weapon))):0;
}
