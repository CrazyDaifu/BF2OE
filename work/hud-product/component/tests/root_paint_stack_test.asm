.686p
.model flat, C
option casemap:none
EXTERN FixtureCapture:PROC
PUBLIC FixturePaint,FixtureRoot,FixtureReturn
.code
; Same EBP frame, save and five argument construction as BF2 System::paint.
FixturePaint PROC
 push ebp
 mov ebp,esp
 sub esp,1ch
 push esi
 mov esi,[ebp+12]
 mov ecx,[ebp+8]
 xor eax,eax
 push edi
 lea edi,[ebp-1ch]
 push edi
 push eax
 lea eax,[esi+4]
 push eax
 lea eax,[esi+28h]
 push eax
 mov edx,[ecx]
 push esi
 call DWORD PTR [edx+54h]
FixtureReturn LABEL BYTE
 pop edi
 pop esi
 mov esp,ebp
 pop ebp
 ret
FixturePaint ENDP
FixtureRoot PROC
 push ebp
 mov ebp,esp
 push esi
 mov esi,ecx
 push DWORD PTR [ebp+8]
 push esi
 call FixtureCapture
 add esp,8
 pop esi
 pop ebp
 ret 14h
FixtureRoot ENDP
END
