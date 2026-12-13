// B420 BYTE/STATIC: Emitter update 647DF0 is virtual+AC, callee ret8.
// At 647E00 EDI is this; flags still belong to TEST [EBP+0C],4.
// Native 648964 is the existing pre-emission return (no FP pushes yet).
// A retired descendant can remain in this update batch until manager drain.
// Traveler retirement must not let that Emitter create another owned child.
extern "C" __declspec(dllexport) U CustomKitP349TravelerExpiredEmitterSkips=0;
extern "C" __declspec(dllexport,naked) void CustomKitP349TravelerEmitterUpdateHook(){__asm{
 jnz NativeSkip
 pushfd
 cmp dword ptr [CustomKitP349Enabled],0
 je NativeUpdate
 cmp byte ptr [ProgressionConfiguredEnabled],0
 je NativeUpdate
 cmp dword ptr [ProgressionRuleKind],0
 je NativeUpdate
 cmp byte ptr [edi+013dh],0
 je NativeUpdate
 inc dword ptr [CustomKitP349TravelerExpiredEmitterSkips]
 popfd
 NativeSkip:
 push 0648964h
 ret
 NativeUpdate:
 popfd
 push 0647e06h
 ret
}}
