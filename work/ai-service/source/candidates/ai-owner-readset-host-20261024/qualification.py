"""Pure matching-source gate for finite host pack/readset protocol checks."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    paths=[HERE/name for name in ('mailbox.py','backend.py','native_mailbox.cpp','native_mailbox.dll','test_host.py','qualification.py')]
    paths.extend(HERE.parent/name for name in ('ai-local-read-batch-20261024/fixtures.py','ai-local-read-batch-20261024/fixture_memory.exe',
        'ai-native-mailbox-20261024/fixtures.py','ai-native-plan-20261024/plan.py','ai-native-plan-20261024/native_plan.dll'))
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}

def require_validation():
    path=HERE/'VALIDATION_CURRENT.json';receipt=json.loads(path.read_text(encoding='utf-8-sig'))
    if not receipt.get('passed') or receipt.get('identity')!=identity():raise RuntimeError('owner readset host validation mismatch')
    return dict(receipt=str(path),scope=receipt['scope'])
