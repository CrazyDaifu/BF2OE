"""Exact focused owner producer receipt; DEP applicability is a fresh runtime gate."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('payload.py','readset_codegen.py','cost_codegen.py','layout.py','qualification.py',
       'fixture_owner.cpp','fixture_owner.exe','build_fixture.cmd','test_native.py')

def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}

def require_validation():
    current=identity()
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        d=json.loads(p.read_text(encoding='utf-8'))
        if d.get('passed') and d.get('identity')==current:
            return dict(fixture=str(p),identity=current,
                required_runtime_gate='fresh x86 GetProcessDEPPolicy success with flags==0; preserve PID creation identity; never change process policy')
    raise RuntimeError('owner readset component lacks a matching focused x86 receipt')
