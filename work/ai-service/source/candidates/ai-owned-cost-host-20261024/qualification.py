"""Pure current-source gate; does not replay packers, cost models or processes."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    paths=[HERE/n for n in ('mailbox.py','backend.py','native_mailbox.cpp','native_mailbox.dll','cost_descriptor.py','plan.py','test_host.py','qualification.py')]
    paths.extend(HERE.parent/p for p in ('ai-native-mailbox-20261024/fixtures.py','ai-local-read-batch-20261024/fixture_memory.cpp',
        'ai-local-read-batch-20261024/fixture_memory.exe','ai-minimal-producer-20261020/windows_reader.py','ai-worker-prepared-20261024/plan.py','ai-native-plan-20261024/plan.py'))
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}

def require_validation():
    r=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8-sig'));current=identity()
    if r.get('passed') is not True or r.get('identity')!=current:raise RuntimeError('owned cost host qualification mismatch')
    data=json.loads(Path(r['receipt']).read_text(encoding='utf-8-sig'))
    if data.get('passed') is not True or data.get('identity')!=current:raise RuntimeError('owned cost host fixture mismatch')
    return dict(receipt=r['receipt'],identity=current,scope=r['scope'])
