#pragma once
#include "RoundAmmoAccounting.h"
struct RoundAmmoView {void *ammo,*weapon,*temp;unsigned *slots,count,cap,maxCount;};
// Stable snapshot representation/reason values. Existing codes 0..14 remain
// decodable; specific rejections extend the diagnostic without changing its ABI.
enum RoundAmmoRepresentation {RoundAmmoOrdinaryPool=1,RoundAmmoRoundToken=2,RoundAmmoNativeFallback=3};
enum RoundAmmoReason {
 RoundAmmoAccepted=0,RoundAmmoModeDisabled=1,RoundAmmoWrongSession=2,RoundAmmoComponentMismatch=3,
 RoundAmmoOwnerMismatch=4,RoundAmmoNotSoldier=5,RoundAmmoInterfaceMismatch=6,RoundAmmoInventoryNotReady=7,
 RoundAmmoFireMismatch=8,RoundAmmoMissingTemplate=9,RoundAmmoDeclaredShared=10,RoundAmmoNonzeroReload=11,
 RoundAmmoInvalidTemplateCount=12,RoundAmmoInvalidVector=13,RoundAmmoInvalidPool=14,
 RoundAmmoLiveShared=15,RoundAmmoReverseShared=16,RoundAmmoInfinite=17,RoundAmmoSingleSlot=18,
 RoundAmmoInvalidCapacity=19,RoundAmmoExcessSlots=20,RoundAmmoInvalidCurrent=21,RoundAmmoInvalidSpare=22,
 RoundAmmoConsumerMismatch=23
};
static unsigned RoundAmmoReject(u32* reason,unsigned code){if(reason)*reason=code;return RoundAmmoNativeFallback;}
// A read capability is NOT a write capability. Only ordinary finite DefaultAmmo
// pools return OrdinaryPool. HUD and diagnostics can read tokens as count-1;
// every native fill/reload/supply call still uses RoundAmmoScope below. Neither
// canBeRefilled nor a shared-layout/repair vtable grants ledger-write support.
// expectedFirearm, when supplied, is the already-adjusted GenericFireArm pointer
// passed by the native HUD, not a complete weapon or a forced local-primary ID.
static unsigned RoundAmmoClassify(void* a,RoundAmmoView& v,u32* reason=0,unsigned* reserve=0,bool readTokens=false,void* expectedFirearm=0){
 if(RuntimeConfig.handheldAmmoCountingMode!=1)return RoundAmmoReject(reason,RoundAmmoModeDisabled);
 if(!a||field<void*>(a,0)!=engine<void*>(0x8f5420))return RoundAmmoReject(reason,RoundAmmoComponentMismatch);
 void* w=field<void*>(a,-4);
 if(!w||reload_ammo(w)!=a)return RoundAmmoReject(reason,RoundAmmoOwnerMismatch);
 if(expectedFirearm&&expectedFirearm!=(u8*)w+0x170)return RoundAmmoReject(reason,RoundAmmoConsumerMismatch);
 if(field<void*>(a,0x48))return RoundAmmoReject(reason,RoundAmmoLiveShared);
 // Native parent/template Soldier check (62244F..622469), not local-player ID.
 void* parent=field<void*>(w,0x28);void* pt=parent?field<void*>(parent,0x14):0;
 if(!pt||!field<void*>(pt,0)||!field<void*>(field<void*>(pt,0),0x10))return RoundAmmoReject(reason,RoundAmmoNotSoldier);
 typedef unsigned (__thiscall* Type)(void*);
 if(method<Type>(pt,0x10)(pt)!=*engine<u32*>(0x91c240))return RoundAmmoReject(reason,RoundAmmoNotSoldier);
 void* vt=field<void*>(w,0);if(!vt||!field<void*>(vt,0xc))return RoundAmmoReject(reason,RoundAmmoInterfaceMismatch);
 typedef void* (__thiscall* Query)(void*,u32);
 if(method<Query>(w,0xc)(w,*engine<u32*>(0x91c3dc))!=(u8*)w+0x170)return RoundAmmoReject(reason,RoundAmmoInterfaceMismatch);
 // The source side of a shared pool was rejected above. Also reject its
 // target: native sibling notifications only forward count and current rounds.
 typedef void* (__thiscall* First)(void*);
 void* pvt=field<void*>(parent,0);if(!pvt||!field<void*>(pvt,0xec))return RoundAmmoReject(reason,RoundAmmoInventoryNotReady);
 void* child=method<First>(parent,0xec)(parent);unsigned visited=0;
 for(;child&&visited<256;child=field<void*>(child,0x2c),++visited){
  void* cv=field<void*>(child,0);if(!cv||!field<void*>(cv,0xc))return RoundAmmoReject(reason,RoundAmmoInventoryNotReady);
  void* iface=method<Query>(child,0xc)(child,*engine<u32*>(0x91c3dc));
  void* other=iface?field<void*>(iface,0x24):0;
  if(other&&field<void*>(other,0)==engine<void*>(0x8f5420)&&field<void*>(other,0x48)==(u8*)w+0x170)return RoundAmmoReject(reason,RoundAmmoReverseShared);
 }
 if(child)return RoundAmmoReject(reason,RoundAmmoInventoryNotReady);
 void* fire=field<void*>(w,0x184);
 if(!fire||field<void*>(fire,-4)!=w||(field<void*>(fire,0)!=engine<void*>(0x8f4fb0)&&field<void*>(fire,0)!=engine<void*>(0x8f52a0)))return RoundAmmoReject(reason,RoundAmmoFireMismatch);
 void* t=field<void*>(a,0x4c);if(!t)return RoundAmmoReject(reason,RoundAmmoMissingTemplate);
 if(field<u32>(t,0x58))return RoundAmmoReject(reason,RoundAmmoDeclaredShared);
 unsigned reloadAmount=field<u32>(t,0x3c);
 // Only reloadAmount==1 has a confirmed reserve-token read. Native reload
 // and supply still own all writes for nonzero reloadAmount.
 if(reloadAmount&&(!readTokens||reloadAmount!=1))return RoundAmmoReject(reason,RoundAmmoNonzeroReload);
 unsigned maxCount=field<u32>(t,0x34);
 if(maxCount==0xffffffffu)return RoundAmmoReject(reason,RoundAmmoInfinite);
 if(maxCount==1)return RoundAmmoReject(reason,RoundAmmoSingleSlot);
 if(maxCount<2||maxCount>0x7fffffffu||(!reloadAmount&&maxCount>255))
  return RoundAmmoReject(reason,RoundAmmoInvalidTemplateCount);
 unsigned b=field<u32>(a,8),e=field<u32>(a,12),limit=field<u32>(a,16);
 // Token reads need only the front value and a count that fits the native
 // signed vector difference. Keep the ordinary write-capable bound at 256.
 if(!b||(b&3)||e<=b||e-b>(reloadAmount?0x7ffffffcu:1024u)||((e-b)&3)||limit<e)
  return RoundAmmoReject(reason,RoundAmmoInvalidVector);
 RoundAmmoView next={a,w,t,(unsigned*)b,(e-b)/4,field<u32>(t,0x38),maxCount};
 if(!next.cap||next.cap>10000)return RoundAmmoReject(reason,RoundAmmoInvalidCapacity);
 const unsigned loaded=next.slots[0];
 // The native supply budget excludes an empty loaded slot. It can therefore
 // leave maxCount spare tokens plus the empty slot until the next round is loaded.
 if(next.count>next.maxCount&&(!reloadAmount||loaded||next.count!=next.maxCount+1))
  return RoundAmmoReject(reason,RoundAmmoExcessSlots);
 if(loaded>next.cap+(reloadAmount?0u:1u))return RoundAmmoReject(reason,RoundAmmoInvalidCurrent);
 if(reloadAmount){
  v=next;if(reserve)*reserve=v.count-1;if(reason)*reason=RoundAmmoNonzeroReload;
  return RoundAmmoRoundToken; // never sum token values or authorize mutation
 }
 RoundAmmoPlan p;if(!RoundAmmoRead(next.slots,next.count,next.cap,p))return RoundAmmoReject(reason,RoundAmmoInvalidSpare);
 v=next;if(reserve)*reserve=p.reserve;if(reason)*reason=RoundAmmoAccepted;return RoundAmmoOrdinaryPool;
}
static bool RoundAmmoScope(void* a,RoundAmmoView& v,u32* reason=0){
 return RoundAmmoClassify(a,v,reason)==RoundAmmoOrdinaryPool;
}
static bool RoundAmmoRetain(const RoundAmmoView& v){
 // Scope resolves the per-equipment/default capacity range once; accounting gets
 // threshold zero so explicit ON is not vetoed again. BOTs still get no +1.
 void *actor,*w,*t;u32 cap,begin,count;
 return McxChamberScope(v.ammo,actor,w,t,cap,begin,count);
}
static bool RoundAmmoTryCanReload(void* complete,bool& allowed){
 RoundAmmoView v;if(!RoundAmmoScope((u8*)complete+16,v))return false;
 RoundAmmoPlan p;allowed=RoundAmmoPrepare(1,v.slots,v.count,v.cap,RoundAmmoRetain(v),0,p);return true;
}
static bool RoundAmmoFastCommit(const RoundAmmoView& v){
 // Fast input alone is not a receipt. The existing reload transaction must
 // have accepted native Start and actually applied its owned playback. This
 // also covers a normal resource deliberately upgraded to accepted fast.
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||weapon!=v.weapon||
    !field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=v.ammo||field<u32>(v.ammo,0x3c)!=3)return false;
 u32 start=0,commit=0,end=0;
 if(!ReloadAcceptedFast(actor,weapon,v.ammo,start,commit,end)||end==start||
    end-start>100000||commit-start>end-start||field<u32>(v.ammo,0x1c)!=commit||field<u32>(v.ammo,0x20)!=end)return false;
 typedef u32 (__cdecl* Tick)();u32 elapsed=engine<Tick>(0x4c4420)()-start;
 return elapsed>=commit-start&&elapsed<=end-start;
}
extern "C" void __fastcall RoundAmmoFill(void* complete,void*){
 RoundAmmoView v;typedef void (__thiscall* Original)(void*);
 if(!RoundAmmoScope((u8*)complete+16,v)){engine<Original>(0x622f80)(complete);return;}
 // This method is the native actual fill callback, not input/admission. The
 // completion flag prevents a repeated callback from adding a second top-up.
 if(field<u8>(complete,0x50))return;
 unsigned count=v.count;
 // Native magazine replacement happens at this actual fill callback. Discard
 // and reserve transfer are one validated commit, never a visual drop-frame
 // debit. Cancel before this point keeps old rounds; cancel after cannot undo
 // the discard. The native completion flag prevents duplicate loss or fill.
 RoundAmmoCommit(1,v.slots,count,v.cap,RoundAmmoRetain(v),0,RoundAmmoFastCommit(v));
 *(u32*)((u8*)v.ammo+12)=(u32)(v.slots+count);
 *((u8*)complete+0x50)=1;
 if(v.slots[0]>=v.cap)*((u8*)complete+0x51)=0;
 // Linked/shared firearm pools are excluded, so original count-only forwarding
 // cannot erase fractional spare magazines. No McxChamberAfterFill call here.
}
static unsigned RoundAmmoSupplyRoom(const RoundAmmoView& v){
 RoundAmmoPlan p;if(!RoundAmmoRead(v.slots,v.count,v.cap,p))return 0;
 unsigned max=v.cap*(v.maxCount-1);return p.reserve>=max?0:max-p.reserve;
}
extern "C" bool __fastcall RoundAmmoSupplyNeeded(void* complete,void*){
 RoundAmmoView v;if(RoundAmmoScope((u8*)complete+16,v))return RoundAmmoSupplyRoom(v)!=0;
 typedef bool (__thiscall* Original)(void*);return engine<Original>(0x622d40)(complete);
}
extern "C" unsigned __fastcall RoundAmmoSupply(void* complete,void*,unsigned units,bool preview){
 RoundAmmoView v;if(!RoundAmmoScope((u8*)complete+16,v)){
  typedef unsigned (__thiscall* Original)(void*,unsigned,bool);return engine<Original>(0x623210)(complete,units,preview);
 }
 unsigned room=RoundAmmoSupplyRoom(v),needed=(room+v.cap-1)/v.cap;
 unsigned used=units<needed?units:needed;if(preview||!used)return units-used;
 unsigned rounds=used*v.cap;if(rounds>room)rounds=room;
 // Native supply units remain magazines; one unit contributes at most capacity
 // rounds. Fill partial spare slots before allocating. Never refill slot zero.
 for(unsigned i=1;i<v.count&&rounds;++i){unsigned gap=v.cap-v.slots[i],add=gap<rounds?gap:rounds;v.slots[i]+=add;rounds-=add;}
 while(rounds){unsigned add=rounds<v.cap?rounds:v.cap;
  typedef void (__thiscall* Insert)(void*,void*,unsigned,const unsigned*);
  engine<Insert>(0x4751a0)((u8*)complete+0x14,(void*)field<u32>(v.ammo,12),1,&add);
  rounds-=add;
 }
 return units-used;
}
static bool RoundAmmoHudReserve(void* firearm,unsigned& reserve){
 void* a=firearm?field<void*>(firearm,0x24):0;RoundAmmoView v;
 // Classifier computes the validated reserve once and closes both directions
 // of identity. A stale consumer must not borrow another owner's valid ledger.
 return RoundAmmoClassify(a,v,0,&reserve,true,firearm)!=RoundAmmoNativeFallback;
}
