#pragma once
#include <stdint.h>

namespace bf2oe_motion_schedule {
constexpr int Request=48;
enum Command : uint32_t { Read=2, End=3, Begin=4, ReadTiming=6, ReadParts=7 };
// Optional Ctrl+F10 side channel. Keep the original Snapshot prefix and size.
struct PartStage { uint32_t valid;float relative[15][7]; };
struct PartSample {
    uint32_t serial,pass,lod,count,borrowed;
    PartStage before,after,hierarchy;
};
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
enum class SwitchDecision : uint32_t { Native, WaitFire, KeepReload, KeepModern, CarryBolt };
struct SwitchEvent {
    uint32_t serial, tick, actor, weapon, context, message, priority;
    SwitchDecision decision;
    uint32_t trigger, bundle, instance;
};
// Appended to the R180 snapshot. Zero serial means no matching observation.
struct SprintStep {
    uint32_t serial, worldTick, qpcLow, qpcHigh, flags, requested, previousRequest, pending, activeBefore;
    uint32_t blocked, activeAfter, pendingAfter, result;
    float dt, appliedDt, factor, staminaBefore, staminaAfter;
};
struct PlaySample {
    uint32_t token, trigger, bundle, priority, instance;
    float start, speed;
};
struct WeightSample {
    uint32_t apply, eventPath, instance, source, bundle, decision;
    uint32_t nativeBits, selectedBits, factor20Bits, factor24Bits, eventBits;
    float base;
};
constexpr unsigned MaxPlays=8, MaxWeights=12;
struct Movement {
    uint32_t update, worldTick, pass, mode, playCount, weightCount;
    float dt, speed;
    SprintStep step;
    PlaySample plays[MaxPlays];
    WeightSample weights[MaxWeights];
};
// Independent query. Only accept in conjunction with the same U/H and drops.
struct Timing {
    uint32_t update, hierarchy, dropped, gateAtUpdate, gateAtPresent;
    uint32_t entered, local, returned, lockMiss, scopeMiss, depthMiss, proofMiss;
    uint32_t markLoss, comparedHierarchy, paletteDifferent;
    uint32_t entryUpdate, entryThread, entryLow, entryHigh;
    uint32_t returnUpdate, returnThread, returnLow, returnHigh;
};
static_assert(sizeof(Timing)==92,"motion timing ABI");
struct Snapshot {
    Pose update, hierarchy;
    uint32_t dropped, mesh, paletteHash;
    uint32_t matrices[3][16]; // left wrist 7, right wrist 33, weapon bone 54
    ActionSample action;
    SwitchEvent lastSwitch; // Most recent decision, independent of the sampled hierarchy.
    Movement movement;
};
static_assert(sizeof(Snapshot)==2728+sizeof(Movement),"motion schedule x86 ABI");
}
