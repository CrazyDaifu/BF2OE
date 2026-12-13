"""Focused native terminal certificate gate; gameplay is separate."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
            for name in ('payload.py','terminal_mailbox.py','qualification.py','fixture_owner.exe','test_native.py')}
def require_validation():
    current=identity()
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        d=json.loads(p.read_text(encoding='utf-8'))
        if d.get('passed') and d.get('identity')==current:return dict(fixture=str(p),identity=current)
    raise RuntimeError('local negative-goal component lacks matching focused native receipt')
