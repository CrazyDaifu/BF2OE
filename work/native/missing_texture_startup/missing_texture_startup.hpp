#pragma once
#include "../missing_texture/missing_texture_runtime.hpp"
#include "../../../lens-mvp/source/lens_mvp.hpp"
#include "../action_core/RendererImageContract.hpp"

extern "C" DWORD __cdecl BF2OEMissingTextureFallbackEnabled();
extern "C" DWORD __cdecl BF2OELensComponentFlags();
extern "C" DWORD __cdecl BF2OEDebugHotkeysEnabled();
extern "C" DWORD __cdecl BF2OESwimSceneEnabled();
extern "C" int __cdecl BF2OESwimSceneRead(bf2oe_swim_scene::Sample* sample);
extern "C" DWORD __cdecl BF2OELensMagnificationPermille();
extern "C" DWORD __cdecl BF2OELensMinimumMagnificationPermille();
extern "C" DWORD __cdecl BF2OELensPreserveDetailsEnabled();
extern "C" int __cdecl BF2OELensRegionScalePercent();
extern "C" DWORD __cdecl BF2OEAIEnhancementEnabled();
extern "C" DWORD __cdecl BF2OEAIAsyncBridgeRequested();
extern "C" DWORD __cdecl BF2OEAIEnhancementBudgetPermille();
extern "C" DWORD __cdecl BF2OEAIEnhancementFollowEnabled();
extern "C" DWORD __cdecl BF2OEAITrajectoryRequested();
extern "C" BOOL __cdecl BF2OELensMVPAdsActive();
extern "C" int __cdecl BF2OELensFovProbeRead(bf2oe_fov_probe::Sample* sample);
extern "C" int __cdecl BF2OELensEffectControl(int,std::uint32_t,std::uint32_t,std::uint32_t);
extern "C" void __cdecl BF2OELensFovRendererAttach(void*,std::uint32_t);
extern "C" DWORD __cdecl BF2OENativeStartupRequested();
extern "C" DWORD __cdecl BF2OEAudioEnhancementEnabled();

// Ordinary CRT->WinMain carrier; preserves all four inputs and the result.
extern "C" int __stdcall MissingTextureWinMain(HINSTANCE mainModule,
    HINSTANCE previousModule,LPSTR commandLine,int show);
extern "C" BOOL __cdecl BF2OEMissingTextureStartup(HMODULE mainModule);

// AI ON exact client AIDLL requests select one verified private Unicode file
// before the real API. All other requests retain the original main-EXE IAT path.
// Only actual returned HMODULE values are observed; loader last-error is retained.
extern "C" HMODULE WINAPI MissingTextureObserveLoadA(LPCSTR path);
extern "C" HMODULE WINAPI MissingTextureObserveLoadExA(LPCSTR path,HANDLE file,DWORD flags);

extern "C" DWORD __cdecl BF2OEDynamicCrosshairEnabled();
extern "C" DWORD __cdecl BF2OEDynamicCrosshairRendererAttach(void*,std::uint32_t,bf2oe_renderer_image::ReadRange);
extern "C" void __cdecl BF2OEDynamicCrosshairDiagnostic(DWORD,DWORD);

extern "C" DWORD __cdecl BF2OEHudWidescreenEnabled();
extern "C" DWORD __cdecl BF2OEHudProductMode();
