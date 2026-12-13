"""Project captured HUD rectangles into screen pixels for two scene samples."""

import argparse
import json
import math
from pathlib import Path


def finite_numbers(values, count):
    if len(values) != count or not all(math.isfinite(v) for v in values):
        raise ValueError(f"Expected {count} finite coordinates")
    return values


def project(viewport, rect, visible, state):
    width, height = finite_numbers(viewport, 2)
    x, y, w, h = finite_numbers(rect, 4)
    u0, v0, u1, v1 = finite_numbers(visible, 4)
    shift_x = state["shift_x"]
    if min(width, height, w, h) <= 0 or not math.isfinite(shift_x):
        raise ValueError("Invalid viewport, rectangle, or layout shift")
    if not (0 <= u0 < u1 <= 1 and 0 <= v0 < v1 <= 1):
        raise ValueError("Invalid visible texture bounds")
    scale_y = height / 600
    if state["projection"] == "centered":
        scale_x = scale_y
    elif state["projection"] == "stretch":
        scale_x = width / 800
    else:
        raise ValueError("Expected centered or stretch projection")
    return (
        width / 2 + (x + w * u0 + shift_x) * scale_x,
        height / 2 + (y + h * v0) * scale_y,
        width / 2 + (x + w * u1 + shift_x) * scale_x,
        height / 2 + (y + h * v1) * scale_y,
    )


def compare(sample):
    for component in sample["components"]:
        states = component["states"]
        before, after = (
            project(sample["viewport"], component["rect"], component["visible"], states[name])
            for name in ("driving", "deployment")
        )
        yield {
            "component": component["component"],
            "driving": before,
            "deployment": after,
            "delta_x": (after[0] - before[0], after[2] - before[2]),
            "evidence": {name: states[name]["evidence"] for name in ("driving", "deployment")},
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sample", type=Path, help="JSON with viewport, authored rectangles, and scene inputs")
    args = parser.parse_args()
    try:
        sample = json.loads(args.sample.read_text(encoding="utf-8-sig"))
        result = list(compare(sample))
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
