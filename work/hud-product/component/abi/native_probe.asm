; Native x86 NON-GAME harness for live_stubs.asm. Compile only unless separately
; authorized to run this isolated executable. No hooks, injection or game imports.
.686p
.xmm
.model flat,C
option casemap:none
ASSUME FS:NOTHING ; Windows x86 TEB LastError fixture reads/writes fs:[34h].
EXTERN HudSplitEntry:PROC,HudSplitExit:PROC
EXTERN SplitEntryCalls:DWORD,SplitExitCalls:DWORD
PUBLIC ObserveSplitEntry,ObserveSplitExit
EXTERN HudEntry:PROC, HudExit:PROC, HudDraw:PROC, HudFast:PROC, HudSlow:PROC, HudUpload:PROC
EXTERN Quad:DWORD, FastCalls:DWORD, SlowCalls:DWORD, UploadCalls:DWORD, BranchTaken:DWORD, ObserverOK:DWORD
EXTERN ProbeOutcome:DWORD, CorrectiveCalls:DWORD, AccountingCalls:DWORD, LastErrorAfter:DWORD
EXTERN ProbeKind:DWORD, ProbeResidue:DWORD, HarnessStack:DWORD
EXTERN FakeStack:BYTE, Node:DWORD, Renderer:DWORD
EXTERN HarnessFx:BYTE, BeforeFx:BYTE, AfterFx:BYTE, DrawFx:BYTE
EXTERN BeforeRegs:DWORD, AfterRegs:DWORD, SeedXmm:BYTE
EXTERN SeedControl:WORD, SeedMxcsr:DWORD, CleanMxcsr:DWORD
EXTERN EntryCalls:DWORD, ExitCalls:DWORD, DrawCalls:DWORD, NativeCalls:DWORD
EXTERN DrawArgsOK:DWORD, FakeDevice:DWORD, HudStubActive:DWORD
PUBLIC ProbeCase, FinishEntry, FinishSibling, FinishEpilogue, FinishDraw
PUBLIC ObserveEntry, ObserveExit, ObserveDraw, ObserveFast, ObserveSlow, ObserveUpload, MockDraw
PUBLIC FinishFast, FinishSlow, FinishUploadNull, FinishUploadCopy

CAPTURE MACRO destination
    pushfd
    pushad
    mov eax, DWORD PTR [esp]
    mov DWORD PTR [destination],eax
    mov eax, DWORD PTR [esp+4]
    mov DWORD PTR [destination+4],eax
    mov eax, DWORD PTR [esp+8]
    mov DWORD PTR [destination+8],eax
    mov eax, DWORD PTR [esp+12]
    mov DWORD PTR [destination+12],eax
    mov eax, DWORD PTR [esp+16]
    mov DWORD PTR [destination+16],eax
    mov eax, DWORD PTR [esp+20]
    mov DWORD PTR [destination+20],eax
    mov eax, DWORD PTR [esp+24]
    mov DWORD PTR [destination+24],eax
    mov eax, DWORD PTR [esp+28]
    mov DWORD PTR [destination+28],eax
    mov eax, DWORD PTR [esp+32]
    mov DWORD PTR [destination+32],eax
    popad
    popfd
ENDM
.code
ProbeCase PROC
    pushfd
    pushad
    mov DWORD PTR [HarnessStack],esp
    fxsave [HarnessFx]
    lea ebp,FakeStack+3072
    add ebp,DWORD PTR [ProbeResidue]
    mov DWORD PTR [ebp+0ch],4 ; native primitive type
    mov DWORD PTR [ebp+10h],13 ; native start vertex
    mov DWORD PTR [ebp],012341234h
    mov DWORD PTR [ebp+4],OFFSET FinishFast
    lea eax,Quad
    mov DWORD PTR [ebp-14h],eax
    lea esi,Node
    mov eax,DWORD PTR [ProbeKind]
    cmp eax,0
    je SetupEntry
    cmp eax,4
    jae SetupBatch
    cmp eax,3
    je SetupDraw
    lea esp,[ebp-3ch]
    jmp Seed
SetupBatch:
    lea esp,[ebp-1ch]
    jmp Seed
SetupEntry:
    lea esp,[ebp-4ch]
    jmp Seed
SetupDraw:
    lea esi,Renderer
    lea esp,[ebp-8]
Seed:
    fninit
    fldcw WORD PTR [SeedControl]
    fld1
    fldz
    fldpi
    ldmxcsr DWORD PTR [SeedMxcsr]
    movdqu xmm0,XMMWORD PTR [SeedXmm]
    movdqu xmm1,XMMWORD PTR [SeedXmm+16]
    movdqu xmm2,XMMWORD PTR [SeedXmm+32]
    movdqu xmm3,XMMWORD PTR [SeedXmm+48]
    movdqu xmm4,XMMWORD PTR [SeedXmm+64]
    movdqu xmm5,XMMWORD PTR [SeedXmm+80]
    movdqu xmm6,XMMWORD PTR [SeedXmm+96]
    movdqu xmm7,XMMWORD PTR [SeedXmm+112]
    ; Select destination before final flags/register seeding.
    cmp DWORD PTR [ProbeKind],4
    jae BatchCase
    cmp DWORD PTR [ProbeKind],0
    je EnterCase
    cmp DWORD PTR [ProbeKind],3
    je DrawCase
    mov eax,011111111h
    mov ebx,022222222h
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,7
    push 0cd7h ; DF and arithmetic status bits seeded; ring3 IF unchanged
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudExit
EnterCase:
    mov eax,011111111h
    mov ebx,022222222h
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,7
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudEntry
DrawCase:
    mov eax,011111111h
    mov ebx,022222222h
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,7
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudDraw
BatchCase:
    cmp DWORD PTR [ProbeKind],9
    jae SplitCase
    cmp DWORD PTR [ProbeKind],4
    je FastCase
    cmp DWORD PTR [ProbeKind],6
    jbe SlowCase
    lea ebx,Quad
    mov eax,0
    cmp DWORD PTR [ProbeKind],7
    je UploadSeed
    mov eax,011111111h
UploadSeed:
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,0
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudUpload
SlowCase:
    lea eax,Quad+64h
    lea edx,Quad
    mov edi,3
    mov esi,2
    cmp DWORD PTR [ProbeKind],5
    je SlowSeed
    mov esi,1
SlowSeed:
    mov ebx,022222222h
    mov ecx,033333333h
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudSlow
FastCase:
    lea eax,Quad+64h
    mov ebx,022222222h
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,7
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudFast
SplitCase:
    mov eax,011111111h
    mov ebx,022222222h
    mov ecx,033333333h
    mov edx,044444444h
    mov edi,7
    cmp DWORD PTR [ProbeKind],9
    je SplitEnterSeed
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudSplitExit
SplitEnterSeed:
    push 0cd7h
    popfd
    CAPTURE BeforeRegs
    fxsave [BeforeFx]
    jmp HudSplitEntry
ProbeCase ENDP

; Mock observers deliberately violate callee-saved register conventions to
; stress the assembly restore; they never use CRT, heap, SEH or native objects.
ObserveSplitEntry PROC
 inc DWORD PTR [SplitEntryCalls]
 jmp Smash
ObserveSplitEntry ENDP
ObserveSplitExit PROC
 inc DWORD PTR [SplitExitCalls]
 jmp Smash
ObserveSplitExit ENDP
ObserveEntry PROC
    inc DWORD PTR [EntryCalls]
    jmp Smash
ObserveEntry ENDP
ObserveExit PROC
    inc DWORD PTR [ExitCalls]
    jmp Smash
ObserveExit ENDP
ObserveDraw PROC
    inc DWORD PTR [DrawCalls]
    ; Same GetLastError/SetLastError boundary as production C++ wrapper.
    ; Offset 34h is x86 TEB LastErrorValue; no OS/CRT call with dirty DF.
    mov eax,DWORD PTR fs:[34h]
    push eax
    mov ecx,DWORD PTR [esp+8]
    cmp DWORD PTR [ProbeOutcome],0
    je OutcomeFrameReady
    mov DWORD PTR [ecx+28],08876086ch
    cmp DWORD PTR [ProbeOutcome],1
    jne NotSubmittedSuccess
    mov DWORD PTR [ecx+28],0
NotSubmittedSuccess:
    cmp DWORD PTR [ProbeOutcome],3
    ja OutcomeFrameReady
CountCorrective:
    inc DWORD PTR [CorrectiveCalls]
OutcomeFrameReady:
    mov DWORD PTR fs:[34h],0bad0bad0h
    call Smash
    pop eax
    mov DWORD PTR fs:[34h],eax
    mov eax,DWORD PTR [ProbeOutcome]
    ret
ObserveDraw ENDP
; Validate callback frame, DF=0, masked clean control state before smashing.
ObserveFast PROC
    inc DWORD PTR [FastCalls]
    mov eax,DWORD PTR [esp+4]
    mov ecx,DWORD PTR [eax+8]
    lea edx,Quad
    cmp DWORD PTR [ecx-14h],edx
    jne ObserverBad
    lea edx,Quad+64h
    cmp DWORD PTR [eax+28],edx
    jne ObserverBad
    jmp BatchObserver
ObserveFast ENDP
ObserveSlow PROC
    inc DWORD PTR [SlowCalls]
    cmp DWORD PTR [Quad+60h],3
    jne ObserverBad
    mov eax,DWORD PTR [esp+4]
    cmp DWORD PTR [eax],3
    jne ObserverBad
    jmp BatchObserver
ObserveSlow ENDP
ObserveUpload PROC
    inc DWORD PTR [UploadCalls]
    mov eax,DWORD PTR [esp+4]
    cmp DWORD PTR [eax],0
    jne ObserverBad
    jmp BatchObserver
ObserveUpload ENDP
BatchObserver:
    fxsave [DrawFx]
    pushfd
    pop eax
    test eax,400h
    jnz ObserverBad
    cmp WORD PTR [DrawFx],037fh
    jne ObserverBad
    cmp WORD PTR [DrawFx+2],0
    jne ObserverBad
    cmp BYTE PTR [DrawFx+4],0
    jne ObserverBad
    cmp DWORD PTR [DrawFx+24],01f80h
    jne ObserverBad
    cmp DWORD PTR [HudStubActive],1
    jne ObserverBad
    mov DWORD PTR [ObserverOK],1
    jmp Smash
ObserverBad:
    mov DWORD PTR [ObserverOK],0
Smash:
    fninit
    fld1
    fld1
    ldmxcsr DWORD PTR [CleanMxcsr]
    pxor xmm0,xmm0
    pxor xmm1,xmm1
    pxor xmm2,xmm2
    pxor xmm3,xmm3
    pxor xmm4,xmm4
    pxor xmm5,xmm5
    pxor xmm6,xmm6
    pxor xmm7,xmm7
    mov eax,0aaaaaaaaH
    mov ebx,0bbbbbbbbH
    mov ecx,0ccccccccH
    mov edx,0ddddddddH
    mov esi,0eeeeeeeeH
    mov edi,0ffffffffH
    mov ebp,012345678H
    push 202h
    popfd
    ret

MockDraw PROC
    ; Native COM stdcall with four args, including explicit this.
    fxsave [DrawFx]
    inc DWORD PTR [NativeCalls]
    mov DWORD PTR [DrawArgsOK],0
    lea eax,FakeDevice
    cmp DWORD PTR [esp+4],eax
    jne BadArgs
    cmp DWORD PTR [esp+8],4
    jne BadArgs
    cmp DWORD PTR [esp+12],13
    jne BadArgs
    cmp DWORD PTR [esp+16],7
    jne BadArgs
    mov DWORD PTR [DrawArgsOK],1
BadArgs:
    mov DWORD PTR fs:[34h],0face1234h ; native fallback owns native LastError output
    mov eax,08876086ch ; failing HRESULT must survive the seam continuation
    mov ecx,0dead0033h
    mov edx,0dead0022h
    push 0c93h
    popfd
    ret 16
MockDraw ENDP

FinishEntry PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    jmp Finish
FinishEntry ENDP
FinishSibling PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [Node+8],1
    jmp Finish
FinishSibling ENDP
FinishEpilogue PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [Node+8],2
    jmp Finish
FinishEpilogue ENDP
FinishDraw PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    inc DWORD PTR [AccountingCalls]
    mov eax,DWORD PTR fs:[34h]
    mov DWORD PTR [LastErrorAfter],eax
    jmp Finish
FinishDraw ENDP
; Slow continuation starts with native JNE: no instruction may change SUB flags.
FinishSlow PROC
    jne SlowLoopTaken
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [BranchTaken],0
    jmp Finish
SlowLoopTaken:
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [BranchTaken],1
    jmp Finish
FinishSlow ENDP
FinishFast PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    jmp Finish
FinishFast ENDP
FinishUploadNull PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [BranchTaken],0
    jmp Finish
FinishUploadNull ENDP
FinishUploadCopy PROC
    CAPTURE AfterRegs
    fxsave [AfterFx]
    mov DWORD PTR [BranchTaken],1
    jmp Finish
FinishUploadCopy ENDP
Finish:
    mov esp,DWORD PTR [HarnessStack]
    fxrstor [HarnessFx]
    popad
    popfd
    ret
END
