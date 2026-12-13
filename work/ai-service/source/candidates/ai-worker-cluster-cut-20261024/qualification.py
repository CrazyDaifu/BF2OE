"""Read directed owned-worker qualification without executing a test."""
import hashlib
import json
from pathlib import Path

HERE=Path(__file__).resolve().parent
FILES=('../ai-worker-transport-20261024/worker_execution_observation.hpp','cluster_model.cpp','cluster_worker.cpp','cluster_worker.exe','binary.hpp','service.py',
       'transport.py','qualification.py','build.cmd','test_cut.py','cut_probe.cpp','build_probe.cmd',
       '../ai-worker-transport-20261024/service.py')

def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}

def require_validation():
    current=identity()
    marker=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
    receipt=json.loads((HERE/marker['receipt']).read_text(encoding='utf-8'))
    if marker.get('identity')!=current or receipt.get('identity')!=current or not receipt.get('passed'):
        raise ValueError('cluster cut worker qualification stale/failed')
    return dict(passed=True,identity=current,receipt=marker['receipt'],
                scope='bounded owned cut certificate/offline replay, not game acceptance')
