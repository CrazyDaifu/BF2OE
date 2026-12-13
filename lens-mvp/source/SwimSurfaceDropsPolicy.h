#pragma once

namespace SwimSurfaceDropsPolicy {

constexpr float SubmergedDepthMetres = .04f;
constexpr float EmergedDepthMetres = -.02f;
constexpr float WetQualificationSeconds = .09f;
constexpr float EmergenceWindowSeconds = .45f;
constexpr float ReplayGuardSeconds = .28f;
constexpr float DurationSeconds = 3.f;
constexpr float FadeInSeconds = .07f;
constexpr float FadeOutSeconds = 2.87f;
constexpr float MaximumStepSeconds = .10f;

struct Sample {
    unsigned session;
    bool valid;
    bool diveActive;
    float eyeDepthMetres;
};

struct Output {
    float strength;
    float progress;
    float seed;
};

struct State {
    unsigned session;
    unsigned sequence;
    float wetSeconds;
    float sinceWet;
    float age;
    float replayGuard;
    bool previousWet;
    bool qualified;
    bool playing;
};

inline bool tracking(const State& state) {
    return state.previousWet || state.qualified || state.playing || state.replayGuard > 0.f;
}

inline float ease(float value) {
    if (value <= 0.f) return 0.f;
    if (value >= 1.f) return 1.f;
    return value * value * (3.f - 2.f * value);
}

inline float seed(unsigned session, unsigned sequence) {
    unsigned bits = session * 0x9e3779b9u + sequence;
    bits ^= bits >> 16;
    bits *= 0x7feb352du;
    bits ^= bits >> 15;
    return float(bits >> 8) * (1.f / 16777216.f);
}

inline Output update(State& state, const Sample& sample, float dtSeconds) {
    if (!sample.valid || !sample.session ||
        !(sample.eyeDepthMetres >= -1000.f && sample.eyeDepthMetres <= 1000.f) ||
        !(dtSeconds >= 0.f && dtSeconds <= MaximumStepSeconds)) {
        state = {};
        return {};
    }
    if (state.session != sample.session) {
        state = {};
        state.session = sample.session;
        dtSeconds = 0.f;
    }

    state.replayGuard -= dtSeconds;
    if (state.replayGuard < 0.f) state.replayGuard = 0.f;
    if (state.playing) {
        state.age += dtSeconds;
        if (state.age >= DurationSeconds) state.playing = false;
    }

    if (sample.eyeDepthMetres >= SubmergedDepthMetres) {
        state.playing = false;
        if (sample.diveActive && state.previousWet) state.wetSeconds += dtSeconds;
        else state.wetSeconds = 0.f;
        state.previousWet = sample.diveActive;
        state.qualified = sample.diveActive &&
                          (state.qualified || state.wetSeconds >= WetQualificationSeconds);
        if (state.qualified) {
            state.wetSeconds = WetQualificationSeconds;
            state.sinceWet = 0.f;
        }
    } else {
        state.previousWet = false;
        state.wetSeconds = 0.f;
        if (state.qualified) {
            state.sinceWet += dtSeconds;
            if (state.sinceWet > EmergenceWindowSeconds) state.qualified = false;
            if (state.qualified && sample.eyeDepthMetres <= EmergedDepthMetres) {
                state.qualified = false;
                if (!state.playing && state.replayGuard == 0.f) {
                    ++state.sequence;
                    state.playing = true;
                    state.age = 0.f;
                    state.replayGuard = ReplayGuardSeconds;
                }
            }
        }
    }

    if (!state.playing) return {};
    const float strength = ease(state.age / FadeInSeconds) *
                           ease((DurationSeconds - state.age) / FadeOutSeconds);
    return {strength, state.age / DurationSeconds, seed(state.session, state.sequence)};
}

} // namespace SwimSurfaceDropsPolicy

