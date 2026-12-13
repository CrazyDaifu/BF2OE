#pragma once

namespace bf2oe_swim_scene {
constexpr unsigned BaseSampleSize = 20;
constexpr unsigned BreathDurationMs = 15000;
// Caller initializes size. An accepted sample is for the current local Inside
// view. Eye depth uses the water height and eye position before native lift.
struct Sample {
    unsigned size;
    unsigned session;
    unsigned diveActive;
    float eyeDepthMetres;
    unsigned inWater = 0; // Zero also covers a confirmed same-session dry tail.
    unsigned submergedMs = 0; // Spent breath on the full-stamina time scale.
};
static_assert(sizeof(Sample) == 24, "Swim scene sample ABI");
using Read = int (__cdecl*)(Sample*);
}
