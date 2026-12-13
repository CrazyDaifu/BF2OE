// B420 83ADB0: avoid one native frame per identical +4 next-chain node.
// The node's +8 serializer still completes before its +4 next is read.
// Unknown virtual overrides retain the original call and return path.
extern "C" __declspec(dllexport) __declspec(naked) void CleanupNextIterativeHook()
{
    __asm {
        mov ecx, dword ptr [esi+4]
        mov eax, dword ptr [ecx]
        pushfd
        cmp dword ptr [eax+38h], 0083ADB0h
        jne original_override
        popfd
        // Balance the original 83ADC0 PUSH EDI before the next original body.
        pop edi
        mov esi, ecx
        push 0083ADB9h
        ret
    original_override:
        popfd
        push 0083ADF1h
        ret
    }
}
