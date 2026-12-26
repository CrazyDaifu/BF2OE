; AIDLL x86. The builder supplies the RVAs in the generated image_layout.inc.
.686p
.xmm
.model flat
option casemap:none
include image_layout.inc

.code
payload_start:

; int __cdecl BF2OEConfigureBotTrajectoryV1(unsigned enabled)
configure:
    mov eax, [esp+4]
    cmp eax, 1
    ja config_reject
    jne config_store

    ; The admission check reads ST(0) through FXSAVE. Keep the feature off
    ; on machines without FXSR and SSE (Windows saves this state for SSE).
    push ebx
    mov eax, 1
    cpuid
    pop ebx
    and edx, 03000000h
    cmp edx, 03000000h
    jne config_reject
    mov eax, 1
config_store:
    call config_pc
config_pc:
    pop edx
    mov [edx + STATE_RVA - (CODE_RVA + (config_pc - payload_start))], eax
    mov eax, 1
    ret
config_reject:
    xor eax, eax
    ret

    db (HOOK_OFFSET - ($ - payload_start)) dup (0cch)

; Enter after the original timer call, speed classification and first duration
; check. EDI is the integrator, ESI is the displacement, BL selects drag.
; ST(0) still holds the unmodified timer return value.
integrate_height:
    pushfd
    push eax
    push edx
    call hook_pc
hook_pc:
    pop edx
    cmp dword ptr [edx + STATE_RVA - (CODE_RVA + (hook_pc - payload_start))], 1
    jne original_loop
    lea eax, [edx + CALLER_RVA - (CODE_RVA + (hook_pc - payload_start))]
    cmp [ebp+4], eax
    jne original_loop

    cmp dword ptr [ebp+10h], 0        ; Initial Z must be positive zero.
    jne original_loop
    cmp dword ptr [edi], 0           ; Positive zero drag.
    je check_inputs
    cmp dword ptr [edi], 35800000h   ; Linear drag in [2^-20, 1].
    jb original_loop
    cmp dword ptr [edi], 3f800000h
    ja original_loop
    test bl, bl
    jnz original_loop

check_inputs:
    ; Keep omitted X arithmetic away from overflow, underflow and denormals.
    mov eax, [ebp+8]
    and eax, 7fffffffh
    cmp eax, 3b800000h               ; abs(X velocity) >= 1/256.
    jb original_loop
    cmp eax, 45000000h               ; abs(X velocity) <= 2048.
    ja original_loop
    mov eax, [ebp+14h]
    cmp eax, 39800000h               ; Duration >= 1/4096.
    jb original_loop
    cmp eax, 40800000h               ; Duration <= 4.
    ja original_loop
    mov eax, [edi+8]
    and eax, 7fffffffh
    cmp eax, 44000000h               ; abs(gravity) <= 512.
    ja original_loop
    mov eax, [ebp+0ch]
    and eax, 7fffffffh
    cmp eax, 45000000h               ; abs(Y velocity) <= 2048.
    ja original_loop

    ; Snapshot without narrowing dt or changing x87 control, status, tags,
    ; stack or MXCSR. The aligned scratch frame is below all original locals.
    push ecx
    mov ecx, esp
    sub esp, 527
    and esp, -16
    fxsave [esp]
    mov eax, [esp]                  ; Low word FCW, high word FSW.
    and eax, 0c3fh                  ; All exceptions masked, round to nearest.
    cmp eax, 003fh
    jne snapshot_rejected
    movzx eax, word ptr [esp]
    and eax, 0300h
    cmp eax, 0100h                  ; Reserved precision-control value.
    je snapshot_rejected
    movzx eax, word ptr [esp+2]
    test eax, 0020h                  ; PE already set by the original path.
    jz snapshot_rejected
    push ecx
    mov ecx, eax
    shr ecx, 11
    and ecx, 7                      ; Logical ST(0) corresponds to TOP.
    mov eax, 1
    shl eax, cl
    pop ecx
    cmp al, [esp+4]                 ; No other x87 stack register is live.
    jne snapshot_rejected

    ; The three finite doubles share a significand as exact extended values.
    cmp dword ptr [esp+32], 88888800h
    jne snapshot_rejected
    cmp dword ptr [esp+36], 88888888h
    jne snapshot_rejected
    movzx eax, word ptr [esp+40]
    sub eax, 3ff9h                  ; 1/60, 1/30, 1/15.
    cmp eax, 2
    ja snapshot_rejected
    mov esp, ecx
    pop ecx
    lea edx, [edx + HALF_RVA - (CODE_RVA + (hook_pc - payload_start))]
    add esp, 4                      ; EDX is now the address of native 0.5.
    pop eax
    popfd

height_step:
    ; Keep the original truncation check, including the exact last partial step.
    fld dword ptr [ebp+14h]
    fcomp st(1)
    fnstsw ax
    test ah, 5
    jp step_selected
    fstp st(0)
    fld dword ptr [ebp+14h]

step_selected:
    fld dword ptr [edi+8]
    fmul st(0), st(1)
    fstp dword ptr [ebp-20h]
    fld dword ptr [ebp+0ch]
    cmp dword ptr [edi], 0
    je apply_gravity
    fmul dword ptr [edi]
    fstp dword ptr [ebp-14h]
    fld dword ptr [ebp-14h]
    fmul st(0), st(1)
    fstp dword ptr [ebp-8]
    fld dword ptr [ebp+0ch]
    fsub dword ptr [ebp-8]
    fstp dword ptr [ebp-38h]
    fld dword ptr [ebp-38h]

apply_gravity:
    fadd dword ptr [ebp-20h]
    fld st(0)
    fadd dword ptr [ebp+0ch]
    fmul dword ptr [edx]
    fmul st(0), st(2)
    fstp dword ptr [ebp-2ch]
    fld dword ptr [ebp-2ch]
    fadd dword ptr [esi+4]
    fstp dword ptr [esi+4]
    fstp dword ptr [ebp+0ch]
    fld dword ptr [ebp+14h]
    fsub st(0), st(1)
    fst dword ptr [ebp+14h]
    fcomp dword ptr [edx + ZERO_RVA - HALF_RVA]
    fnstsw ax
    test ah, 41h
    je height_step

    ; Join the original epilogue, which discards dt and returns to the
    ; established Y-only consumer.
    db 0e9h
    dd FINISH_RVA - (CODE_RVA + ($ - payload_start) + 4)

snapshot_rejected:
    mov esp, ecx
    pop ecx
original_loop:
    pop edx
    pop eax
    popfd
    db 0e9h
    dd NATIVE_RVA - (CODE_RVA + ($ - payload_start) + 4)

end
