"""Read current short-component receipt; never starts or discovers a process."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('shared_mapping.py','publisher_connection.py','shared_access.cpp','shared_access.dll',
       'fixture_mapping.cpp','fixture_mapping.exe','test_shared.py','qualification.py')
def identity():return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}
def require_validation():
 v=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
 current=identity();r=json.loads((HERE/v['receipt']).read_text(encoding='utf-8'))
 if v.get('identity')!=current or r.get('identity')!=current or not r.get('passed'):raise ValueError('shared mailbox component qualification stale/failed')
 if {x['variant'] for x in r['lanes']}!={26,29} or not all(x['passed'] and x['different_mapping_va'] and x['stop_pin_done'] for x in r['lanes']):raise ValueError('shared mailbox short boundary missing')
 return dict(passed=True,identity=current,receipt=v['receipt'],scope='x86/x64 named mapping artificial check; not AIDLL game acceptance')
