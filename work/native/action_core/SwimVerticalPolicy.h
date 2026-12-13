#pragma once

namespace SwimVerticalPolicy {
enum Control { Rise = 1, Crouch = 2, Prone = 4, Controls = Rise | Crouch | Prone, Owns = 8, PairedSlot = 16 };
constexpr float EyeMargin = .04f, FloatMargin = .04f;

inline int intent(unsigned held) {
    return held & Rise ? 1 : held & (Crouch | Prone) ? -1 : 0;
}

inline float clamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}

inline float abs(float value) { return value < 0 ? -value : value; }

inline unsigned suppress(unsigned& releasedOnLand, unsigned seen, unsigned held, bool swimming) {
    releasedOnLand &= ~seen | held;
    if (!swimming) return releasedOnLand;
    releasedOnLand |= held;
    return Owns | Controls;
}

// Change the two Y terms that B420 averages for its native position commit.
// A hard ceiling also constrains existing velocity, not just acceleration.
inline bool step(float& oldY, float& newY, float dt, float depth, float stopDepth,
                 int direction, bool supported, bool eyeKnown, float breathableDepth) {
    if (!(dt > 0 && dt <= .060f && depth >= stopDepth && stopDepth > .1f && stopDepth <= 2.5f &&
          depth <= 1000.f && oldY >= -1000.f && oldY <= 1000.f)) return false;
    const float capDepth = stopDepth + FloatMargin;
    if (direction > 0 && (!eyeKnown || !(breathableDepth >= capDepth))) return false;
    const float desired = direction > 0 ? 1.20f : direction < 0 ? -.85f : -.20f;
    oldY = clamp(oldY, -1.20f, 1.20f);
    newY = oldY + clamp(desired - oldY, -6.f * dt, 6.f * dt);
    if (supported) {
        if (oldY < 0.f) oldY = 0.f;
        if (newY < 0.f) newY = 0.f;
    }
    const float room = depth > capDepth ? depth - capDepth : 0.f;
    if ((oldY + newY) * .5f * dt > room) {
        const float maxSpeed = room / dt;
        if (oldY > maxSpeed) oldY = maxSpeed;
        if (newY > maxSpeed) newY = maxSpeed;
    }
    return true;
}
}
