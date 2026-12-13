; Corrective experimental stubs. Link only with independently gated installer.
; MASM x86 only. Windows /MT caller must be nonthrowing, bounded and allocation-free.
.686p
.xmm
.model flat, C
option casemap:none
EXTERN ObserveSplitEntry:PROC, ObserveSplitExit:PROC
EXTERN ContinueSplitEntry:DWORD, ContinueSplitExit:DWORD
PUBLIC HudSplitEntry,HudSplitExit
EXTERN ObserveEntry:PROC
EXTERN ObserveExit:PROC
EXTERN ObserveDraw:PROC
EXTERN ObserveFast:PROC, ObserveSlow:PROC, ObserveUpload:PROC
EXTERN ContinueSlow:DWORD, ContinueUploadNull:DWORD, ContinueUploadCopy:DWORD
EXTERN ContinueEntry:DWORD
EXTERN ContinueSibling:DWORD
EXTERN ContinueEpilogue:DWORD
EXTERN ContinueDrawEnd:DWORD
EXTERN HudStubActive:DWORD
PUBLIC HudEntry, HudExit, HudDraw, HudFast, HudSlow, HudUpload, HudStubCodeBegin, HudStubCodeEnd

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
    lock inc DWORD PTR [HudStubActive]
    push eax
    call callback
    add esp, 4
    fxrstor [esp]
    mov esp, DWORD PTR [esp+512]
    popad
    popfd
ENDM

.code
HudStubCodeBegin LABEL BYTE
HudSplitEntry PROC
    OBSERVE ObserveSplitEntry
    mov edx,DWORD PTR [ebp+10h]
    mov ecx,DWORD PTR [esi+8]
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    jmp DWORD PTR [ContinueSplitEntry]
HudSplitEntry ENDP
HudSplitExit PROC
    OBSERVE ObserveSplitExit
    mov eax,DWORD PTR [ebp+10h]
    mov ecx,DWORD PTR [ebp+0ch]
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    jmp DWORD PTR [ContinueSplitExit]
HudSplitExit ENDP
HudEntry PROC
    OBSERVE ObserveEntry
    ; Native overwritten bytes at EXE VA82D386, exactly once.
    mov edx, DWORD PTR [esi]
    push ebx
    mov ecx, esi
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    jmp DWORD PTR [ContinueEntry] ; module base + 42D38Bh
HudEntry ENDP

HudExit PROC
    OBSERVE ObserveExit
    ; Original conditional branch must be evaluated AFTER restoring callback state.
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    cmp DWORD PTR [esi+4], 0
    je EmptySibling
    jmp DWORD PTR [ContinueSibling] ; module base + 42D40Ah
EmptySibling:
    jmp DWORD PTR [ContinueEpilogue] ; module base + 42D420h
HudExit ENDP

HudDraw PROC
    ; ObserveDraw returns 0 only when native fallback is safe; any nonzero
    ; result is handled and writes the HRESULT into mutable saved frame EAX.
    ; Select path BEFORE POPFD: outcome tests must not damage native flags.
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
    lock inc DWORD PTR [HudStubActive]
    push eax
    call ObserveDraw
    add esp, 4
    mov DWORD PTR [esp+520], eax
    cmp DWORD PTR [esp+520], 0
    je DrawNativeRestore
    fxrstor [esp]
    mov esp, DWORD PTR [esp+512]
    popad
    popfd
    jmp DrawFinished
DrawNativeRestore:
    fxrstor [esp]
    mov esp, DWORD PTR [esp+512]
    popad
    popfd
    ; Safe native fallback: replay native 57F9..580E exactly once.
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
DrawFinished:
    ; EAX HRESULT, flags and volatile regs are native call output: do NOT restore
    ; a pre-draw snapshot here. EDI/ESI and ESP are preserved by COM stdcall.
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    jmp DWORD PTR [ContinueDrawEnd] ; module base + 580Eh (native accounting)
HudDraw ENDP
; Completed fast +6 packet. Caller EBX/ESI/EDI already restored natively.
; Callback reads quad via saved EBP-14h, packet via saved EAX.
HudFast PROC
    OBSERVE ObserveFast
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    mov esp, ebp
    pop ebp
    ret 18h
HudFast ENDP

; The native ADD commits the completed triangle BEFORE observing it.
; Final SUB provides the flags for the original near JNE at 8CFA1.
HudSlow PROC
    add DWORD PTR [edx+60h], edi
    OBSERVE ObserveSlow
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    sub esi, 1
    jmp DWORD PTR [ContinueSlow]
HudSlow ENDP

; Re-encode the stolen short JE against a local label; never copy its old rel8.
HudUpload PROC
    OBSERVE ObserveUpload
    pushfd
    lock dec DWORD PTR [HudStubActive]
    popfd
    cmp eax, edi
    je UploadNull
    mov edx, DWORD PTR [ebx+60h]
    jmp DWORD PTR [ContinueUploadCopy]
UploadNull:
    jmp DWORD PTR [ContinueUploadNull]
HudUpload ENDP
HudStubCodeEnd LABEL BYTE
END
