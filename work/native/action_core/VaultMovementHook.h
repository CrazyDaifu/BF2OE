#pragma once

static const float* VaultPositionCommit(void* actor, const float* nativeTarget,
                                        float* replacement, float dt);

static void* volatile vaultMovementOwner = 0;
static void* volatile vaultMovementPhysics = 0;

static void VaultMovementSetOwner(void* actor, void* physics) {
    vaultMovementPhysics = 0;
    vaultMovementOwner = actor;
    vaultMovementPhysics = physics;
}

static __declspec(noinline) const float* __fastcall VaultMovementTarget(
    void* actor, const float* nativeTarget, float* replacement, float dt) {
    return VaultPositionCommit(actor, nativeTarget, replacement, dt);
}

// B420 6EADF9: the Soldier integrator has prepared the world position.
// EAX is the physics vtable, ECX is the physics node, and the first stack
// argument is the target vector. The original position setter pops that vector.
extern "C" __declspec(naked) void VaultMovementPositionHook() {
    __asm {
        fstp st(0)
        cmp dword ptr [vaultMovementPhysics], ecx
        jne original
        mov edx, [ecx+10h]
        cmp dword ptr [vaultMovementOwner], edx
        jne original

        push ecx
        sub esp, 0ch
        mov eax, esp
        mov ecx, edx                // actor owned by this physics node
        mov edx, [esp+14h]           // original target
        push dword ptr [esp+5ch]     // dt passed to 6EABD0
        push eax                    // replacement vector on the hook stack
        call VaultMovementTarget

        mov ecx, [esp+0ch]
        mov edx, [ecx]
        push eax
        call dword ptr [edx+48h]
        add esp, 10h
        ret 4

    original:
        jmp dword ptr [eax+48h]
    }
}
