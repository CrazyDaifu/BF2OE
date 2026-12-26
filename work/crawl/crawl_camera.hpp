#pragma once

#include "../native/action_core/BafPackedTrack.h"

namespace CrawlCamera {
using BafPackedTrack::Track;
using Sample = void (__thiscall*)(void*, u32, float, void*, void*, float);
constexpr u32 ArmTracks = 53, Tracks = ArmTracks + 1, Frames = 60, Channels = 7;
static_assert(sizeof(Track) == 16, "B420 compressed track descriptor");

struct Storage {
    Track tracks[Tracks];
    unsigned short ids[Tracks], map[Tracks];
    unsigned short camera[Channels][Frames + 1];
};

// The movement instance still chooses time, duration and blend weights.
// Retiming happens once, on a private copy of the authored arm animation.
inline bool merge(void* original, u32* replacement, Storage& storage, Sample sample) {
    if (!original || !Field<unsigned char>(original, 0) || Field<u32>(original, 0x34) > 255) return false;
    const auto* sourceMap = Field<const unsigned short*>(original, 0x30);
    if (!sourceMap) return false;
    const u32 camera = sourceMap[0], originalCount = Field<u32>(original, 0x28);
    // The native contribution queue skips bone 0 below a positive bone limit.
    const int firstBone = Field<int>(original, 0x24);
    if (firstBone > 0) return true;

    const auto* sourceIds = Field<const unsigned short*>(original, 0x2c);
    if (camera == 0xffff) {
        // The queue enumerates IDs, while getValue reads the inverse map.
        // An inconsistent pair is not an intentionally camera-free asset.
        if (!sourceIds || !originalCount || originalCount > 255) return false;
        for (u32 i = 0; i < originalCount; ++i) if (!sourceIds[i]) return false;
        return true;
    }
    const auto* sourceTracks = Field<const Track*>(original, 0x40);
    const u32 sourceFrames = Field<unsigned short>(original, 0x3c);
    const u32 sourcePrecision = Field<unsigned char>(original, 0x3f);
    const float length = Field<float>(original, 8), inverseLength = Field<float>(original, 0xc);
    const float product = length * inverseLength;
    if (!sourceIds || !sourceTracks || !originalCount || originalCount > 255 || camera >= originalCount ||
        sourceIds[camera] != 0 || !sourceTracks[camera].data || sourceFrames < 2 ||
        sourcePrecision < 1 || sourcePrecision > 15 || firstBone == 0 ||
        (Field<unsigned char>(original, 1) != 0) != (Field<unsigned char>(replacement, 1) != 0) ||
        !(length > 0.f && inverseLength > 0.f && product > .99f && product < 1.01f)) return false;

    const auto* ids = Field<const unsigned short*>(replacement, 0x2c);
    const auto* map = Field<const unsigned short*>(replacement, 0x30);
    const auto* tracks = Field<const Track*>(replacement, 0x40);
    const u32 precision = Field<unsigned char>(replacement, 0x3f);
    if (!sample || !ids || !map || !tracks || !Field<unsigned char>(replacement, 0) ||
        Field<u32>(replacement, 0x28) != ArmTracks || Field<u32>(replacement, 0x34) != ArmTracks ||
        map[0] != 0xffff || Field<unsigned short>(replacement, 0x3c) != Frames ||
        precision < 1 || precision > 15) return false;
    for (u32 i = 0; i < ArmTracks; ++i) {
        if (ids[i] != i + 1 || map[i + 1] != i || !tracks[i].data) return false;
    }

    u32 header[20];
    for (u32 i = 0; i < 20; ++i) header[i] = Field<u32>(original, i * 4);
    header[5] = 0xbf800000u; // No cached phase matches the first key.
    header[0x44 / 4] = 0;    // Building an authored track must not consume the camera-noise RNG.
    const float span = Field<unsigned char>(replacement, 1) ? (float)Frames : (float)(Frames - 1);
    const u32 positionScale = (1u << precision) - 1;
    for (u32 frame = 0; frame < Frames; ++frame) {
        const float time = length * ((float)frame / span);
        float rotation[4]={}, position[3]={};
        sample(header, 0, time, rotation, position, 1.f);
        const float norm = rotation[0] * rotation[0] + rotation[1] * rotation[1] +
                           rotation[2] * rotation[2] + rotation[3] * rotation[3];
        if (!(norm > .98f && norm < 1.02f)) return false;
        for (u32 channel = 0; channel < Channels; ++channel) {
            const float component = channel < 4 ? rotation[channel] : position[channel - 4];
            const float value = channel < 4 ?
                (component < -1.f ? -1.f : component > 1.f ? 1.f : component) : component;
            short packed;
            if (!BafPackedTrack::Quantize(value, channel < 4 ? 32767u : positionScale, packed)) return false;
            storage.camera[channel][frame + 1] = (unsigned short)packed;
        }
    }
    for (u32 channel = 0; channel < Channels; ++channel) {
        // One literal RLE block per channel. The decoder expects offsets in words.
        storage.camera[channel][0] = (unsigned short)(((Frames + 1) << 8) | Frames);
        if (channel) storage.tracks[0].offset[channel - 1] = (unsigned short)(channel * (Frames + 1));
    }
    storage.tracks[0].data = reinterpret_cast<const unsigned char*>(&storage.camera[0][0]);
    storage.ids[0] = storage.map[0] = 0;
    for (u32 i = 1; i < Tracks; ++i) {
        storage.tracks[i] = tracks[i - 1];
        storage.ids[i] = storage.map[i] = (unsigned short)i;
    }
    replacement[0x28 / 4] = Tracks;
    replacement[0x2c / 4] = (u32)storage.ids;
    replacement[0x30 / 4] = (u32)storage.map;
    replacement[0x38 / 4] = 0;
    reinterpret_cast<unsigned char*>(replacement)[0x3e] = (unsigned char)Tracks;
    replacement[0x40 / 4] = (u32)storage.tracks;
    return true;
}
}
