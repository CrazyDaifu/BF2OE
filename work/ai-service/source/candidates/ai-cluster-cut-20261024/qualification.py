"""Pure qualification of this finite owner verifier; no test body execution."""
from pathlib import Path
import hashlib,json
HERE=Path(__file__).resolve().parent
def identity():
    return {n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in ('../ai-native-timing-20261028/timing_codegen.py','payload.py','return_codegen.py','layout.py','cut_codegen.py','fixture_owner.cpp','fixture_owner.exe','build_fixture.cmd','test_native.py','qualification.py')}
def require_validation():
    current=identity()
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        d=json.loads(p.read_text(encoding='utf-8'))
        if d.get('passed') and d.get('identity')==current:return dict(fixture=str(p),identity=current,scope='Focused x86 owner-current cut verifier; not game/frontier/FPS acceptance.')
    raise RuntimeError('cluster cut owner lacks current native fixture validation')
