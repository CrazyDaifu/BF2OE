"""Pure read-only qualification for pending metadata and policy fixtures."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('controller.py','pending_policy.py','qualification.py','test_policy.py',
       '../ai-local-material-20261024/controller.py','../ai-local-material-20261024/material.py',
       '../ai-path-expanded-20261023/config_owned.py',
       '../ai-local-pending-20261024/hold_state.py','../ai-local-pending-20261024/hold_layout.py')

def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}

def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        value=json.loads(path.read_text(encoding='utf-8'))
        if value.get('passed') and value.get('identity')==current:
            return dict(receipt=str(path),identity=current,
                scope='Synthetic owned registration/actual tracker policy, not native or gameplay acceptance.')
    raise RuntimeError('local pending host has no matching policy fixture')
