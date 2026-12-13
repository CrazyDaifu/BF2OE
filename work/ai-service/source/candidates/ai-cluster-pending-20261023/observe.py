"""Cluster-only observer helpers; no live game access on import."""
from pathlib import Path
import hashlib
import importlib.util
import json
import subprocess
import payload
import identity_gate

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
spec=importlib.util.spec_from_file_location('cluster_runtime_helpers',HERE.parent/'ai-blend-batch-20261021/observe.py')
helper=importlib.util.module_from_spec(spec);spec.loader.exec_module(helper)
save=helper.save
NATIVE=HERE/'observer_timed.exe'
def read(path):return json.loads(Path(path).read_text(encoding='utf-8-sig'))
def invoke(*args):
    p=subprocess.run([str(NATIVE),*map(str,args)],capture_output=True,text=True)
    if p.returncode:raise RuntimeError(p.stderr.strip() or p.stdout.strip())
    return json.loads(p.stdout)
def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in ('payload.py','observer_timed.exe','mailbox.py','worker.exe')}
def require_validation():
    current=identity()
    required={'pending_normal','pending_grow','pending_empty','native','unknown_caller','unprepared_map','cancel_pending','stop_held','worker_failure','identity_fault'}
    receipts={}
    for p in sorted((HERE/'pending-results').glob('*/RESULT.json'),reverse=True):
        r=read(p)
        if r.get('passed') and r.get('candidate_identity')==current:
            receipts.setdefault(r['case'],str(p))
    if required.issubset(receipts):return dict(pending_integrations=receipts)
    raise RuntimeError('非阻塞cluster候选缺少匹配的pending/取消/失败退出人工回执，未访问BF2：'+','.join(sorted(required-set(receipts))))
