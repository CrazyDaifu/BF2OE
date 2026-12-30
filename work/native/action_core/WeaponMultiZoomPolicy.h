#pragma once
// N-03a first-person multi-level zoom: pure input/level policy, no engine calls.
// The engine supplies the native ZoomComp vector; ADS levels are 1..count-1
// (index 0 is hip). Wheel steps clamp inside ADS and never leave it.
namespace bf2oe_weapon_zoom {
enum : unsigned { WheelUpAction = 60, WheelDownAction = 61 };
static constexpr unsigned KeyMinimum = 8;
static constexpr unsigned KeyMaximum = 255;
static constexpr unsigned DefaultKey = 86; // VK_V
// R188S3 FB-05: one standard DInput wheel notch is 120 units. The threshold is
// the accumulated travel required for one zoom step; it is intentionally
// independent of frame rate and never applies to unmodified wheel switching.
static constexpr unsigned WheelNotchUnits = 120;
static constexpr unsigned WheelThresholdMinimum = 1;
static constexpr unsigned WheelThresholdMaximum = 5;
static constexpr unsigned DefaultWheelThreshold = 2;
static constexpr unsigned WheelGestureWindowMs = 300;

inline bool mode_allowed(unsigned aimMode) { return aimMode == 0 || aimMode == 1; }

inline bool key_allowed(unsigned key, unsigned thermalToggleKey) {
    return key >= KeyMinimum && key <= KeyMaximum && key != thermalToggleKey;
}

inline bool multi_level(unsigned count) { return count >= 3; }

inline int wheel_direction(unsigned action) {
    if (action == WheelUpAction) return 1;
    if (action == WheelDownAction) return -1;
    return 0;
}

// Invalid stored values fail safe to the steadier default instead of turning
// the feature off (enabled/key validity is handled by WeaponMultiZoomActive).
inline unsigned wheel_threshold(unsigned configured) {
    return configured >= WheelThresholdMinimum && configured <= WheelThresholdMaximum
        ? configured : DefaultWheelThreshold;
}

// Signed travel accumulates in DInput units so opposite directions cancel.
// Cap at twice the current threshold so a swallowed burst or a gesture while
// the HUD is not processing cannot grow without bound; a step always discards
// the remainder of the gesture.
inline int wheel_travel_accumulate(int travel, int delta, unsigned threshold) {
    const int cap = (int)(threshold * WheelNotchUnits) * 2;
    int next = travel + delta;
    if (next > cap) next = cap;
    if (next < -cap) next = -cap;
    return next;
}

// Unsigned subtraction keeps the 300 ms gesture window correct across the
// GetTickCount wrap.
inline bool wheel_gesture_expired(unsigned now, unsigned last) {
    return (unsigned)(now - last) > WheelGestureWindowMs;
}

// A step is allowed only in the current native action direction and only when
// the accumulated travel reaches this threshold.
inline bool wheel_ready(int travel, unsigned threshold, int direction) {
    if (!direction || !travel) return false;
    const int sign = travel > 0 ? 1 : -1;
    if (sign != direction) return false;
    const unsigned units = threshold * WheelNotchUnits;
    const int magnitude = travel > 0 ? travel : -travel;
    return (unsigned)magnitude >= units;
}

// 0 means no valid ADS target (invalid state or a boundary that must not wrap
// to hip). Otherwise the clamped native level in [1, count-1].
inline unsigned target_level(unsigned current, unsigned count, int direction) {
    if (!current || current >= count || !multi_level(count)) return 0;
    if (direction > 0) return current + 1 < count ? current + 1 : current;
    if (direction < 0) return current > 1 ? current - 1 : current;
    return current;
}
}
