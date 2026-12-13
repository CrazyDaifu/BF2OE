"""Run the production selection predicates and movement policies in an isolated x86 DLL."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile

from test_startup_dependency import ROOT, function_body


def main():
    sys.path.insert(0, str(ROOT / 'build-tools'))
    build = runpy.run_path(str(ROOT / 'build-tools/build.py'))
    build['LOGDIR'].mkdir(exist_ok=True)
    build['find_tools']()
    native = ROOT / 'work/native'
    runtime = (native / 'runtime.cpp').read_text(encoding='utf-8-sig')
    source = (Path(__file__).parent / 'row-policy/selection.cpp').read_text(encoding='utf8')
    for name in ('BF2OELensComponentFlags', 'BF2OELensMagnificationPrototypeEnabled',
                 'BF2OEAIAsyncBridgeRequested'):
        source = source.replace('@' + name + '@', function_body(runtime, name))
    (ROOT / 'temp').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'temp') as tmp:
        folder = Path(tmp)
        (folder / 'check.cpp').write_text(source, encoding='utf8')
        subprocess.run(['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/utf-8',
                        '/I' + str(ROOT / 'lens-mvp/source'), '/I' + str(native / 'action_core'),
                        'check.cpp', '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=folder, check=True)
        subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe',
                        str(folder / 'check.dll') + ',Run'], cwd=folder, check=True, timeout=30)
        result = (folder / 'result.txt').read_text()
        if result != 'PASS':
            raise AssertionError(result)
        print('PASS x86 lens and AI selection, swim release, vault input and camera recovery')


if __name__ == '__main__':
    main()
