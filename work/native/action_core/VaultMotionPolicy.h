#pragma once
#include "VaultGeometry.h"
#include "VaultPresentationClock.h"

namespace VaultMotion {
using VaultGeometry::Plan;
using VaultGeometry::Vec;

constexpr unsigned adsTimeoutMs = 480;
constexpr unsigned startTimeoutMs = 120;
constexpr unsigned movementTimeoutMs = VaultPresentationClock::movementTimeoutMs;
constexpr float segmentDuration[] = {0.200f, 0.320f, 0.240f};
constexpr float presentationPhase[] = {0.0f, 0.25f, 0.58f, VaultPresentationClock::landingProgress};
constexpr float maxTickSeconds = 0.100f;
constexpr float maxPlannedStep = 0.36f;
constexpr float smoothstepPeak = 1.5f;

struct JumpEdge {
    unsigned actorEpoch;
    unsigned ring;
    bool down;
    bool armed;

    bool sample(unsigned actor, unsigned inputRing, bool pressed, bool blocked) {
        if (blocked || !inputRing) {
            armed = false;
            return false;
        }
        const bool edge = armed && actorEpoch == actor && ring == inputRing && pressed && !down;
        armed = true;
        actorEpoch = actor;
        ring = inputRing;
        down = pressed;
        return edge;
    }
};

enum Phase { Idle, ExitingAds, Ready, Moving, Landing, ReplayJump };
enum AdsResult { Wait, UsePlan, UseNativeJump, Discard };

inline bool ownsUnplayedJump(Phase phase) {
    return phase == ExitingAds || phase == Ready || phase == ReplayJump;
}

inline AdsResult afterAds(bool sameOwner, bool stillEligible, int hip, unsigned elapsedMs) {
    if (!sameOwner || !stillEligible) return Discard;
    if (hip == 1 && elapsedMs < adsTimeoutMs) return UsePlan;
    if (hip < 0 || elapsedMs >= adsTimeoutMs) return UseNativeJump;
    return Wait;
}

inline bool near(const Vec& a, const Vec& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dz * dz <= 0.10f * 0.10f &&
           VaultGeometry::absolute(dy) <= 0.12f;
}

constexpr unsigned nativeAscentWindowMs = 600;

inline bool nativeAscent(unsigned elapsed, float timer, float verticalSpeed,
                         const Vec& origin, const Vec& feet) {
    const float dx = feet.x - origin.x, dy = feet.y - origin.y, dz = feet.z - origin.z;
    // B420 native jump starts at 6 m/s with unmodified physics. An early
    // repeat press can already be more than half a metre off the floor.
    return elapsed <= nativeAscentWindowMs && timer >= 1.38f && timer <= 2.0f &&
           verticalSpeed >= 0.20f && verticalSpeed <= 8.0f &&
           dy >= 0.025f && dy <= 2.05f && dx * dx + dz * dz <= 3.6f * 3.6f;
}

inline float riseTime(const Plan& plan) {
    const float height = plan.rise.y - plan.start.y;
    // A native jump near the lip has little or no height left to gain.
    if (height >= 0.0f && height < 0.10f) return 0.10f + height;
    // Smoothstep reaches 1.5 times the mean speed. Keep tall rises at or
    // below 7.5 m/s without lengthening an ordinary low obstacle.
    const float tall = height * 0.20f;
    return tall > segmentDuration[0] ? tall : segmentDuration[0];
}

inline float segmentSpan(const Vec& from, const Vec& to) {
    using VaultGeometry::absolute;
    const float x = absolute(to.x - from.x), z = absolute(to.z - from.z);
    // A tight upper bound for planar length with no square root. The
    // lift and descent are vertical and the crossing is horizontal.
    const float planar = x > z ? x + 0.414214f * z : z + 0.414214f * x;
    return planar + absolute(to.y - from.y);
}

inline unsigned movementBudgetMs(const Plan& plan) {
    const Vec* points[] = {&plan.start, &plan.rise, &plan.cross, &plan.land};
    float seconds = 0.180f + maxTickSeconds; // input freshness and the final native landing pass
    for (unsigned i = 0; i < 3; ++i) {
        const float duration = i == 0 ? riseTime(plan) : segmentDuration[i];
        const float limited = maxTickSeconds * smoothstepPeak * segmentSpan(*points[i], *points[i + 1]) / maxPlannedStep;
        // Each phase can discard the remainder of one step at its corner.
        seconds += (limited > duration ? limited : duration) + maxTickSeconds;
    }
    return static_cast<unsigned>(static_cast<int>(seconds * 1000.0f) + 1);
}

struct Motion {
    unsigned segment;
    float elapsed;
    float riseDuration = segmentDuration[0];

    float visualProgress() const {
        if (segment >= 3) return presentationPhase[3];
        const float start = presentationPhase[segment];
        return start + (presentationPhase[segment + 1] - start) * elapsed /
            (segment == 0 ? riseDuration : segmentDuration[segment]);
    }

    // A tick finishes at most one segment. It never cuts a corner across
    // unchecked geometry, even if rendering or simulation temporarily stalls.
    bool next(const Plan& plan, float dt, Vec& target) {
        if (segment >= 3 || !(dt >= 0.001f && dt <= maxTickSeconds)) return false;
        if (segment == 0 && elapsed == 0) riseDuration = riseTime(plan);
        const float duration = segment == 0 ? riseDuration : segmentDuration[segment];
        const Vec* points[] = {&plan.start, &plan.rise, &plan.cross, &plan.land};
        const Vec& from = *points[segment];
        const Vec& to = *points[segment + 1];
        const float span = segmentSpan(from, to);
        if (span * smoothstepPeak * dt > maxPlannedStep * duration)
            dt = maxPlannedStep * duration / (span * smoothstepPeak);
        elapsed += dt;
        if (elapsed >= duration) {
            target = to;
            ++segment;
            elapsed = 0;
        } else {
            const float t = elapsed / duration;
            const float eased = t * t * (3.0f - 2.0f * t);
            target = {from.x + (to.x - from.x) * eased, from.y + (to.y - from.y) * eased,
                      from.z + (to.z - from.z) * eased};
        }
        return true;
    }
};
} // namespace VaultMotion
