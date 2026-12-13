#pragma once
// Per-live-instance selection only. The native proxy owns a small invalidation
// cell, not the weapon itself; no retained old context/bundle pointers.
struct AimModeMemorySlot {void* proxy;u32 side,variant,id,defaultSide;};
struct AimModeMemoryState {void* actorProxy;void* actorKit;u32 actorId;AimModeMemorySlot slots[8];u32 next;};
static AimModeMemoryState aim_mode_memory;
static bool aim_memory_live(void* proxy,void* object){return proxy&&field<void*>(proxy,4)==object;}
static void aim_memory_release(void*& proxy){
 if(!proxy)return;
 u32 refs=--((u32*)proxy)[0];
 if(!refs){typedef void (__cdecl* Free)(void*);engine<Free>(0x402d10)(proxy);}
 proxy=0;
}
static void* aim_memory_acquire_existing(void* object){
 if(!object||method<void*>(object,0x18)!=engine<void*>(0x720890))return 0;
 void* existing=field<void*>(object,0x7c);
 if(!aim_memory_live(existing,object)||!field<u32>(existing,0)||field<u32>(existing,0)>=0x7fffffffu)return 0;
 void* proxy=0;typedef void (__thiscall* Get)(void*,void**);
 engine<Get>(0x720890)(object,&proxy);
 if(!aim_memory_live(proxy,object)){aim_memory_release(proxy);return 0;}
 return proxy;
}
extern "C" void __cdecl AimModeMemoryClear(){
 for(u32 i=0;i<8;++i){aim_memory_release(aim_mode_memory.slots[i].proxy);aim_mode_memory.slots[i].side=0;aim_mode_memory.slots[i].variant=0;aim_mode_memory.slots[i].defaultSide=0;}
 aim_memory_release(aim_mode_memory.actorProxy);aim_mode_memory.actorKit=0;aim_mode_memory.actorId=0;aim_mode_memory.next=0;
}
extern "C" bool __cdecl AimModeMemoryPrepare(void* actor){
 if(!actor||actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(actor)){
  AimModeMemoryClear();return false;
 }
 // Proxy target invalidation also handles address reuse without an observed
 // intermediate dead frame. Never dereference a remembered object pointer.
 if(!aim_memory_live(aim_mode_memory.actorProxy,actor)||field<void*>(actor,0x7c)!=aim_mode_memory.actorProxy||field<u32>(actor,0x10)!=aim_mode_memory.actorId||field<void*>(actor,0x1f0)!=aim_mode_memory.actorKit){
  AimModeMemoryClear();aim_mode_memory.actorProxy=aim_memory_acquire_existing(actor);aim_mode_memory.actorId=field<u32>(actor,0x10);aim_mode_memory.actorKit=field<void*>(actor,0x1f0);
 }
 return aim_memory_live(aim_mode_memory.actorProxy,actor);
}
static AimModeMemorySlot* aim_memory_find(void* weapon){
 for(u32 i=0;i<8;++i){
  AimModeMemorySlot& s=aim_mode_memory.slots[i];
  if(s.proxy&&(!field<void*>(s.proxy,4)||field<u32>(field<void*>(s.proxy,4),0x10)!=s.id)){aim_memory_release(s.proxy);s.side=0;s.variant=0;s.defaultSide=0;}
  if(aim_memory_live(s.proxy,weapon)&&field<void*>(weapon,0x7c)==s.proxy)return &s;
 }
 return 0;
}
static bool aim_memory_current(void* weapon,void* context){
 return weapon&&context&&aim_mode_switch_state.checked&&
  aim_mode_switch_state.weapon==weapon&&aim_mode_switch_state.context==context&&
  aim_mode_switch_state.trigger&&aim_mode_switch_state.enterNormal&&aim_mode_switch_state.enterSide&&
  aim_memory_live(aim_mode_memory.actorProxy,aim_mode_switch_state.actor);
}
static AimModeMemorySlot* aim_memory_store_slot(void* weapon){
 AimModeMemorySlot* slot=aim_memory_find(weapon);if(slot)return slot;
 void* proxy=aim_memory_acquire_existing(weapon);if(!proxy)return 0;
 u32 selected=8;for(u32 i=0;i<8;++i)if(!aim_mode_memory.slots[i].proxy){selected=i;break;}
 if(selected==8){selected=aim_mode_memory.next;aim_mode_memory.next=(selected+1)&7;}
 slot=&aim_mode_memory.slots[selected];aim_memory_release(slot->proxy);slot->proxy=proxy;slot->id=field<u32>(weapon,0x10);slot->variant=slot->side=slot->defaultSide=0;return slot;
}
extern "C" void __cdecl AimModeMemoryRemember(void* weapon,void* context){
 if(!aim_memory_current(weapon,context))return;AimModeMemorySlot* slot=aim_memory_store_slot(weapon);if(!slot)return;
 slot->side=(field<u32>(context,8)&16)?1:0;slot->defaultSide=0;
}
extern "C" bool __cdecl AimModeMemoryRestore(void* weapon,void* context){
 if(!aim_memory_current(weapon,context))return false;
 AimModeMemorySlot* slot=aim_memory_find(weapon);if(!slot)return false;
 bool current=(field<u32>(context,8)&16)!=0;if(current==(slot->side!=0))return false;
 typedef void (__thiscall* Mask)(void*,u32);
 method<Mask>(context,slot->side?0x2c:0x34)(context,16);
 return ((field<u32>(context,8)&16)!=0)==(slot->side!=0);
}
