"""Classify authored smoke effects for an experimental fixed-volume adapter.

This module makes no game changes. Durations and extents supplied by the
caller are estimates, not measurements of smoke or effect lifetime.
"""
from __future__ import annotations

import math
import re
from typing import Any

_CAMEL_BOUNDARY = re.compile(r"(?<=[a-z0-9])(?=[A-Z])")
_WHEEL_TRACK_TOKEN = re.compile(r"(?<![a-z0-9])(?:wheels?|wheeled|tracks?|tracked)(?![a-z0-9])")
_WHEEL_TRACK_COMPOUND = re.compile(
    r"(?<![a-z0-9])(?:wheels?|wheeled|tracks?|tracked)"
    r"(?=smoke|dust|spray|dirt|mud|water|puddle|leaf|sand|grass|gravel|rock|concrete|tarmac)"
)
MIN_DURATION = 4.0
MAX_DURATION = 30.0
MIN_AXIS_SIZE = 3.0


def _finite_number(value: Any) -> float | None:
    if isinstance(value, bool):
        return None
    try:
        number = float(value)
    except (TypeError, ValueError, OverflowError):
        return None
    return number if math.isfinite(number) else None


def _is_wheel_track_effect(name: str) -> bool:
    # Split camelCase, then match an independent token or common compound.
    # A substring search for "track" incorrectly rejects tracking/tracker.
    separated = _CAMEL_BOUNDARY.sub("_", name).casefold()
    return bool(_WHEEL_TRACK_TOKEN.search(separated) or _WHEEL_TRACK_COMPOUND.search(separated))


def classify(effect_name: str, half_extents: Any, duration_seconds: Any, *,
             min_duration: float = MIN_DURATION, max_duration: float = MAX_DURATION,
             min_axis_size: float = MIN_AXIS_SIZE) -> dict[str, Any]:
    """Return an auditable decision for a single smoke effect candidate.

    ``half_extents`` are three local-coordinate half sizes (X, Y, Z), and
    ``duration_seconds`` is the caller's estimated visible-particle duration.
    Missing, invalid, nonpositive, or uncomputed values are marked unknown;
    they are never implicitly converted to zero or to a default size.

    By default a candidate is included only when its name is not wheel/track
    related, its estimated duration is in (4, 30] seconds, and each full axis
    is at least 3 local units (approximately metres). Callers may
    explicitly override the numeric limits. A known failed check
    excludes even when another check is unknown; the unknown remains visible
    in the per-check result. Thresholds are experimental, not game evidence.
    """
    limits = tuple(_finite_number(v) for v in (min_duration, max_duration, min_axis_size))
    if any(v is None or v <= 0 for v in limits) or limits[0] > limits[1]:
        raise ValueError("thresholds must be finite and positive; minimum duration must not exceed maximum")
    min_duration, max_duration, min_axis_size = limits
    name = effect_name.strip() if isinstance(effect_name, str) else ""
    name_status = "unknown" if not name else ("fail" if _is_wheel_track_effect(name) else "pass")

    dimensions = None
    if isinstance(half_extents, (list, tuple)) and len(half_extents) == 3:
        numbers = tuple(_finite_number(v) for v in half_extents)
        if all(v is not None and v > 0 for v in numbers):
            dimensions = tuple(v * 2.0 for v in numbers)
            if not all(math.isfinite(v) for v in dimensions):
                dimensions = None
    size_status = "unknown" if dimensions is None else (
        "pass" if min(dimensions) >= min_axis_size else "fail"
    )

    seconds = _finite_number(duration_seconds)
    if seconds is None or seconds <= 0:
        seconds = None
        duration_status = "unknown"
    else:
        duration_status = "pass" if min_duration < seconds <= max_duration else "fail"

    checks = {"name": name_status, "axis_size": size_status, "duration": duration_status}
    if "fail" in checks.values():
        decision = "exclude"
    elif "unknown" in checks.values():
        decision = "unknown"
    else:
        decision = "include"
    return {
        "effect": name or None,
        "decision": decision,
        "checks": checks,
        "estimated_full_extents": list(dimensions) if dimensions else None,
        "estimated_duration_seconds": seconds,
        "failed": [key for key, value in checks.items() if value == "fail"],
        "unknown": [key for key, value in checks.items() if value == "unknown"],
        "thresholds": {"min_duration": min_duration, "max_duration": max_duration,
                       "min_axis_size": min_axis_size},
    }
