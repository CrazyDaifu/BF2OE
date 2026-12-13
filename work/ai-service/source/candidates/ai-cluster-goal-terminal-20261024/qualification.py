"""Read-only identity and focused owner-overlay receipt gate."""
import hashlib
import json
from pathlib import Path

HERE=Path(__file__).resolve().parent


def identity():
    names=('payload.py','mailbox.py','native_checks.py','cluster_checks.cpp',
           'realtime_reader.py','dynamic_overlay.py','qualification.py')
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in names}


def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        result=json.loads(path.read_text(encoding='utf-8'))
        if result.get('passed') and result.get('identity')==current:
            return dict(fixture=str(path),identity=current,
                scope='Focused native x86 owner overlay/typed-validation fixture; game acceptance remains separate.')
    raise RuntimeError('cluster refresh component lacks a matching focused native fixture receipt')
