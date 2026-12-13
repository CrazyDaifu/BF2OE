#pragma once

// B420: the native Soldier message gate reaches 5A79AC with the saved
// comparison flags from cmp ebx,6 and the Soldier in ESI.
static bool WeaponProfileSprintFireEnabled(void* actor);

extern "C" __declspec(naked) void SprintFireGateHook(){
    __asm {
        jnz nativePass
        push 0
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        cld
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push esi
        call WeaponProfileSprintFireEnabled
        add esp,4
        test al,al
        mov ecx,fs:[30h]
        mov ecx,[ecx+8]
        lea eax,[ecx+1a77c5h]
        lea edx,[ecx+1a79b2h]
        cmovnz eax,edx
        mov [ebp+36],eax
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        ret
    nativePass:
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+1a79b2h]
        xchg eax,[esp]
        ret
    }
}
