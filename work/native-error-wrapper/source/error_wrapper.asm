.386
.model flat
option casemap:none

; Relocation-free blob. EBX is the runtime address of BlobStart; all API slots
; are addressed by their verified BF2 image RVA relative to this blob's RVA.
BLOB_RVA EQU 071ae0fh
IAT_THREAD EQU 047f104h-BLOB_RVA
IAT_MODULE EQU 047f148h-BLOB_RVA
IAT_PROC EQU 047f14ch-BLOB_RVA
IAT_PID EQU 047f154h-BLOB_RVA
IAT_MESSAGE EQU 047f878h-BLOB_RVA
IAT_SHOW EQU 047f880h-BLOB_RVA

.code
PUBLIC _BlobStart
PUBLIC _BlobEnd
PUBLIC _EnumCallback
_BlobStart:
    pushfd
    pushad
    cld
    sub esp,48
    mov edi,esp
    call GetPc
GetPc:
    pop ebx
    sub ebx,GetPc-_BlobStart
    mov [edi],ebx
    call dword ptr [ebx+IAT_PID]
    mov [edi+4],eax
    lea eax,[ebx+(User32Name-_BlobStart)]
    push eax
    call dword ptr [ebx+IAT_MODULE]
    test eax,eax
    jz Finish
    mov ebp,eax
    lea esi,[ebx+(ProcNames-_BlobStart)]
    mov dword ptr [edi+36],8
ResolveNext:
    push esi
    push ebp
    call dword ptr [ebx+IAT_PROC]
    test eax,eax
    jz Finish
    mov ecx,[edi+36]
    mov [edi+ecx],eax
    add byte ptr [edi+36],4
SkipName:
    lodsb
    test al,al
    jnz SkipName
    cmp byte ptr [esi],0
    jne ResolveNext
    xor eax,eax
    mov [edi+36],eax
    mov [edi+40],eax
    push edi
    lea eax,[ebx+(_EnumCallback-_BlobStart)]
    push eax
    call dword ptr [edi+8]
    mov esi,[edi+36]
    test esi,esi
    jz Finish
    call dword ptr [ebx+IAT_THREAD]
    mov ecx,11
    cmp eax,[edi+44]
    jne OtherThread
    mov cl,6
OtherThread:
    push ecx
    push esi
    call dword ptr [ebx+IAT_SHOW]
Finish:
    ; Replace only the saved volatile EAX with the original MessageBoxA target.
    ; The tail call receives exactly the entry return address and four args.
    mov eax,[ebx+IAT_MESSAGE]
    mov [edi+76],eax
    add esp,48
    popad
    popfd
    jmp eax

; BOOL __stdcall cb(HWND, LPARAM). Only select the largest eligible primary
; window; ShowWindow happens after EnumWindows returns, avoiding enumeration
; while window activation/size callbacks are running.
_EnumCallback:
    push ebp
    mov ebp,esp
    push ebx
    push esi
    push edi
    sub esp,24
    mov ebx,[ebp+8]
    mov edi,[ebp+12]
    lea eax,[ebp-16]
    push eax
    push ebx
    call dword ptr [edi+12]
    mov esi,eax
    mov eax,[ebp-16]
    cmp eax,[edi+4]
    jne NextWindow
    push ebx
    call dword ptr [edi+16]
    test eax,eax
    jz NextWindow
    push 4
    push ebx
    call dword ptr [edi+24]
    test eax,eax
    jnz NextWindow
    push -20
    push ebx
    call dword ptr [edi+32]
    test al,80h
    jnz NextWindow
    push 8
    lea eax,[ebp-20]
    push eax
    push ebx
    call dword ptr [edi+20]
    test eax,eax
    jz NextWindow
    cmp eax,6
    jne ReadRect
    cmp dword ptr [ebp-20],37323323h
    jne ReadRect
    cmp word ptr [ebp-16],3037h
    je NextWindow
ReadRect:
    lea eax,[ebp-36]
    push eax
    push ebx
    call dword ptr [edi+28]
    test eax,eax
    jz NextWindow
    mov eax,[ebp-28]
    sub eax,[ebp-36]
    cmp eax,320
    jl NextWindow
    mov ecx,[ebp-24]
    sub ecx,[ebp-32]
    cmp ecx,200
    jl NextWindow
    imul eax,ecx
    cmp eax,[edi+40]
    jbe NextWindow
    mov [edi+40],eax
    mov [edi+36],ebx
    mov [edi+44],esi
NextWindow:
    add esp,24
    pop edi
    pop esi
    pop ebx
    pop ebp
    mov eax,1
    ret 8

User32Name db 'user32.dll',0
ProcNames db 'EnumWindows',0
          db 'GetWindowThreadProcessId',0
          db 'IsWindowVisible',0
          db 'GetClassNameA',0
          db 'GetWindow',0
          db 'GetWindowRect',0
          db 'GetWindowLongA',0,0
_BlobEnd:
END
