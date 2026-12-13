"""Pure receipt check for the overlay worker component."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('cluster_model.cpp','cluster_worker.cpp','cluster_worker.exe','binary.hpp','service.py',
       'test_overlay.py','qualification.py','../ai-worker-transport-20261024/service.py')
def identity():return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}
def require_validation():
 current=identity();v=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'));r=json.loads((HERE/v['receipt']).read_text(encoding='utf-8'))
 if v.get('identity')!=current or r.get('identity')!=current or not r.get('passed'):raise ValueError('overlay worker qualification stale/failed')
 return dict(passed=True,identity=current,receipt=v['receipt'],scope='owned artificial overlay worker; not game acceptance')
