"""Bind the native mailbox implementation to exact offline equality receipts."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    files=[HERE/name for name in ('mailbox.py','backend.py','native_mailbox.cpp','native_mailbox.dll','fixtures.py','test_replay.py','test_boundaries.py')]
    files.append(HERE.parent/'ai-native-plan-20261024/plan.py')
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in files}

def require_validation():
    current=identity();receipts={}
    for name in ('REPLAY_RESULT.json','BOUNDARY_RESULT.json'):
        result=json.loads((HERE/name).read_text(encoding='utf-8-sig'))
        if not result.get('passed') or result.get('identity')!=current:raise RuntimeError('native mailbox receipt mismatch: '+name)
        receipts[name]=str(HERE/name)
    return receipts
