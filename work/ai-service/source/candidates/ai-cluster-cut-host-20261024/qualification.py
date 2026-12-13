"""Read-only source/input identity gate for the focused CUT1 host receipt."""
import hashlib
import json
from pathlib import Path

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent.parent.parent
FILES=(
    'ai-cluster-cut-host-20261024/mailbox.py','ai-cluster-cut-host-20261024/return_mailbox.py','ai-cluster-cut-host-20261024/cut_certificate.py',
    'ai-cluster-cut-host-20261024/cut_layout.py','ai-cluster-cut-host-20261024/qualification.py',
    'ai-cluster-cut-host-20261024/test_host.py',
    'ai-cluster-goal-terminal-20261024/mailbox.py','ai-cluster-goal-terminal-20261024/dynamic_overlay.py',
    'ai-cluster-goal-terminal-20261024/native_checks.py',
    'ai-cluster-goal-terminal-20261024/cluster_checks.cpp',
    'ai-cluster-goal-terminal-20261024/payload.py','ai-path-expanded-20261023/payload.py',
    'ai-numeric-shadow-20261021/payload.py',
    'ai-cluster-cut-20261024/payload.py','ai-cluster-cut-20261024/return_codegen.py','ai-cluster-cut-20261024/cut_codegen.py',
    'ai-cluster-cut-20261024/layout.py')

def identity():
    return {str((HERE.parent/name).relative_to(ROOT)).replace('\\','/'):
        hashlib.sha256((HERE.parent/name).read_bytes()).hexdigest() for name in FILES}

def require_validation():
    current=identity()
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        result=json.loads(path.read_text(encoding='utf-8'))
        if result.get('passed') and result.get('actual_native_interop') and result.get('identity')==current:
            for name,value in result.get('inputs',{}).items():
                if hashlib.sha256((ROOT/name).read_bytes()).hexdigest()!=value:
                    raise RuntimeError('cut host receipt input changed: '+name)
            return dict(fixture=str(path),identity=current,
                scope='Owned CUT1 certificate validation, reserved layout and focused host/proof boundaries; not game/native-strategy acceptance.')
    raise RuntimeError('CUT1 host lacks a matching focused receipt')

