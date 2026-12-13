#pragma once
// Called after GenericHolsterEquipmentContext establishes the native handheld
// GenericFireArm layout. BF2's own GenericFireArm::isBusy at 5E0555..5E056C
// queries this exact fire interface through virtual+6C. Reuse that contract;
// fire-specific fields such as +120 are not shared by every component type.
// In particular C4 and the first-aid throwable use ExplosivesFireComp.
static bool GenericHolsterFireIdle(void* equipment){
 if(!equipment)return false;
 void* fire=field<void*>(equipment,0x184);
 if(!fire)return true;
 void* vt=field<void*>(fire,0);
 if(!vt||!field<void*>(vt,0x6c))return false;
 typedef bool (__thiscall* NativeFireBusy)(void*);
 return !method<NativeFireBusy>(fire,0x6c)(fire);
}
