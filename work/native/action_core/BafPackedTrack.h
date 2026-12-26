#pragma once

namespace BafPackedTrack {
struct Track {
    unsigned short offset[6];
    const unsigned char* data;
};

inline bool Quantize(float value, unsigned int scale, short& out) {
    const float scaled = value * (float)scale;
    if (!(scaled >= -32767.f && scaled <= 32767.f)) return false;
    // Keep the freestanding x86 payload independent of the MSVC float conversion helper.
    union { float value; unsigned int bits; } rounded;
    rounded.value = scaled + (scaled < 0.f ? -.5f : .5f);
    const unsigned int exponent = (rounded.bits >> 23) & 255u;
    const unsigned int magnitude = exponent < 127u ? 0u :
        ((rounded.bits & 0x7fffffu) | 0x800000u) >> (150u - exponent);
    out = (short)((rounded.bits & 0x80000000u) ? -(int)magnitude : (int)magnitude);
    return true;
}
}
