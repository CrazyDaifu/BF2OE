"""Current owned-plan implementation and its bounded offline receipts."""
import hashlib
import json
from pathlib import Path
HERE=Path(__file__).resolve().parent
def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in ('plan.py','native_plan.cpp','native_plan.dll','test_replay.py','test_boundaries.py')}
def require_validation():
    current=identity();receipts={}
    for name in ('REPLAY_RESULT.json','BOUNDARY_RESULT.json'):
        result=json.loads((HERE/name).read_text(encoding='utf-8-sig'))
        if not result.get('passed') or result.get('identity')!=current:raise RuntimeError('native plan validation does not match: '+name)
        receipts[name]=str(HERE/name)
    return receipts
