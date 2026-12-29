#pragma once

namespace bf2oe_lens_effect {
constexpr unsigned Magnification = 1;
constexpr unsigned Thermal = 2;
constexpr unsigned AdsReticleClip = 4;
constexpr unsigned EnemyHighlight = 8;
constexpr unsigned PostProcessing = Thermal | EnemyHighlight;
constexpr unsigned All = Magnification | PostProcessing; // Per-weapon settings (request 35).
constexpr unsigned ComponentFlags = All | AdsReticleClip;
constexpr unsigned BypassMagnificationThreshold = 16; // Native profile metadata, not an EffectControl flag.
inline unsigned configured_flags(bool recognize,bool magnify,bool clip) {
    return recognize ? (PostProcessing | (magnify ? Magnification : 0u) |
                        (clip ? AdsReticleClip : 0u)) : 0u;
}
inline unsigned weapon_flags(unsigned configured,unsigned profile) {
    const unsigned effects=configured&profile&All;
    return effects|((effects&Magnification)?profile&BypassMagnificationThreshold:0u);
}
constexpr int WeaponSettingsRequest = 35;
constexpr int AdsHudReferenceRequest = 37;
constexpr int AdsReticleSightRequest = 39;
constexpr int ScarMainSightRequest = 41; // 0 unknown, 1 native main ADS, 2 generic SIDE
constexpr int Mk47MainSightRequest = 40; // 0 unknown, 1 MAIN, 2 SIDE
constexpr int Xm4SortScopeRequest = 42; // Current local XM4 HoloScout ADS eligibility.
constexpr int EnemyTeamRequest = 43;
constexpr int EnemyColorRequest = 44;
constexpr int FirstGlassRequest = 46; // Current authored zoom entry, before any successful draw.
constexpr int WaitingGlassRequest = 45; // Confirmed level, fresh unmodified camera, before zoom LOD.
constexpr int ThermalEnemyOnlyRequest = 47;
constexpr int FullScreenThermalRequest = 49; // Per-weapon Lens.FullScreenThermal (0/1), owner-checked.
constexpr int AdsTransitionWaitRequest = 50; // N-01: 0 allow, 1 live ADS transition still playing.
constexpr unsigned EnemyColorTag = 0x01000000u;
constexpr unsigned DefaultEnemyColor = 0xff640eu;
constexpr unsigned WeaponSettingsTag = 0x4c020000u;
}
