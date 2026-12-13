#!/usr/bin/env python3
"""Run only an authored portable harness against selected production bodies.

No game binary, native instruction fixture, old runner, or build script is run.
The thread/QPC/asset sampler adapters are synthetic, not engine validation.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def function(text, anchor):
    start = text.index(anchor)
    opening = text.index("{", start)
    depth = 0
    for i in range(opening, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if not depth:
                return text[start:i + 1]
    raise ValueError(anchor)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--core", type=Path, default=ROOT / "work/native/action_core")
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    core = args.core.resolve()
    pose = (core / "UniversalRigidPose.h").read_text()
    for name, replacement in (
        ("PoseSqrt", "static float PoseSqrt(float x){return std::sqrt(x);}"),
        ("PoseSin", "static float PoseSin(float x){return std::sin(x);}"),
        ("PoseAcos", "static float PoseAcos(float x){return std::acos(std::fmax(-1.0f,std::fmin(1.0f,x)));}"),
    ):
        original = function(pose, "static float " + name + "(")
        pose = pose.replace(original, replacement, 1)
    root = (core / "NativeRootReloadPolicy.h").read_text()
    side = (core / "DefaultSidePresentation.h").read_text()
    begin = side.index("static bool DefaultSideEndpointHipBone(u32 bone,PoseMatrix& value);")
    end = side.index("// Change only the sampled pose baseline", begin)
    clock = (core / "DefaultSideClock.h").read_text()
    clock += (core / "PresentationClock.h").read_text().replace('#include "DefaultSideClock.h"', "")
    scope = (core / "UnifiedDisplayScope.h").read_text()
    restore = function(root, "static void RootLocalRestoreOwned(void* skeleton){")
    temporary = root[root.index("struct RootTemporaryPose {"):root.index("static u32 RootBytesHash(")]
    replacements = {
        "@@POSE@@": pose,
        "@@CLOCK@@": clock,
        "@@SCOPE@@": scope,
        "@@ROOT_TEMPORARY@@": temporary,
        "@@ROOT_RESTORE@@": restore,
        "@@INTERPOLATE@@": function(root, "static PoseMatrix RootArmInterpolate("),
        "@@BASIS@@": side[begin:end],
    }
    source = (HERE / "portable.cpp.in").read_text()
    for token, body in replacements.items():
        assert source.count(token) == 1, token
        source = source.replace(token, body.replace("#pragma once", ""))
    with tempfile.TemporaryDirectory(prefix="bf2oe-action-cache-") as directory:
        directory = Path(directory)
        cpp = directory / "test.cpp"
        exe = directory / "test"
        cpp.write_text(source)
        command = ["g++", "-std=c++11", "-O1" if args.sanitize else "-O2",
                   "-fno-strict-aliasing", "-Wno-attributes", str(cpp), "-o", str(exe)]
        if args.sanitize:
            command[1:1] = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
        subprocess.run(command, check=True)
        result = subprocess.run([str(exe)], check=False)
        raise SystemExit(result.returncode)


if __name__ == "__main__":
    main()
