"""Read the local component receipt; do not test, spawn, or access the game."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = ('session_telemetry.py', 'test_session_telemetry.py', 'qualification.py')


def identity():
    return {name: hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}


def require_validation():
    current = identity()
    receipt = json.loads((HERE/'VALIDATION.json').read_text(encoding='utf-8'))
    if (receipt.get('identity') != current or receipt.get('passed') is not True
            or receipt.get('testsRun') != 11 or receipt.get('failures') != 0
            or receipt.get('errors') != 0):
        raise ValueError('live session telemetry qualification stale/failed')
    return dict(passed=True, identity=current, receipt=str(HERE/'VALIDATION.json'),
                scope=receipt['scope'])
