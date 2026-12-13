"""Pure identity gate for the finite changed reader/packing checks."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    files=[HERE/name for name in ('mailbox.py','backend.py','native_mailbox.cpp','native_mailbox.dll','fixtures.py','test_batch.py','fixture_memory.cpp','fixture_memory.exe')]
    files.extend(HERE.parent/name for name in ('ai-native-plan-20261024/plan.py','ai-native-mailbox-20261024/mailbox.py','ai-native-mailbox-20261024/native_mailbox.dll'))
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in files}

def require_validation():
    path=HERE/'VALIDATION_CURRENT.json';receipt=json.loads(path.read_text(encoding='utf-8-sig'))
    if not receipt.get('passed') or receipt.get('identity')!=identity():raise RuntimeError('local read-batch validation receipt mismatch')
    return dict(receipt=str(path),scope=receipt['scope'],real_rpm=receipt['real_rpm'])
