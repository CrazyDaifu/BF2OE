"""Check no-work preparation ABI independently of a running process."""
import json,struct,tempfile
from pathlib import Path
import warmup

HERE=Path(__file__).resolve().parent
receipt=warmup.observer.require_validation()
p=warmup.observer.payload
assert p.SIZE==0xD0000 and p.EVENTS+p.CAPACITY*p.EVENT_SIZE==p.PATHS
assert p.PATHS+p.PATH_CAPACITY*p.PATH_STRIDE==p.SIZE
with tempfile.TemporaryDirectory(prefix='bf2-preparation-address-') as directory:
    folder=Path(directory)
    header=bytearray(256);header[:8]=b'BF2HSP01';struct.pack_into('<I',header,32,p.VARIANT)
    (folder/'header.bin').write_bytes(header)
    (folder/'events.bin').write_bytes(b'')
    (folder/'paths.bin').write_bytes(bytes(p.PATH_CAPACITY*p.PATH_STRIDE))
    result=warmup.decode_paths(folder,[])
    assert result['total_observed']==0 and json.loads((folder/'NATIVE_PATHS.json').read_text())==[]
    struct.pack_into('<I',header,44,1);(folder/'header.bin').write_bytes(header)
    try: warmup.decode_paths(folder,[])
    except ValueError: pass
    else: raise AssertionError('inconsistent no-event path count was accepted')
result=dict(passed=True,receipt=receipt,empty_accepted=True,inconsistent_empty_rejected=True,regions_exact=True)
(HERE/'EMPTY_ADAPTER_CHECK.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
print(json.dumps(result,indent=2))
