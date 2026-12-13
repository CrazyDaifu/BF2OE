"""Run the native quick-return state and proxy identity checks in an x86 DLL."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from test_startup_dependency import ROOT


def part(source, begin, end):
    start = source.index(begin)
    return source[start:source.index(end, start)]


def main():
    native = ROOT / 'work/native'
    runtime = (native / 'runtime.cpp').read_text(encoding='utf-8-sig')
    sources = [
        part(runtime, 'struct ReturnAction {', 'static bool keep_grenade_release_pose'),
        part(runtime, 'static void arm_return(', 'extern "C" __declspec(naked) void QuickFireStateHook'),
    ]
    temp = ROOT / 'temp'
    temp.mkdir(exist_ok=True)
    sys.path.insert(0, str(ROOT / 'build-tools'))
    from build import capture_vc_environment
    vswhere = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    vs = subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires',
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-utf8', '-property', 'installationPath'],
        encoding='utf-8').strip()
    env = capture_vc_environment(Path(vs) / 'VC/Auxiliary/Build/vcvarsall.bat')
    compiler = shutil.which('cl.exe', path=next(value for key, value in env.items() if key.upper() == 'PATH'))
    if not compiler:
        raise RuntimeError('MSVC x86 compiler unavailable')
    with tempfile.TemporaryDirectory(prefix='return-identity-', dir=temp) as directory:
        work = Path(directory)
        (work / 'return_state.generated.hpp').write_text('\n'.join(sources), encoding='utf-8')
        fixture = Path(__file__).with_name('equipment_return_identity_fixture.cpp')
        subprocess.run([compiler, '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/utf-8',
                        '/I' + str(work), '/I' + str(native / 'action_core'),
                        str(fixture), '/Fe:check.dll', '/link', '/machine:x86', '/NOIMPLIB',
                        '/EXPORT:Run=_Run@16'], cwd=work, env=env, check=True)
        subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe',
                        str(work / 'check.dll') + ',Run'], cwd=work, check=True, timeout=30)
        print((work / 'return-result.txt').read_text(encoding='ascii'), end='')


if __name__ == '__main__':
    main()
