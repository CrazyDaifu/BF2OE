#pragma once
// U13: presentation-only adapters at four proven HUD call consumers.
// Include after the RoundAmmoHudReserve(firearm, reserve) implementation.
// Do NOT replace GenericFireArm +A0 or Ammo +D0 globally: native mechanics
// consume their magazine-count return values too.
extern "C" unsigned __fastcall RoundAmmoHudCount(void* firearm,void*){
 unsigned reserve=0;
 bool converted=RoundAmmoHudReserve(firearm,reserve);
 typedef unsigned (__thiscall* NativeCount)(void*);
 unsigned output=converted?reserve+1:method<NativeCount>(firearm,0xa0)(firearm);
#if !defined(ROUND_AMMO_HOST_TEST) || defined(ROUND_AMMO_DIAGNOSTICS_TEST)
 RoundAmmoObserveHud(firearm,output,converted);
#endif
 return output;
}
#ifndef ROUND_AMMO_HOST_TEST
// Each replaced instruction is a six-byte call [vtable+A0]. Patcher emits
// CALL rel32 + NOP. The untouched following SUB EAX,1 removes the sentinel.
extern "C" __declspec(naked) void RoundAmmoHudCountHook(){
 __asm { jmp RoundAmmoHudCount }
}
#endif
