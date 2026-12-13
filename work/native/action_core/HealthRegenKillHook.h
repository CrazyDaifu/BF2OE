#pragma once
// B420 STATIC_VA 75417E: native KilledBy -> local enemy kill-score branch.
// The native caller has already qualified local killer, valid victim and
// different teams. Preserve its entire live state before observing the credit;
// replay the displaced victim name getter once, then resume the native HUD.
extern "C" void __cdecl HealthRegenLocalEnemyKill(void* localPlayer);
extern "C" __declspec(naked) void HealthRegenLocalEnemyKillHook(){__asm{
    pushfd
    pushad
    mov ebx,esp
    sub esp,528
    and esp,0FFFFFFF0h
    fxsave [esp]
    fninit
    cld
    push 01F80h
    ldmxcsr [esp]
    add esp,4
    push dword ptr [ebp-18h]
    call HealthRegenLocalEnemyKill
    add esp,4
    fxrstor [esp]
    mov esp,ebx
    popad
    popfd
    mov edx,[edi]
    mov ecx,edi
    call dword ptr [edx+20h]
    // Preserve the getter result, native flags and ESP across ASLR continuation.
    push eax
    mov eax,fs:[30h]
    mov eax,dword ptr [eax+8]
    lea eax,[eax+354185h]
    xchg eax,dword ptr [esp]
    ret
}}
