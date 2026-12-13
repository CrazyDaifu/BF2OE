// N18 targeted capture for the two matched 71ED2B native assertions. The
// native predicate executes exactly once and its original branch/assert remain.
extern "C" __declspec(dllexport) void __cdecl CustomKitP349RecordBadAttach(U parent,U child,U caller){
 if(!CustomKitP349Enabled||!TravelerLogArmed||!ProgressionConfiguredEnabled||!ProgressionRuleKind)return;
 // Both pointers are the current CommonObject attach arguments. Native code
 // has already read their template fields and called this parent's predicate.
 // Do not inspect historical Kit/aux objects from the previous transaction.
 TravelerLastLog.badParent=TravelerObserve(parent);TravelerLastLog.badChild=TravelerObserve(child);TravelerLastLog.attachCaller=caller;
 TravelerLogPhase("native_attach_assert",0,0);
}
extern "C" __declspec(dllexport,naked) void CustomKitP349TravelerParentProbe(){__asm{
 mov edx,dword ptr [edi]
 mov ecx,edi
 call dword ptr [edx+038h]
 pushfd
 test al,al
 jz ContinueNative
 pushad
 mov ebx,esp
 sub esp,528
 and esp,0fffffff0h
 fxsave [esp]
 push dword ptr [ebp+4]
 push esi
 push edi
 call CustomKitP349RecordBadAttach
 add esp,12
 fxrstor [esp]
 mov esp,ebx
 popad
 ContinueNative:
 popfd
 push 071ed27h
 ret
}}
