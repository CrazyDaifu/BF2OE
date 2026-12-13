"""Pure finite new-snapshot qualification, no target operations."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent

def identity():
    files=[HERE/n for n in ('snapshot.cpp','snapshot.exe','test_snapshot.py','qualification.py')]
    files.append(HERE.parent/'ai-minimal-producer-20261020/windows_reader.py')
    return {str(p.relative_to(HERE.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in files}

def require_validation():
    r=json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8-sig'));current=identity()
    if r.get('passed') is not True or r.get('identity')!=current:raise RuntimeError('owned cost snapshot qualification mismatch')
    result=json.loads(Path(r['receipt']).read_text(encoding='utf-8-sig'))
    if result.get('passed') is not True or result.get('identity')!=current:raise RuntimeError('owned cost snapshot receipt mismatch')
    return dict(receipt=r['receipt'],identity=current,scope=r['scope'])
