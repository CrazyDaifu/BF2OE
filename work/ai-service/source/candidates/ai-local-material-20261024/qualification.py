"""Pure endpoint material component qualification; no game or worker execution."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    paths=[HERE/p for p in ('controller.py','material.py','plan.py','oracle_plan.py','numeric_review.py','test_material.py','qualification.py')]
    paths.extend(HERE.parent/p for p in ('ai-path-expanded-20261023/config_owned.py','ai-owned-cost-host-20261024/plan.py',
        'ai-owned-cost-host-20261024/cost_descriptor.py','ai-owned-cost-host-20261024/mailbox.py','ai-owned-cost-host-20261024/backend.py','ai-owned-cost-host-20261024/native_mailbox.dll',
        'ai-worker-prepared-20261024/plan.py','ai-worker-prepared-20261024/worker_prepared_review.py','ai-native-plan-20261024/plan.py','ai-native-plan-20261024/native_plan.dll',
        'ai-worker-material-20261024/service.py','ai-worker-material-20261024/transport.py','ai-worker-material-20261024/local_worker.exe'))
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}

def require_validation():
    r=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8-sig'));current=identity()
    if r.get('passed') is not True or r.get('identity')!=current:raise RuntimeError('local material qualification mismatch')
    data=json.loads(Path(r['receipt']).read_text(encoding='utf-8-sig'))
    if data.get('passed') is not True or data.get('identity')!=current:raise RuntimeError('local material fixture mismatch')
    return dict(receipt=r['receipt'],identity=current,scope=r['scope'])
