#pragma once

struct SwimPresentationState {
    u32 actorEpoch, diveEdge;
    int intent;
    bool submerged, nearShore;
};

static bool SwimPresentationInput(void* actor, SwimPresentationState& state);
