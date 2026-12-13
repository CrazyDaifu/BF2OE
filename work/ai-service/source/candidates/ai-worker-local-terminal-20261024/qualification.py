"""Read the directed receipt without building or accessing the game."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = ('local_model.cpp', 'local_worker.cpp', 'local_worker.exe', 'binary.hpp',
         'service.py', 'test_terminal.py', 'qualification.py', 'build.cmd',
         '../ai-worker-transport-20261024/service.py')


def identity():
    return {name: hashlib.sha256((HERE / name).read_bytes()).hexdigest().upper() for name in FILES}


def require_validation():
    current = identity()
    validation = json.loads((HERE / 'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
    receipt = json.loads((HERE / validation['receipt']).read_text(encoding='utf-8'))
    if validation.get('identity') != current or receipt.get('identity') != current or not receipt.get('passed'):
        raise ValueError('local negative-goal worker qualification stale/failed')
    return dict(passed=True, identity=current, receipt=validation['receipt'],
                scope='owned current-snapshot negative-goal certificate; not future native equivalence or game acceptance')
