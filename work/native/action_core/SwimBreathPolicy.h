#pragma once

#include <xmmintrin.h>

namespace SwimBreathPolicy {
enum Phase { Idle, Diving, Recovering };
struct State {
    Phase phase;
    unsigned session;
    bool hitPending;
};

constexpr float EntryDepthMetres = .03f;
constexpr float DrowningDamage = 10.f;
constexpr unsigned DamageIntervalMs = 1000;
constexpr float GaugeEpsilon = .00001f;

static bool validGauge(float value) { return value >= 0.f && value <= 1.f; }
static bool validStep(float dt) { return dt > 0.f && dt <= .25f; }

static float drain(State& state, unsigned session, float stamina, float dt, unsigned duration) {
    if (state.phase != Diving || state.session != session) state = {Diving, session};
    const float remaining = stamina - dt / float(duration);
    state.hitPending = remaining <= GaugeEpsilon;
    return state.hitPending ? 0.f : remaining;
}

static float recover(State& state, float stamina, float dt) {
    if (state.phase != Recovering) state = {Recovering};
    const float level = stamina + dt * .5f;
    return level < 1.f - GaugeEpsilon ? level : 1.f;
}

static unsigned depletionMs(float stamina) {
    if (!validGauge(stamina)) return 0;
    const float equivalent = (1.f - stamina) * bf2oe_swim_scene::BreathDurationMs;
    return static_cast<unsigned>(_mm_cvttss_si32(_mm_set_ss(equivalent)));
}
} // namespace SwimBreathPolicy
