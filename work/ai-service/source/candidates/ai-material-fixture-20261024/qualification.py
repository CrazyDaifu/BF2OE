"""Exact material-phase fixture identity; real adoption belongs to joint gates."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('fixture_joint.cpp','fixture_joint.exe','build_fixture.cmd','test_fixture.py','qualification.py')


def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}


def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        result=json.loads(path.read_text(encoding='utf-8'))
        if result.get('passed') and result.get('identity')==current:
            return dict(fixture=str(path),identity=current,
                scope='Actual dual-lane x86 fixture phase manipulation with artificial formal signals; external adoption requires the material joint gates')
    raise RuntimeError('material phase fixture lacks a matching native selfcheck')
