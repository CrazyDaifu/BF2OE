#pragma once
// One latest snapshot, only while the existing explicit input diagnostic is
// enabled. No ring growth, polling, I/O, gameplay writes or native replay.
struct RoundAmmoSnapshotData {
 u32 magic,version,bytes;volatile u32 revision;
 u32 samples,tick,stage,actor,weapon,ammo,ammoTemplate,weaponTemplate;
 u32 countingMode,reservedMode,reason,representation; // The former mode field at offset 52 stays zero.
 u32 ammoVtable,fireVtable,capacity,templateCount,slotCount,currentRounds,reloadAmount,linkedNameLength,reloadWithoutPlayer;
 u32 rawSpareSum,reserve,valuesValid;
 u32 hudCalls,hudTick,hudWeapon,hudInput,hudOutput,hudConverted;
 u32 hudAnyCalls,hudAnyTick,hudAnyFirearm,hudAnyOwner,hudAnyOutput,hudAnyConverted;
 u32 weaponHud,hudTemplate,hudHasMag,hudShowAmmo,hudShowClips,hudGuiIndex,hudAltGuiIndex;
 char weaponName[96];
};
typedef char RoundAmmoSnapshotSize[sizeof(RoundAmmoSnapshotData)==284?1:-1];
extern "C" RoundAmmoSnapshotData RoundAmmoSnapshot={0x31444d41,1,sizeof(RoundAmmoSnapshotData),0};
static volatile long round_ammo_diagnostic_writer=0;

static void RoundAmmoObserve(u32 stage,void* hudWeapon=0,u32 hudOutput=0,bool converted=false,void* hudFirearm=0){
 if(InputFocusTrace.enabled!=1)return;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(_InterlockedCompareExchange(&round_ammo_diagnostic_writer,1,0))return;
 if(InputFocusTrace.enabled!=1){_InterlockedExchange(&round_ammo_diagnostic_writer,0);return;}
 RoundAmmoSnapshotData r={0};r.samples=RoundAmmoSnapshot.samples+1;r.tick=clock_ms();r.stage=stage;r.actor=(u32)actor;r.weapon=(u32)weapon;
 r.countingMode=RuntimeConfig.handheldAmmoCountingMode;
 void* a=weapon?field<void*>(weapon,0x194):0;r.ammo=(u32)a;
 RoundAmmoView view={0};
 r.representation=RoundAmmoClassify(a,view,&r.reason,&r.reserve,true,weapon?(u8*)weapon+0x170:0);
 if(r.representation!=RoundAmmoNativeFallback)r.valuesValid|=4;
 if(weapon){
  void* hud=field<void*>(weapon,0x5c);r.weaponHud=(u32)hud;
  if(hud&&field<void*>(hud,0)==engine<void*>(0x90ba20)){
   void* t=field<void*>(hud,8);r.hudTemplate=(u32)t;
   if(t){r.hudHasMag=field<u8>(t,0xff);r.hudShowAmmo=field<u8>(t,0x102);r.hudShowClips=field<u8>(t,0x103);r.hudGuiIndex=field<u32>(t,0xd4);r.hudAltGuiIndex=field<u32>(t,0xd8);r.valuesValid|=48;}
  }
  void* fire=field<void*>(weapon,0x184);r.fireVtable=fire?(u32)field<void*>(fire,0):0;
  void* temp=field<void*>(weapon,0x14);r.weaponTemplate=(u32)temp;
  void* vt=temp?field<void*>(temp,0):0;
  if(vt&&field<void*>(vt,0x28)){
   typedef void* (__thiscall* Name)(void*);void* text=method<Name>(temp,0x28)(temp);
   u32 n=text?field<u32>(text,0x14):0,cap=text?field<u32>(text,0x18):0;
   if(n&&n<96&&cap>=n&&cap<=4096){const char* name=cap>=16?field<const char*>(text,4):(const char*)text+4;
    if(name){for(u32 i=0;i<n;i++)r.weaponName[i]=name[i];r.valuesValid|=8;}}
  }
 }
 if(a){r.ammoVtable=(u32)field<void*>(a,0);
  if(field<void*>(a,0)==engine<void*>(0x8f5420)&&field<void*>(a,-4)==weapon){
   void* t=field<void*>(a,0x4c);r.ammoTemplate=(u32)t;
   if(t){r.capacity=field<u32>(t,0x38);r.templateCount=field<u32>(t,0x34);r.reloadAmount=field<u32>(t,0x3c);r.linkedNameLength=field<u32>(t,0x58);r.reloadWithoutPlayer=field<u8>(t,0x41);r.valuesValid|=1;}
   u32 b=field<u32>(a,8),e=field<u32>(a,12),limit=field<u32>(a,16);
   if(r.representation==RoundAmmoRoundToken&&view.count>256){
    r.slotCount=view.count;r.currentRounds=view.slots[0];r.valuesValid|=2;
   }else if(b&&!(b&3)&&e>b&&e-b<=1024&&!((e-b)&3)&&limit>=e){
    r.slotCount=(e-b)/4;r.currentRounds=*(u32*)b;r.valuesValid|=2;
    for(u32 i=1;i<r.slotCount;i++)r.rawSpareSum+=((u32*)b)[i];
    // Reserve/representation came from the same guarded classifier as HUD and
    // the ledger. Raw stored values remain evidence only, never token rounds.
   }
  }
 }
 if(RoundAmmoSnapshot.actor==r.actor&&RoundAmmoSnapshot.weapon==r.weapon&&RoundAmmoSnapshot.ammo==r.ammo&&RoundAmmoSnapshot.ammoTemplate==r.ammoTemplate&&RoundAmmoSnapshot.weaponTemplate==r.weaponTemplate&&RoundAmmoSnapshot.capacity==r.capacity&&RoundAmmoSnapshot.reloadAmount==r.reloadAmount){
  r.hudCalls=RoundAmmoSnapshot.hudCalls;r.hudTick=RoundAmmoSnapshot.hudTick;r.hudWeapon=RoundAmmoSnapshot.hudWeapon;
  r.hudInput=RoundAmmoSnapshot.hudInput;r.hudOutput=RoundAmmoSnapshot.hudOutput;r.hudConverted=RoundAmmoSnapshot.hudConverted;
 }
 r.hudAnyCalls=RoundAmmoSnapshot.hudAnyCalls;r.hudAnyTick=RoundAmmoSnapshot.hudAnyTick;r.hudAnyFirearm=RoundAmmoSnapshot.hudAnyFirearm;r.hudAnyOwner=RoundAmmoSnapshot.hudAnyOwner;r.hudAnyOutput=RoundAmmoSnapshot.hudAnyOutput;r.hudAnyConverted=RoundAmmoSnapshot.hudAnyConverted;
 if(stage==2){++r.hudAnyCalls;r.hudAnyTick=r.tick;r.hudAnyFirearm=(u32)hudFirearm;r.hudAnyOwner=(u32)hudWeapon;r.hudAnyOutput=hudOutput;r.hudAnyConverted=converted?1:0;}
 if(stage==2&&weapon&&hudWeapon==weapon){++r.hudCalls;r.hudTick=r.tick;r.hudWeapon=(u32)hudWeapon;r.hudInput=converted?r.slotCount:hudOutput;r.hudOutput=hudOutput;r.hudConverted=converted?1:0;}
 ++RoundAmmoSnapshot.revision;_ReadWriteBarrier();
 for(u32 i=4;i<sizeof(r)/4;i++)((volatile u32*)&RoundAmmoSnapshot)[i]=((u32*)&r)[i];
 _ReadWriteBarrier();++RoundAmmoSnapshot.revision;_InterlockedExchange(&round_ammo_diagnostic_writer,0);
}
static void RoundAmmoObserveLocal(){RoundAmmoObserve(1);}
static void RoundAmmoObserveHud(void* firearm,u32 output,bool converted){
 if(InputFocusTrace.enabled!=1)return;
 // The hooked consumer supplies GenericFireArm at complete weapon+170.
 // Record even non-current slot consumers; do not dereference this derived ID.
 RoundAmmoObserve(2,firearm?(void*)((u32)firearm-0x170):0,output,converted,firearm);
}
