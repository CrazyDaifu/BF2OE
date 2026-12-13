"""Read-only qualification of the bounded batch-lock publisher component."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('publisher_connection.py','shared_mapping.py','shared_access.cpp','shared_access.dll',
       'fixture_mapping.cpp','fixture_mapping.exe','test_batch_lock.py','qualification.py')

def identity():return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}

def require_validation():
    current=identity();receipt=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
    if receipt.get('passed') is not True or receipt.get('identity')!=current:raise RuntimeError('batch lock qualification mismatch')
    path=Path(receipt['receipt']);result=json.loads(path.read_text(encoding='utf-8'))
    if result.get('passed') is not True or result.get('identity')!=current:raise RuntimeError('batch lock result mismatch')
    return dict(receipt=str(path),scope=result['scope'],identity=current)
