"""Pure receipt checks; no process discovery, attachment or rebuilding."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('local/observer_timed.cpp','local/observer_timed.exe',
       'cluster/observer_timed.cpp','cluster/observer_timed.exe',
       'publisher_connection.py','publisher_wire.hpp','packet_codec.hpp','packet_codec.dll',
       'batch_service.inc','coalesced_io.hpp','fixture_allocation.cpp','fixture_allocation.exe',
       'test_transport.py','test_remote_io.py','qualification.py')
def identity():
 return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper() for name in FILES}
def require_validation():
 receipt=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
 current=identity()
 if receipt.get('identity')!=current:raise ValueError('native I/O component receipt stale')
 for key in ('transport','remote_io'):
  result=json.loads((HERE/receipt[key]).read_text(encoding='utf-8'))
  # The unchanged protocol receipt precedes the addition of the targeted I/O
  # test and this qualification reader. Reuse it only for exact execution files.
  keys=set(current)-({'test_remote_io.py','qualification.py'} if key=='transport' else set())
  if not result.get('passed') or any(result.get('identity',{}).get(name)!=current[name] for name in keys):raise ValueError('native I/O '+key+' failed/stale')
 return dict(passed=True,identity=current,scope='x86 artificial allocation and exact PWB2 boundary tests; not game acceptance')
