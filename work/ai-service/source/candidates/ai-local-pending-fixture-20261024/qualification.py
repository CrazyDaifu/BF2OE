"""Identity-scoped artificial closure fixture, no game or native A* equivalence."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('fixture_joint.cpp','fixture_joint.exe','build_fixture.cmd','qualification.py','test_fixture.py')

def identity():
    return {n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in FILES}

def require_validation():
    current=identity()
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        r=json.loads(p.read_text(encoding='utf-8'))
        if r.get('passed') and r.get('identity')==current:
            return dict(fixture=str(p),identity=current,scope='Artificial current-closure ABI fixture only; external adoption is checked by joint gates.')
    raise RuntimeError('cut fixture has no matching native selfcheck')
