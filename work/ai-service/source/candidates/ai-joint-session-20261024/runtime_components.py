"""The selected execution components, shared by launch, identity and gates."""
from pathlib import Path
import runpy

ROOT = Path(__file__).resolve().parent.parent
MAILBOX_REASONS = {15:'guarded_geometry_read_fault',16:'readset_descriptor_or_range'}
COMPONENTS = {
    'local': dict(worker='ai-worker-prepared-20261024/local_worker.exe',
        service='ai-worker-prepared-20261024/service.py',
        plan='ai-worker-prepared-20261024/plan.py',
        mailbox='ai-owner-readset-host-20261024/mailbox.py',
        payload='ai-owner-readset-20261024/payload.py'),
    'cluster': dict(worker='ai-worker-goal-terminal-20261024/cluster_worker.exe',
        service='ai-worker-goal-terminal-20261024/service.py'),
}
QUALIFICATIONS = ('ai-worker-prepared-20261024','ai-session-telemetry-20261024',
    'ai-session-identity-20261024','ai-owner-readset-20261024','ai-owner-readset-host-20261024',
    'ai-resident-owner-20261024','ai-shared-slices-20261024')
EXTRA_FILES = ('ai-worker-prepared-20261024/transport.py',
    'ai-worker-prepared-20261024/worker_prepared_review.py',
    'ai-session-telemetry-20261024/session_telemetry.py',
    'ai-session-identity-20261024/session_identity.py',
    'ai-owner-readset-host-20261024/backend.py',
    'ai-owner-readset-host-20261024/native_mailbox.dll',
    'ai-owner-readset-20261024/readset_codegen.py',
    'ai-owner-readset-20261024/layout.py',
    'ai-resident-owner-20261024/local/observer_timed.exe',
    'ai-resident-owner-20261024/cluster/observer_timed.exe',
    'ai-shared-slices-20261024/publisher_connection.py',
    'ai-shared-slices-20261024/shared_mapping.py',
    'ai-shared-slices-20261024/shared_access.dll')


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
    return dict(protocol='joint-explicit-session-v1',selected=COMPONENTS,
        computeThreadCap=4,perLaneThreadCap=2,validationMode='qualified-full',
        nativeMailboxAbiChanged='local-ORS1-in-reserved-tail',
        publisherCopy='dirty-page-v1-full-proof',
        workerReplyProtocol='local-RES3-cluster-RES2',
        geometryValidation='original-owner-before-adopt-and-host-proof-after-release')
