"""Offline-summary gate only; does not qualify failure adoption or game hooks."""
import hashlib
import json
from pathlib import Path

HERE=Path(__file__).resolve().parent


def require_validation():
    receipt=HERE/'SUMMARY_QUALIFICATION.json'
    result=json.loads(receipt.read_text(encoding='utf-8'))
    identity={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
              for name in ('failure_summarize.py','test_failure_summarize.py')}
    if not result.get('passed') or result.get('identity')!=identity or len(result.get('checks',[]))<9:
        raise RuntimeError('current offline failure-summary fixture is missing or stale')
    return dict(receipt=str(receipt),identity=identity,
                scope='pure offline generation/status coverage, no new failure kernel adoption')
