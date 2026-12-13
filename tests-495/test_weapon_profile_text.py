#!/usr/bin/env python3
"""Exercise the production parser/policy in a temporary Linux ELF or Windows DLL."""
from pathlib import Path
import os
import runpy
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'
FIXTURE = Path(__file__).with_name('weapon_profile_text_fixture.cpp')


def run_windows_fixture(tmp):
    sys.path.insert(0, str(ROOT / 'build-tools'))
    try:
        build = runpy.run_path(str(ROOT / 'build-tools/build.py'))
    finally:
        sys.path.pop(0)
    build['find_tools']()
    dll = tmp / 'fixture.dll'
    subprocess.run(['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/EHsc', '/utf-8',
                    '/DBF2OE_PROFILE_TEXT_DLL', '/I' + str(CORE), '/Fe' + str(dll), str(FIXTURE),
                    '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                   cwd=tmp, check=True, timeout=60)
    windows = Path(os.environ['WINDIR'])
    runner = windows / 'SysWOW64/rundll32.exe'
    if not runner.is_file():
        runner = windows / 'System32/rundll32.exe'
    subprocess.run([str(runner), f'{dll},Run'], cwd=tmp, check=True, timeout=30)
    report = (tmp / 'fixture-result.txt').read_text(encoding='ascii').strip()
    assert report.startswith('PASS '), report
    print(report)


def run_linux_fixture(tmp):
    compiler = shutil.which('g++')
    if not compiler:
        raise SystemExit('g++ is required for the production parser fixture.')
    binary = tmp / 'profile_text_fixture'
    command = [compiler, '-std=c++11', '-O1', '-g', '-fsanitize=address,undefined',
               '-fno-omit-frame-pointer', '-no-pie', '-I' + str(CORE),
               str(FIXTURE), '-o', str(binary)]
    subprocess.run(command, check=True)
    # LeakSanitizer cannot inspect a managed process tree under ptrace.
    environment = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
    subprocess.run([str(binary)], check=True, env=environment)


def main():
    if sys.platform != 'win32' and not sys.platform.startswith('linux'):
        raise SystemExit('The parser fixture supports Windows and Linux.')
    scratch = ROOT / 'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bf2oe-profile-text-', dir=scratch) as td:
        run_fixture = run_windows_fixture if sys.platform == 'win32' else run_linux_fixture
        run_fixture(Path(td))
    print('Validation scope: parser, capability policy and reference inventory.')


if __name__ == '__main__':
    main()
