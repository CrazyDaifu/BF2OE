#!/usr/bin/env python3
"""Linux-only production-header fixture; synthetic engine/identity, not game QA.

Does not build an EXE, run the generator, or change native sources. All
SideZoomLod.h bodies, including SideLodOwner and Sync, are included unchanged.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HERE = Path(__file__).resolve().parent


def main():
    if not sys.platform.startswith('linux'):
        raise SystemExit('Linux-only fixture; use test_lod_shared_dependency.py for portable structural checks.')
    compiler = shutil.which('g++')
    if not compiler:
        raise SystemExit('g++ is required for the Linux LOD production-header fixture.')
    core = ROOT / 'work/native/action_core'
    fixture = (HERE / 'lod_shared_fixture.cpp.in').read_text(encoding='utf-8')
    holster = (core / 'GenericHolsterPresentation.h').read_text(encoding='utf-8-sig')
    enabled = re.search(r'static bool GenericHolsterEnabled\(\)\{[^{}]+\}', holster)
    if enabled is None:
        raise ValueError('Production GenericHolsterEnabled predicate missing')
    fixture = fixture.replace('@@GENERIC_HOLSTER_ENABLED@@', enabled[0])
    fixture = fixture.replace('@@PRODUCTION_LOD_HEADER@@', '#include "' + (core / 'SideZoomLod.h').as_posix() + '"')
    with tempfile.TemporaryDirectory(prefix='bf2oe-lod-shared-') as td:
        cpp, binary = Path(td) / 'fixture.cpp', Path(td) / 'fixture'
        cpp.write_text(fixture, encoding='utf-8')
        result = subprocess.run([compiler, '-std=c++11', '-O2', '-fpermissive', '-fno-strict-aliasing',
                                 '-no-pie', str(cpp), '-o', str(binary)], text=True, capture_output=True)
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        result = subprocess.run([str(binary)], text=True, capture_output=True, check=True)
        print(result.stdout.strip())
    print('PASS: actual SideZoomLod/SideZoomLodSync/SideLodOwner; synthetic engine, consumer state and identity adapters; no game/Windows ABI execution.')


if __name__ == '__main__':
    main()
