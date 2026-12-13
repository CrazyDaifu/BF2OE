"""Identity-bound focused qualification of request-local material overlays."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('../ai-worker-transport-20261024/worker_execution_observation.hpp','local_worker.cpp','local_model.cpp','prepared_core.hpp','binary.hpp',
       'local_worker.exe','transport.py','service.py','test_material.py','qualification.py')

def identity():return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}

def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        result=json.loads(path.read_text(encoding='utf-8'))
        if result.get('passed') and result.get('identity')==current:
            return dict(fixture=str(path),identity=current)
    raise RuntimeError('material worker lacks matching focused qualification')
