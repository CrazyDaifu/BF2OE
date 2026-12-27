"""Compare serialized and split hearing masks in an isolated x86 test DLL."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scratch', required=True, type=Path)
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    repo = here.parents[1]
    sys.path.insert(0, str(repo/'tests-495'))
    from test_default_side_crosshair import vc_environment
    with tempfile.TemporaryDirectory(dir=args.scratch.resolve()) as tmp:
        os.environ['TEMP'] = os.environ['TMP'] = tmp
        env, cl = vc_environment()
        subprocess.run([cl, '/nologo', '/LD', '/std:c++17', '/MT', '/O2', '/fp:strict', '/EHsc',
                        '/I'+str(repo/'work/parallel-jobs'), str(here/'hearing_study.cpp'),
                        '/Fe:hearing.dll', '/link', '/NOIMPLIB', '/MACHINE:X86', '/EXPORT:Run=_Run@16'],
                       env=env, cwd=tmp, check=True)
        subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe', 'hearing.dll,Run'],
                       cwd=tmp, timeout=45, check=True)
        report = (Path(tmp)/'hearing.log').read_text()
        print(report)
        if not report.endswith('PASS\n') or report.count('ready ') != 3:
            raise RuntimeError('incomplete hearing validation')


if __name__ == '__main__':
    main()
