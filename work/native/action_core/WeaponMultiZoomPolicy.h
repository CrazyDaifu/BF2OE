#pragma once
// N-03a first-person multi-level zoom: pure input/level policy, no engine calls.
// The engine supplies the native ZoomComp vector; ADS levels are 1..count-1
// (index 0 is hip). Wheel steps clamp inside ADS and never leave it.
namespace bf2oe_weapon_zoom {
enum : unsigned { WheelUpAction = 60, WheelDownAction = 61 };
static constexpr unsigned KeyMinimum = 8;
static constexpr unsigned KeyMaximum = 255;
static constexpr unsigned DefaultKey = 86; // VK_V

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

// 0 means no valid ADS target (invalid state or a boundary that must not wrap
// to hip). Otherwise the clamped native level in [1, count-1].
inline unsigned target_level(unsigned current, unsigned count, int direction) {
    if (!current || current >= count || !multi_level(count)) return 0;
    if (direction > 0) return current + 1 < count ? current + 1 : current;
    if (direction < 0) return current > 1 ? current - 1 : current;
    return current;
}
}
