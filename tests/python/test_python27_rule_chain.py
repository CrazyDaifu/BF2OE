"""Windows x86 fork rule-chain test; execute only authored rules and fixtures.

Requires an explicitly supplied existing BF2 fork private runtime, installed
MSVC x86 tools and .NET csc. Never launches BF2 or writes the supplied runtime.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import subprocess
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--private-root', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--require-current-template', action='store_true')
args = parser.parse_args()
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = args.output.resolve()
OUT.mkdir(parents=True, exist_ok=True)
N = ROOT / 'work/native/custom_kit_p349'
source = (HERE / 'runner_native_contract_fixture.cpp.in').read_text(encoding='utf-8')
begin = source.index('extern "C" long _InterlockedCompareExchange')
end = source.index('static void ResetTravelerTickets()', begin)
source = '#include <windows.h>\n#include <intrin.h>\n' + source[:begin] + source[end:]
bridge = (N / 'python_bridge.hpp').read_text(encoding='utf-8')
reasons = list(dict.fromkeys(re.findall(r'case (\w+):', bridge)))
extension = (HERE / 'python27_rule_bridge_extension.cpp.in').read_text(encoding='utf-8')
extension = extension.replace('// @REASON_ENUM@', 'enum FixtureTravelerReason {' + ','.join(reasons) + '};')
(OUT / 'rule_bridge.cpp').write_text(source + '\n' + extension, encoding='utf-8')
catalog = (N / 'progression_catalog.hpp').read_text(encoding='utf-8')
assert catalog.count('*(U*)0x91c250') == 1
(OUT / 'catalog_host.hpp').write_text(catalog.replace('*(U*)0x91c250', 'WeaponType'), encoding='utf-8')
vcvars = Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat')
command = ['cl', '/nologo', '/LD', '/EHsc', '/MT', '/std:c++17', '/O2', '/I' + str(N),
           str(OUT / 'rule_bridge.cpp'), '/Fo' + str(OUT / 'rule_bridge.obj'), '/link',
           '/OUT:' + str(OUT / 'bf2oe_rule_chain_probe.pyd'), '/MACHINE:X86', '/INCREMENTAL:NO']
build_cmd = OUT / 'compile_rule_bridge.cmd'
build_cmd.write_text('@echo off\ncall "' + str(vcvars) + '" >nul\nif errorlevel 1 exit /b %errorlevel%\n' + subprocess.list2cmdline(command) + '\nexit /b %errorlevel%\n', encoding='ascii')
with (OUT / 'compile_rule_bridge.log').open('wb') as log:
    result = subprocess.run(['cmd', '/d', '/c', str(build_cmd)], cwd=OUT, stdout=log, stderr=subprocess.STDOUT)
if result.returncode:
    print((OUT / 'compile_rule_bridge.log').read_text(encoding='utf-8', errors='replace'))
    raise SystemExit(result.returncode)
csc = Path(r'C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe')
subprocess.run([str(csc), '/nologo', '/platform:x86', '/target:exe', '/out:' + str(OUT / 'rule_runner.exe'), str(HERE / 'python27_fixture_runner.cs')], check=True)
(OUT / 'source-root.txt').write_text(str(ROOT), encoding='utf-8')
(OUT / 'rule_chain_case.py').write_bytes((HERE / 'python27_rule_chain_case.py').read_bytes())
fake = OUT / 'game'
(fake / 'BF2OE.CPython27').mkdir(parents=True, exist_ok=True)
(fake / 'python').mkdir(parents=True, exist_ok=True)
(fake / 'python/authored_rule_helper.py').write_bytes('target_level = 5 # authored \u4e2d\u6587 helper\n'.encode('utf-8'))
accept = "# authored \u4e2d\u6587 rule\nimport authored_rule_observer as seen\nfrom authored_rule_helper import target_level\ndef accept_kill(event):\n seen.events.append(dict(event))\n return True\ndef unlock_level(progress):\n seen.levels.append(target_level)\n return target_level\n"
sources = {'accept': accept, 'reject': 'def accept_kill(event):\n return False\ndef unlock_level(progress):\n return 5\n',
           'raise': "def accept_kill(event):\n return True\ndef unlock_level(progress):\n raise ValueError('authored callback fault')\n",
           'syntax': 'def accept_kill(:\n pass\n'}
config = "enabled = True\nkills_per_level = 1\ntraveler_kills_per_level = 2\nrule_mode = 'unlock'\neffective_rules = [{'id':'authored_unlock','kind':'unlock','kills_per_level':1}]\n"
runner = (ROOT / 'work/custom-kit/bf2oe_progression_runner.py').read_bytes()
for case, rule in sources.items():
    with zipfile.ZipFile(OUT / (case + '.zip'), 'w', zipfile.ZIP_DEFLATED) as archive:
        for name, data in [('config', config.encode('ascii')), ('runner', runner), ('custom', rule.encode('utf-8')),
                           ('unlock', rule.encode('utf-8')), ('traveler', b'# authored inactive Traveler source\n')]:
            archive.writestr('BF2OECKXP/rules/progression_' + name + '.py', data)
        archive.comment = b'A' * 64
with (OUT / 'rule_chain27.log').open('wb') as log:
    result = subprocess.run([str(OUT / 'rule_runner.exe'), str(args.private_root.resolve()), str(OUT / 'rule_chain_case.py')], cwd=OUT, stdout=log, stderr=subprocess.STDOUT)
print((OUT / 'rule_chain27.log').read_text(encoding='utf-8', errors='replace'))
marker = b'BF2OE.CKPY.FORK27.API1012.REV1'
template = ROOT / 'work/artifacts/bf2-native-v440/runtime-template.exe'
packaged = marker in template.read_bytes()
report = dict(source_rule_chain_exit=result.returncode, template_contains_fork_bridge_contract=packaged,
              template=str(template), marker=marker.decode('ascii'),
              bridge_source_sha256=hashlib.sha256((N / 'python_bridge.hpp').read_bytes()).hexdigest(),
              scope='Source chain is compiled and executed in isolation. Template check is static; not deployment or game validation.')
(OUT / 'artifact_contract_result.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
print('CURRENT_TEMPLATE_FORK_BRIDGE_READY=' + str(packaged))
if not packaged:
    print('DEPLOYMENT_BLOCKER: existing shared runtime template has not incorporated the fork-capable bridge; source-only success does not fix a deployed EXE.')
raise SystemExit(result.returncode or (2 if args.require_current_template and not packaged else 0))
