#pragma once
#include <windows.h>
// Cdecl callbacks receive saved pushad frame (not raw seam ESP).
struct HudSavedFrame { DWORD edi,esi,ebp,savedEsp,ebx,edx,ecx,eax,eflags; };
extern "C" {
extern volatile LONG HudStubActive;
extern DWORD ContinueEntry, ContinueSibling, ContinueEpilogue, ContinueDrawEnd;
void __cdecl ObserveEntry(const HudSavedFrame*);
void __cdecl ObserveExit(const HudSavedFrame*);
// 0 = native fallback; nonzero = handled, HRESULT in mutable frame->eax.
DWORD __cdecl ObserveDraw(HudSavedFrame*);
void __cdecl ObserveFast(const HudSavedFrame*);
void __cdecl ObserveSlow(const HudSavedFrame*);
void __cdecl ObserveUpload(const HudSavedFrame*);
extern DWORD ContinueSlow, ContinueUploadNull, ContinueUploadCopy;
void HudEntry(); void HudExit(); void HudDraw();
extern DWORD ContinueSplitEntry,ContinueSplitExit;
void HudSplitEntry(); void HudSplitExit();
void HudFast(); void HudSlow(); void HudUpload();
extern unsigned char HudStubCodeBegin, HudStubCodeEnd;
}
// ObserveEntry/Exit: node=f->esi. ObserveDraw: caller=*(DWORD*)(f->ebp+4).
// All native reads must be SEH-guarded by callbacks; don't unwind through MASM.
// Installer fills immutable module bases and continuation addresses while idle.
// Removal requires gate-off, zero HudStubActive, then freeze + PC exclusions for
// ALL DLL executable ranges as well as all stolen seam ranges. Counter decrement
// precedes stub tail jump; testing the counter alone does NOT close that race.
