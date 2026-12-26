"""Compile the real ADS header and exact production selection/maintenance bodies."""
from pathlib import Path
import argparse
import re
import subprocess
import sys
import os
import shutil
sys.stdout.reconfigure(encoding='utf-8', errors='replace')

parser = argparse.ArgumentParser()
parser.add_argument('--output', required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[4]
output = (root / args.output).resolve()
output.mkdir(parents=True, exist_ok=True)
source = (root / 'work/native/action_core/EquipmentLifecycle.h').read_text(encoding='utf-8-sig')

def function(name, text=source):
    marker = re.search(r'^(?:static |extern "C" )[^\n]*\b' + name + r'\([^\n]*\)\s*\{', text, re.M)
    assert marker, name
    end = marker.end()
    depth = 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[marker.start():end] + '\n'

types = []
for name in ['EquipmentLifecycleDebugData', 'EquipmentFirstTrace', 'EquipmentDrawRecord', 'EquipmentPhase',
             'EquipmentLifecycleState', 'EquipmentSwitchTrace', 'EquipmentCommitTrace']:
    match = re.search(r'struct ' + name + r'\s*\{.*?\};', source, re.S)
    assert match, name
    types.append(match.group())
(output / 'equipment_switch_types.generated.hpp').write_text('\n'.join(types), encoding='utf-8')
functions = [function('other_selection', (root / 'work/native/runtime.cpp').read_text(encoding='utf-8-sig'))]
functions += [function('GenericHolsterEnabled', (root / 'work/native/action_core/GenericHolsterPresentation.h').read_text(encoding='utf-8-sig'))]
functions += [function(name) for name in ['EquipmentReleasePhase', 'EquipmentClearPending', 'EquipmentPhaseLive', 'EquipmentTargetMember', 'EquipmentRefreshStaleSelector']]
functions.append('#include "EquipmentAdsExit.h"\n')
side = (root / 'work/native/action_core/DefaultSideInput.h').read_text(encoding='utf-8-sig')
functions += [function(name, side) for name in ['DefaultSideZoomComponent', 'DefaultSideSwitchDisplay']]
functions += [function(name) for name in ['EquipmentSwitchDefer', 'EquipmentMaintain']]
(output / 'equipment_switch_functions.generated.hpp').write_text('\n'.join(functions), encoding='utf-8')
sys.path.insert(0, str(root / 'build-tools'))
from build import capture_vc_environment
vswhere = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
installation = subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires',
    'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-utf8', '-property', 'installationPath'], text=True, encoding='utf-8').strip()
environment = capture_vc_environment(Path(installation) / 'VC/Auxiliary/Build/vcvarsall.bat')
compiler = shutil.which('cl.exe', path=next(v for k, v in environment.items() if k.upper() == 'PATH'))
assert compiler, 'MSVC x86 compiler unavailable'
fixture = root / 'work/native/action_core/tests/equipment_ads_switch_test.cpp'
core = root / 'work/native/action_core'
commands = [('compile', [compiler, '/nologo', '/std:c++14', '/MT', '/O2', '/EHsc', '/W4', '/WX', '/wd4505', '/wd4459',
    '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(output), '/I' + str(core), '/Fo' + str(output / 'fixture.obj'),
    '/Fe' + str(output / 'fixture.exe'), str(fixture)]), ('fixture', [str(output / 'fixture.exe')])]
logs = []
for label, command in commands:
    if label == 'fixture':
        script = '& ' + ' '.join("'" + str(arg).replace("'", "''") + "'" for arg in command) + '; exit $LASTEXITCODE'
        command = ['powershell.exe', '-NoLogo', '-NoProfile', '-NonInteractive', '-WindowStyle', 'Hidden', '-Command', script]
    result = subprocess.run(command, cwd=output, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding='utf-8', errors='replace')
    (output / (label + '.log')).write_text(result.stdout, encoding='utf-8')
    logs.append(result.stdout)
    print(result.stdout, end='')
    if result.returncode:
        (output / 'result.txt').write_text(''.join(logs), encoding='utf-8')
        raise SystemExit(result.returncode)
(output / 'result.txt').write_text(''.join(logs), encoding='utf-8')
