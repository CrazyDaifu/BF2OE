#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstddef>
#include "fov_probe.hpp"
#include "lens_effect_policy.hpp"
#include "swim_scene_sample.hpp"
namespace bf2oe_lens_mvp {
using AdsActive = BOOL (__cdecl*)(); // Resident main EXE callback; queried on candidate lens draws only.
// 0 clears arm/ticket; 1 arms the supplied current owner for a later camera call;
// Request 1 refreshes the full native tuple each time: same tuple retains its
// applied ticket; changed zoom instance/level or owner clears the old ticket.
// 2 returns 1 only after actual compensation in this Present interval;
// 3 ends the Present interval, clearing the applied ticket while retaining arm.
// 4 returns the current applied ticket's effective lens ratio as positive float
// bits [1, configured ratio]. Zero/unsupported rejects Normal; Force stays fixed.
// A level0 exit tail requires the same already armed owner and requests2/4;
// it never arms a new hip owner. The reader supplies fresh owner fields at ads0.
// No callback call/serial is itself a render-frame or lens-semantics proof.
// Request8: versioned display settings 0x4c010000 | (percent<<8) | divisor.
// Pure query without owner/ADS/ticket mutation; invalid/unsupported -> half,0.
// Request35: versioned effect bits for the supplied current owner. An all-zero
// tuple requests the current weapon only during committed ADS (world heat pass).
// Request36: read-only thermal display settings, fetched once during initialization.
using EffectControl = int (__cdecl*)(int request,std::uint32_t player,
    std::uint32_t actor,std::uint32_t weapon);
struct Settings {
    DWORD size;
    DWORD enabled; // Component permission, including diagnostics-only initialization.
    float ratio;   // Finite 1.1..4.0, default 1.5. Force also uses this value.
    DWORD profileAK; // Exactly 1 = existing M4 carrier contract; not a per-weapon classifier.
    AdsActive adsActive; // Required, executable address owned by the passed main image.
    bf2oe_fov_probe::Read readFov;
    EffectControl effectControl;
    float minimumMagnification; // Finite 1.0..8.0, default 1.6; Normal requires M > this.
    DWORD preserveLensDetails; // 0/1, default 1. Native draw/depth always retained.
    std::int32_t regionScalePercent; // -50..50; 0 original mask, negative inset, positive outset.
    DWORD effectFlags; // ComponentFlags; request35 selects per-weapon lens effects.
    bf2oe_swim_scene::Read readSwimScene;
    DWORD debugHotkeysEnabled;
};
static_assert(sizeof(Settings)==52,"Lens Settings ABI");
static_assert(offsetof(Settings,regionScalePercent)==36,"Region percentage appended after N4 contract");
static_assert(offsetof(Settings,effectFlags)==40,"Effect flags appended after N13 contract");
static_assert(offsetof(Settings,readSwimScene)==44,"Swim scene reader appended to legacy ABI");
static_assert(offsetof(Settings,debugHotkeysEnabled)==48,"Opt-in debug hotkeys appended to legacy ABI");
}
// Ordinary main EXE caller after actual RendDX9 load, before its D3D9 factory.
// Main keeps its LoadLibrary reference for process lifetime. No hot unload.
// FALSE reports GetLastError. Publication may have already occurred on FALSE;
// the caller must retain the DLL reference regardless of Initialize's result.
// Hooks named Direct3DCreate9/Ex IAT slots, plus the exact verified R6 RA call
// scope when available. Unknown material producers retain the legacy route.
extern "C" BOOL __cdecl BF2OELensMVPInitialize(HMODULE rendererModule,
    HMODULE mainModule,const bf2oe_lens_mvp::Settings* settings);
