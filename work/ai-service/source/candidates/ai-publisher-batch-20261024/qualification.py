"""Read-only component gate. Does not run tests, discover games or recompile."""
import hashlib
import json
from pathlib import Path

HERE=Path(__file__).resolve().parent
FILES=('local/observer_timed.exe','cluster/observer_timed.exe',
       'local/observer_timed.cpp','cluster/observer_timed.cpp',
       'packet_codec.dll','packet_codec.cpp','packet_codec.hpp','publisher_wire.hpp',
       'publisher_connection.py','batch_service.inc','fixture_allocation.exe',
       'fixture_allocation.cpp','test_transport.py','benchmark_packets.py','qualification.py')

def identity():
 return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}

def require_validation():
 validation=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
 current=identity()
 if validation.get('identity')!=current:raise ValueError('PWB2 component validation identity stale')
 transport=json.loads((HERE/validation['transport']).read_text(encoding='utf-8'))
 benchmark=json.loads((HERE/validation['benchmark']).read_text(encoding='utf-8'))
 for receipt in (transport,benchmark):
  if not receipt.get('passed') or receipt.get('identity')!=current:raise ValueError('PWB2 component receipt stale/failed')
 for lane in ('local','cluster'):
  checks=transport['lanes'][lane]
  if set(checks)!={'normal','semantic','envelope','uncertain_prefix','lease','bounds'} or not all(x['passed'] for x in checks.values()):raise ValueError('PWB2 missing artificial boundary')
  if checks['normal']['base']<0x80000000 or checks['bounds']['max_batch']!=16:raise ValueError('PWB2 high-address/max batch not exercised')
 counts={source['label']:sum(lane['packets'] for lane in source['lanes'].values()) for source in benchmark['sources']}
 if counts!={'previous':2295,'latest':1626}:raise ValueError('PWB2 saved packet coverage mismatch')
 return dict(passed=True,identity=current,transport=validation['transport'],benchmark=validation['benchmark'],scope='component artificial IPC and offline codec; not game acceptance')
