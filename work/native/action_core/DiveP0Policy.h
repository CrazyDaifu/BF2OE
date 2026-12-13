#pragma once

namespace DiveP0Policy {
static const unsigned int DurationMs = 900;
static const unsigned int InputEdgeRetryMs = 250;
static const float DefaultMinEntrySpeed = 5.0f;
static const float MaxEntrySpeed = 50.0f;
static const unsigned int DefaultSpeedPercent = 280;
static const float MaxTargetSpeed = 36.0f;
static const float LaunchVerticalMps = 5.5f;
static const unsigned int DefaultFovPercent = 30;

static float boostedFov(float base, unsigned int percent) {
    if (!(base == base) || base <= 0.0f || base >= 1.50f) return base;
    if (percent > 50) percent = DefaultFovPercent;
    float value = base * (1.0f + (float)percent / 100.0f);
    if (value > 1.50f) value = 1.50f;
    return value < base ? base : value;
}

static bool actionEdge(unsigned int rawActionDown, unsigned int wasDown,
                       unsigned int boundFunctionEdge) {
    return boundFunctionEdge != 0 || (rawActionDown != 0 && wasDown == 0);
}

static bool edgePending(unsigned int pending, unsigned int elapsedMs) {
    return pending != 0 && elapsedMs <= InputEdgeRetryMs;
}

static bool bindingEdge(unsigned int primaryDown, unsigned int secondaryDown,
                        unsigned int wasPrimary, unsigned int wasSecondary) {
    return (primaryDown || secondaryDown) && !(wasPrimary || wasSecondary);
}

static bool acceptsProneRequest(unsigned int currentStance, unsigned int requestedStance) {
    return (currentStance == 0 || currentStance == 2) &&
           (requestedStance == 0 || requestedStance == 2);
}

static bool eligible(unsigned int enabled, unsigned int proneEdge,
                     unsigned int localInfantry, unsigned int alive,
                     unsigned int stanceCompatible, unsigned int grounded,
                     unsigned int inputBlocked, unsigned int swimming,
                     unsigned int jumping, float horizontalSpeed, float minEntrySpeed) {
    if (!enabled || !proneEdge || !localInfantry || !alive || !stanceCompatible || !grounded ||
        inputBlocked || swimming || jumping) return false;
    if (!(horizontalSpeed == horizontalSpeed) ||
        horizontalSpeed < minEntrySpeed || horizontalSpeed > MaxEntrySpeed) return false;
    return true;
}

static float smooth(float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static float targetSpeed(float entrySpeed, float nativeSpeed, unsigned int elapsedMs, float minEntrySpeed,
                         unsigned int durationMs, float boostMultiplier, float maxTargetSpeed) {
    if (!(nativeSpeed == nativeSpeed) || nativeSpeed < 0.0f) return nativeSpeed;
    if (!(entrySpeed == entrySpeed) || entrySpeed < minEntrySpeed ||
        entrySpeed > MaxEntrySpeed || elapsedMs >= durationMs) return nativeSpeed;
    float t = (float)elapsedMs / (float)durationMs;
    float remaining = 1.0f - smooth(t);
    float target = entrySpeed * (1.0f + (boostMultiplier-1.0f) * remaining);
    if (target > maxTargetSpeed) target = maxTargetSpeed;
    return target > nativeSpeed ? target : nativeSpeed;
}
}
