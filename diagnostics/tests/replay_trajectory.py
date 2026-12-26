"""Offline x86 AIDLL solve differential, no game process or installed writes."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tests-495'), str(ROOT / 'diagnostics/tests')]
from replay_sight_shadow import require, stage
from test_default_side_crosshair import vc_environment

BRIDGE = '1e08b68083da296e489c0ccb58947194b3122b0c74a6e844382a126f616e0d0c'
CRT = '8094af5ee310714caebccaeee7769ffb08048503ba478b879edfef5f1a24fefe'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--scratch', type=Path, required=True)
    args = parser.parse_args()
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(dir=args.scratch.resolve()) as tmp:
        wd = Path(tmp)
        env.update(TMP=tmp, TEMP=tmp)
        baseline = ROOT / 'work/ai-service/assets/ai-bridge/AIDLL.dll'
        if not baseline.is_file() or baseline.stat().st_size != 1650688:
            baseline = ROOT / 'work/artifacts/bf2-native-v440/AIDLL-before-trajectory.dll'
        stage(baseline, wd / 'aim.dll', BRIDGE)
        stage(baseline, wd / 'trial.dll', BRIDGE)
        stage(args.game / 'msvcr71.dll', wd / 'msvcr71.dll', CRT)
        subprocess.run([compiler, '/nologo', '/LD', '/O2', '/MT', '/EHsc', '/fp:strict',
                        '/std:c++20', str(Path(__file__).resolve().with_name('trajectory_shadow.cpp')),
                        '/Fe:shadow.dll', '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=wd, env=env, check=True)
        try:
            subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe', 'shadow.dll,Run'],
                           cwd=wd, timeout=60, check=True)
        finally:
            if (wd / 'result').exists():
                print((wd / 'result').read_text())
        require((wd / 'result').read_text().endswith('PASS\n'), 'Incomplete solver replay')


if __name__ == '__main__':
    main()
