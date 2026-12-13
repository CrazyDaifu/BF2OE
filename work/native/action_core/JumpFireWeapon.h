#pragma once

static bool WeaponProfileJumpFireEnabled(void* actor);

// B420 5AEA8F writes the jump fire delay after the native jump admission.
// EAX already contains the engine's current delay. EBX is the Soldier.
extern "C" __declspec(naked) void JumpFireWeaponHook() {
    __asm {
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        cld
        push dword ptr [ebp+16]
        call WeaponProfileJumpFireEnabled
        add esp,4
        test al,al
        jz nativeDelay
        mov dword ptr [ebp+28],0
    nativeDelay:
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov [ebx+3d4h],eax
        ret
    }
}
