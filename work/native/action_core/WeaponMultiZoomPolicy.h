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
// R188S4: wheel step options. Discarding excess travel starts a fixed cooldown
// after a real step; carrying it keeps the remainder and ignores the wait.
// The wait is user configurable in 0..5000 ms (0 disables it); the carry cap
// bounds continuous rolling across several steps without stalling at 2x.
static constexpr unsigned WheelStepWaitMinimumMs = 0;
static constexpr unsigned WheelStepWaitMaximumMs = 5000;
static constexpr unsigned DefaultWheelStepWaitMs = 300;
static constexpr unsigned WheelTravelCapNotches = 40;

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

// 0..5000 ms are kept verbatim (0 disables the cooldown). Anything larger
// fails safe to the default instead of turning the feature off or freezing
// wheel steps for an unbounded time.
inline unsigned wheel_step_wait_ms(unsigned configured) {
    return configured <= WheelStepWaitMaximumMs ? configured : DefaultWheelStepWaitMs;
}

// Unsigned subtraction keeps the fixed step cooldown correct across the
// GetTickCount wrap; a zero wait means the cooldown is disabled.
inline bool wheel_cooldown_active(unsigned now, unsigned lastStep, unsigned waitMs) {
    return waitMs && (unsigned)(now - lastStep) < waitMs;
}

// Signed travel accumulates in DInput units so opposite directions cancel.
// With excess discarded the cap stays at twice the current threshold so a
// swallowed burst or a gesture while the HUD is not processing cannot grow
// without bound. With excess carried the wheel may keep rolling across steps,
// so the cap allows several notches up to WheelTravelCapNotches. Clamp
// symmetrically by sign.
inline int wheel_travel_accumulate(int travel, int delta, unsigned threshold, bool discardExcess) {
    const int cap = discardExcess
        ? (int)(threshold * WheelNotchUnits) * 2
        : (int)(WheelTravelCapNotches * WheelNotchUnits);
    int next = travel + delta;
    if (next > cap) next = cap;
    if (next < -cap) next = -cap;
    return next;
}

// Consume exactly one step. Discarding mode clears the whole gesture; carry
// mode subtracts one threshold along the travel sign and returns the
// remainder so the next HUD call can step again. Only called when wheel_ready
// is true, so a real step never crosses zero; the clamp is defensive.
inline int wheel_step_consume(int travel, unsigned threshold, bool discardExcess) {
    if (discardExcess || !travel) return 0;
    const int units = (int)(threshold * WheelNotchUnits);
    const int remainder = travel > 0 ? travel - units : travel + units;
    if (travel > 0) return remainder > 0 ? remainder : 0;
    return remainder < 0 ? remainder : 0;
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
