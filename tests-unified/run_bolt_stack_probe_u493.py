#!/usr/bin/env python3
"""Check the production BoltFallbackApply i386 stack budget and unresolved helpers.

Uses the same authored engine adapters as run_bolt_fallback_r1.py, compiles only,
and keeps GCC's normal stack behavior. This is NOT an MSVC/COFF or payload link
check. No game binary, fixture executable, or generated object is executed.

For an expected pre-fix failure, pass --baseline-header <old production header>.
Use --output-dir to retain expanded source, objects, stack reports and disassembly.
"""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import tempfile

R = Path(__file__).resolve().parents[1]
T = R / 'tests-unified'
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--baseline-header', type=Path)
p.add_argument('--output-dir', type=Path)
a = p.parse_args()
for tool in ('g++', 'nm', 'objdump'):
    if not shutil.which(tool):
        raise SystemExit('Required tool unavailable; no check performed: ' + tool)

# Reuse the auditable fixture generator, not a copied approximation of Apply.
runner = T / 'run_bolt_fallback_r1.py'
ns = {'__file__': str(runner)}
argv = sys.argv
try:
    sys.argv = [str(runner)]
    exec(runner.read_text().split('# Keep the generated test auditable;')[0], ns)
finally:
    sys.argv = argv
with tempfile.NamedTemporaryFile(mode='w', suffix='.cpp', prefix='bolt-stack-', dir=T, delete=False) as f:
    local = Path(f.name)
    f.write(ns['s'])
try:
    source = ns['adapt'](ns['expand'](local))
finally:
    local.unlink()
header = R / 'work/native/action_core/BoltFallbackPresentation.h'
apply = ns['fn'](header.read_text(), 'BoltFallbackApply')
checked_header = a.baseline_header or header
if a.baseline_header:
    replacement = ns['fn'](a.baseline_header.read_text(), 'BoltFallbackApply')
    assert source.count(apply) == 1, 'Production Apply extraction changed'
    source = source.replace(apply, replacement)
# Keep this exact function separately measurable; do not change its body or
# disable probing. noipa prevents GCC specializing it for constant test inputs.
source = source.replace('static bool BoltFallbackApply(',
                        'static __attribute__((noinline,noipa)) bool BoltFallbackApply(')
assert source.count('noinline,noipa') == 1
results = []
with tempfile.TemporaryDirectory(prefix='bolt-stack-probe-') as td:
    d = a.output_dir.resolve() if a.output_dir else Path(td)
    d.mkdir(parents=True, exist_ok=True)
    src = d / 'fixture.cpp'
    src.write_text(source)
    for opt in ('O1', 'O2'):
        obj = d / ('bolt_' + opt + '.o')
        cmd = ['g++', '-m32', '-std=c++11', '-' + opt, '-ffreestanding',
               '-fno-exceptions', '-fno-rtti', '-fno-stack-protector',
               '-fno-pie', '-fstack-usage', '-c', str(src), '-o', str(obj)]
        built = subprocess.run(cmd, text=True, capture_output=True)
        (d / ('compile_' + opt + '.log')).write_text(built.stdout + built.stderr)
        if built.returncode:
            print(built.stdout + built.stderr, end='')
            built.check_returncode()
        raw = obj.read_bytes()
        assert raw[:5] == b'\x7fELF\x01' and struct.unpack_from('<H', raw, 18)[0] == 3, 'Expected i386 ELF'
        rows = [line for line in obj.with_suffix('.su').read_text().splitlines()
                if 'bool BoltFallbackApply(' in line]
        assert len(rows) == 1, 'Missing or ambiguous separate Apply stack report: ' + repr(rows)
        columns = rows[0].split('\t')
        assert columns[2] in ('static', 'dynamic,bounded'), 'Unbounded Apply stack: ' + rows[0]
        undefined = subprocess.check_output(['nm', '-u', str(obj)], text=True).splitlines()
        disassembly = subprocess.check_output(['objdump', '-dr', str(obj)], text=True)
        (d / ('disassembly_' + opt + '.txt')).write_text(disassembly)
        results.append({'optimization': opt, 'stackBytes': int(columns[1]),
                        'budgetBytes': 2048, 'undefinedSymbols': undefined,
                        'stackUsage': columns[2]})
report = {'status': 'PASS' if all(r['stackBytes'] <= r['budgetBytes'] and not r['undefinedSymbols'] for r in results) else 'FAIL',
          'compiler': subprocess.check_output(['g++', '--version'], text=True).splitlines()[0],
          'headerSha256': hashlib.sha256(checked_header.read_bytes()).hexdigest(),
          'results': results, 'msvcChecked': False, 'coffChecked': False,
          'executedObject': False,
          'scope': 'Production BoltFallbackApply and dependencies in authored i386 engine fixture; not a complete Windows payload build. GCC stack bytes are not MSVC stack bytes.'}
print(json.dumps(report, indent=2))
if a.output_dir:
    (a.output_dir / 'result.json').write_text(json.dumps(report, indent=2) + '\n')
if report['status'] != 'PASS':
    raise SystemExit(1)
