#pragma once

// N1 scalar envelope for an admitted ordinary movement fade. The runtime
// caller owns eligibility; this utility does not alter timing or pose state.
namespace NativeTransitionEnvelope {
static bool Project(float nativeBase, float& projectedWeight) {
    if (!(nativeBase >= 0.0f && nativeBase <= 1.0f)) return false;
    // Endpoint value and slope constraints uniquely determine this cubic.
    // Evaluate in double to avoid float cancellation near the full endpoint.
    const double b = nativeBase;
    projectedWeight = static_cast<float>(b * b * (3.0 - 2.0 * b));
    return true;
}
}
