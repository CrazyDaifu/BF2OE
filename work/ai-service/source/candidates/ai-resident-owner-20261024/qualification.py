"""Focused resident owner process/STOP receipt; no game access."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('owner_main.cpp','bridge_transport.hpp','coalesced_io.hpp','packet_codec.hpp','publisher_wire.hpp','batch_service.inc',
       'local/observer_timed.cpp','local/observer_timed.exe','cluster/observer_timed.cpp','cluster/observer_timed.exe',
       'product-binding/live_binding_windows.hpp','product-binding/test_live_file_hash.cpp',
       'build_owners.cmd','test_native.py','qualification.py')
def identity():return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}
def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        r=json.loads(path.read_text())
        if r.get('passed') and r.get('identity')==current:return dict(fixture=str(path),identity=current,scope=r['scope'])
    raise RuntimeError('resident native owner lacks matching focused lifetime receipt')
