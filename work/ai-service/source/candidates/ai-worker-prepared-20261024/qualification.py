"""Worker-owned numeric path preparation, saved-input and boundary receipt."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
            for name in ('local_worker.cpp','local_model.cpp','prepared_core.hpp','local_worker.exe','binary.hpp','transport.py','service.py','plan.py','debug_oracle.py','test_prepared.py','qualification.py')}
def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        result=json.loads(path.read_text(encoding='utf-8'))
        if result.get('passed') and result.get('identity')==current:return dict(fixture=str(path),identity=current)
    raise RuntimeError('worker-prepared component lacks a matching focused validation receipt')
