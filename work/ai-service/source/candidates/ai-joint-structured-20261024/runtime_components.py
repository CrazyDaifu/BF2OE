"""The selected execution components, shared by launch, identity and gates."""
from pathlib import Path
import runpy

ROOT = Path(__file__).resolve().parent.parent
COMPONENTS = {
    'local': dict(worker='ai-worker-prepared-20261024/local_worker.exe',
        service='ai-worker-prepared-20261024/service.py',
        plan='ai-worker-prepared-20261024/plan.py',
        mailbox='ai-local-read-batch-20261024/mailbox.py'),
    'cluster': dict(worker='ai-worker-goal-terminal-20261024/cluster_worker.exe',
        service='ai-worker-goal-terminal-20261024/service.py'),
}
QUALIFICATIONS = ('ai-worker-prepared-20261024', 'ai-session-telemetry-20261024')
EXTRA_FILES = ('ai-worker-prepared-20261024/transport.py',
    'ai-worker-prepared-20261024/worker_prepared_review.py',
    'ai-session-telemetry-20261024/session_telemetry.py')


def path(lane, name):
    return ROOT/COMPONENTS[lane][name]


def files():
    return sorted({ROOT/value for lane in COMPONENTS.values() for value in lane.values()}
        | {ROOT/value for value in EXTRA_FILES}
        | {ROOT/name/'qualification.py' for name in QUALIFICATIONS})


def require_validation():
    return {name:runpy.run_path(str(ROOT/name/'qualification.py'))['require_validation']()
        for name in QUALIFICATIONS}


def describe():
    return dict(protocol='joint-structured-v1',selected=COMPONENTS,
        computeThreadCap=4,perLaneThreadCap=2,validationMode='qualified-full',
        nativeMailboxAbiChanged=False,workerReplyProtocol='local-RES3-cluster-RES2')
