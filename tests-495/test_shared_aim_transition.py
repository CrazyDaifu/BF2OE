"""Exercise the production aim selectors in an isolated x86 DLL fixture."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'
FIXTURE = Path(__file__).with_name('shared_aim_transition_fixture.cpp')


def main():
    sys.path.insert(0, str(ROOT / 'build-tools'))
    try:
        build = runpy.run_path(str(ROOT / 'build-tools/build.py'))
    finally:
        sys.path.pop(0)
    build['find_tools']()
    scratch = ROOT / 'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='shared-aim-', dir=scratch) as tmp:
        tmp = Path(tmp)
        dll = tmp / 'fixture.dll'
        subprocess.run(['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/EHsc', '/utf-8',
                        '/I' + str(CORE), '/Fe' + str(dll), str(FIXTURE), '/link', '/machine:x86',
                        '/NOIMPLIB', '/EXPORT:Run=_Run@16'], cwd=tmp, check=True, timeout=60)
        windows = Path(os.environ['WINDIR'])
        runner = windows / 'SysWOW64/rundll32.exe'
        if not runner.is_file():
            runner = windows / 'System32/rundll32.exe'
        result = subprocess.run([str(runner), f'{dll},Run'], cwd=tmp, timeout=30)
        report = (tmp / 'fixture-result.txt').read_text().strip()
        print(report)
        result.check_returncode()
        assert report.startswith('Shared aim transition checks=')


if __name__ == '__main__':
    main()
