#pragma once

namespace SwimPostProcessPolicy {

constexpr float EnterDepthMetres = .03f;
constexpr float ExitDepthMetres = -.02f;
constexpr float FullDepthMetres = .42f;
constexpr float FadeInSeconds = .18f;
constexpr float FadeOutSeconds = .26f;
constexpr float MaxStepSeconds = .075f;

struct Sample {
    unsigned session;
    bool valid;
    bool diveActive;
    // Native water Y minus calibrated eye Y. A confirmed same-session exit
    // with a still-current local view may submit ExitDepthMetres and diveActive=false.
    float eyeDepthMetres;
    bool inWater = false;
};

struct State {
    unsigned session;
    bool submerged;
    float level;
    float surfaceLevel;
};

inline float clamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}

inline float ease(float value) {
    value = clamp(value, 0.f, 1.f);
    return value * value * (3.f - 2.f * value);
}

inline float update(State& state, const Sample& sample, float dtSeconds) {
    if (!sample.valid || !sample.session ||
        !(sample.eyeDepthMetres >= -1000.f && sample.eyeDepthMetres <= 1000.f)) {
        state = {};
        return 0.f;
    }
    if (state.session != sample.session) {
        state = {sample.session, false, 0.f, 0.f};
        dtSeconds = 0.f;
    }

    const float depth = sample.eyeDepthMetres;
    state.submerged = state.submerged ? depth > ExitDepthMetres :
        sample.diveActive && depth >= EnterDepthMetres;
    float target = 0.f;
    if (state.submerged) {
        const float waterline = ease((depth - ExitDepthMetres) / (EnterDepthMetres - ExitDepthMetres));
        const float deep = ease((depth - EnterDepthMetres) / (FullDepthMetres - EnterDepthMetres));
        target = waterline * (.42f + .58f * deep);
    }

    const float dt = dtSeconds > 0.f && dtSeconds <= 1.f ?
        clamp(dtSeconds, 0.f, MaxStepSeconds) : 0.f;
    state.level += clamp(target - state.level, -dt / FadeOutSeconds, dt / FadeInSeconds);
    const float surfaceTarget = sample.inWater ? 1.f : 0.f;
    state.surfaceLevel += clamp(surfaceTarget - state.surfaceLevel,
        -dt / FadeOutSeconds, dt / FadeInSeconds);
    return ease(state.level);
}

inline float surfaceStrength(const State& state) {
    return ease(state.surfaceLevel);
}

} // namespace SwimPostProcessPolicy
