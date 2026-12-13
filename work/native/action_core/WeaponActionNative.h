#pragma once
// WeaponHudCompTemplate main vtable +128 only (STATIC_VA 009064C8).
// Same ECX=this as original 004B19F0: normalize real disableOnSprint +104.
// No config read here: the independently conditional class slot owns ON/OFF.
// Keep shared setter/getter, vehicle HUD, +105, registers, EFLAGS and x87 intact.
extern "C" __declspec(naked) void PersistentWeaponCrosshairSetter() {
    __asm {
        mov byte ptr [ecx+104h],0
        ret 4
    }
}
