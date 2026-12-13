; OFFLINE, UNLINKED ABI FIXTURE. No installer, addresses or deployable hooks.
; MASM x86 only. Windows /MT caller must be nonthrowing, bounded and allocation-free.
.686p
.xmm
.model flat, C
option casemap:none
EXTERN ObserveEntry:PROC
EXTERN ObserveExit:PROC
EXTERN ObserveDraw:PROC
EXTERN ContinueEntry:DWORD
EXTERN ContinueSibling:DWORD
EXTERN ContinueEpilogue:DWORD
EXTERN ContinueDrawEnd:DWORD
PUBLIC FixtureEntry, FixtureExit, FixtureDraw

; Frame points to pushad layout: EDI,ESI,EBP,savedESP,EBX,EDX,ECX,EAX,EFLAGS.
; savedESP is ESP after pushfd; original seam ESP = savedESP+4.
; FXSAVE covers XMM0-7, x87 registers, FCW/FSW/abridged FTW and MXCSR.
; The 512-byte image is 16-aligned. Saved stack pointer is outside that image.
; Callback runs with empty x87 stack, default masked MXCSR and DF=0.
; Faults/SEH/nonlocal exits inside callback are forbidden by this fixture ABI.
OBSERVE MACRO callback
    pushfd
    pushad
    mov eax, esp
    sub esp, 528
    and esp, -16
    mov DWORD PTR [esp+512], eax
    fxsave [esp]
    fninit
    mov DWORD PTR [esp+516], 01f80h
    ldmxcsr DWORD PTR [esp+516]
    cld
    push eax
    call callback
    add esp, 4
    fxrstor [esp]
    mov esp, DWORD PTR [esp+512]
    popad
    popfd
ENDM

.code
FixtureEntry PROC
    OBSERVE ObserveEntry
    ; Native overwritten bytes at EXE VA82D386, exactly once.
    mov edx, DWORD PTR [esi]
    push ebx
    mov ecx, esi
    jmp DWORD PTR [ContinueEntry] ; module base + 42D38Bh
FixtureEntry ENDP

FixtureExit PROC
    OBSERVE ObserveExit
    ; Original conditional branch must be evaluated AFTER restoring callback state.
    cmp DWORD PTR [esi+4], 0
    je EmptySibling
    jmp DWORD PTR [ContinueSibling] ; module base + 42D40Ah
EmptySibling:
    jmp DWORD PTR [ContinueEpilogue] ; module base + 42D420h
FixtureExit ENDP

FixtureDraw PROC
    OBSERVE ObserveDraw
    ; NO APPLY. Replay the WHOLE native draw 57F9..580E, not merely stolen 6B.
    ; Native virtual+144h DrawPrimitive is COM stdcall; callee removes 16B.
    mov edx, DWORD PTR [ebp+10h]
    mov eax, DWORD PTR [esi+0ch]
    mov ecx, DWORD PTR [eax]
    push edi
    push edx
    mov edx, DWORD PTR [ebp+0ch]
    push edx
    push eax
    call DWORD PTR [ecx+144h]
    ; EAX HRESULT, flags and volatile regs are native call output: do NOT restore
    ; a pre-draw snapshot here. EDI/ESI and ESP are preserved by COM stdcall.
    jmp DWORD PTR [ContinueDrawEnd] ; module base + 580Eh (native accounting)
FixtureDraw ENDP
END
