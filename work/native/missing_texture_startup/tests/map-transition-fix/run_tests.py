#!/usr/bin/env python3
"""Compile/run only our portable test executable; never execute game assets."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
sys.dont_write_bytecode = True
from verify_fixture import verify

root = Path(__file__).resolve().parent
fixture = root.parents[1] / "ai-integration-branch/work/inputs/stock-bf2-150.gz"
report = verify(fixture)
print(f"exact fixture: SHA256 and {len(report['windows'])} windows passed", flush=True)
common = ["g++", "-std=c++14", "-Wall", "-Wextra", "-Werror", "-pedantic", str(root / "test_map_transition.cpp")]
with tempfile.TemporaryDirectory(prefix="bf2-map-transition-") as directory:
    binary = str(Path(directory) / "portable")
    subprocess.run(common + ["-O2", "-o", binary], check=True)
    subprocess.run([binary], check=True)
    subprocess.run(common + ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-o", binary], check=True)
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
    subprocess.run([binary], check=True, env=env)
print("PASS optimized + ASan/UBSan; LeakSanitizer disabled (ptrace host limitation).")
print("MSVC x86 native adapter compilation/install and game acceptance: NOT RUN.")
