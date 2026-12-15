#pragma once
#include <stdint.h>

namespace bf2oe_motion_schedule {
constexpr int Request=48;
enum Command : uint32_t { Read=2, End=3, Begin=4 };
struct Pose {
    uint32_t serial, actor, weapon, context, skeleton, palette, epoch, thread, tick;
    uint32_t qpcLow, qpcHigh;
};
constexpr unsigned MaxLayers=8;
struct ActionLayer {
    uint32_t instance, trigger, bundle, singleClip, priority, applicationClass;
    float elapsed, duration, rate, base, effective, factor20, factor24;
    char triggerName[64], bundleName[96];
};
struct LocalPose {
    // Wrists and mesh1 in root space, followed by root in camera space.
    float matrix[4][16];
};
struct ActionSample {
    uint32_t pass, messages, previousMessages, zoomLevel, ammoState;
    uint32_t defaultSide, reloadInstance, layerTotal, layerCount, listValid;
    uint32_t modernInstance, modernAds, modernFast, modernEmpty;
    char weaponName[96];
    ActionLayer layers[MaxLayers];
    uint32_t stages;
    LocalPose before, after;
    int32_t sightEntry, sightStatus;
    uint32_t referenceSource, reloadEligibility, sideEligibility, sightBound, reloadAcceptance;
};
// Native hierarchy evidence and render evidence are independent. These
// matrices are the hierarchy's output, not the vertices consumed by a draw.
struct Snapshot {
    Pose update, hierarchy;
    uint32_t dropped, mesh, paletteHash;
    uint32_t matrices[3][16]; // left wrist 7, right wrist 33, weapon bone 54
    ActionSample action;
};
static_assert(sizeof(Snapshot)==2684,"motion schedule x86 ABI");
}
