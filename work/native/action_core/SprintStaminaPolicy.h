#pragma once

#include <float.h>

namespace SprintStaminaPolicy {
inline float updateStep(bool enabled, bool active, bool dry, float gauge, float duration,
                        float coefficient, float dt) {
    if (enabled && active && dry && gauge > 0.f && gauge <= 1.f &&
        duration > FLT_EPSILON && duration <= FLT_MAX &&
        coefficient > 0.f && coefficient <= FLT_MAX && dt > 0.f && dt <= FLT_MAX)
        return 0.f;
    return dt;
}
}
