"""The selected execution components, shared by launch, identity and gates."""
from pathlib import Path
import runpy

ROOT = Path(__file__).resolve().parent.parent
SHARED = ROOT/'ai-shared-batch-lock-20261024'
MAILBOX_REASONS = {15:'guarded_owner_read_fault',16:'readset_descriptor_or_range'}
COMPONENTS = {
    'local': dict(worker='ai-worker-material-20261024/local_worker.exe',
        service='ai-worker-material-20261024/service.py',
        controller='ai-local-pending-host-20261024/controller.py',
        plan='ai-local-material-20261024/plan.py',
        mailbox='ai-owned-cost-host-20261024/mailbox.py',
        payload='ai-local-return-20261026/payload.py',
        hold='ai-local-return-20261026/hold_state.py'),
    'cluster': dict(worker='ai-worker-cluster-cut-20261024/cluster_worker.exe',
        service='ai-worker-cluster-cut-20261024/service.py',
        payload='ai-cluster-cut-20261024/payload.py',
        mailbox='ai-cluster-cut-host-20261024/mailbox.py'),
}
# Native dependencies of the shipped local and cluster lanes. The old
# candidate qualification path keeps its separate development file list.
PRODUCT_BINARIES = frozenset((
    'ai-aidll-bridge-20261024/output/AIDLL.dll',
    'ai-boundary-cost-20261021/clock_probe.exe',
    'ai-cluster-goal-terminal-20261024/cluster_checks.dll',
    'ai-cluster-pending-20261023/snapshot.exe',
    'ai-native-plan-20261024/native_plan.dll',
    'ai-owned-cost-host-20261024/native_mailbox.dll',
    'ai-owned-cost-snapshot-20261024/snapshot.exe',
    'ai-path-expanded-20261023/clock_bridge.dll',
    'ai-resident-owner-20261024/local/observer_timed.exe',
    'ai-resident-owner-20261024/cluster/observer_timed.exe',
    'ai-shared-batch-lock-20261024/shared_access.dll',
    COMPONENTS['local']['worker'],
    COMPONENTS['cluster']['worker'],
))
QUALIFICATIONS = ('ai-worker-prepared-20261024','ai-session-telemetry-20261024',
    'ai-session-identity-20261024','ai-owner-readset-20261024','ai-owner-readset-host-20261024',
    'ai-resident-owner-20261024','ai-shared-batch-lock-20261024',
    'ai-owner-cost-readset-20261024','ai-owned-cost-host-20261024',
    'ai-owned-cost-snapshot-20261024','ai-worker-material-20261024',
    'ai-local-material-20261024','ai-material-fixture-20261024',
    'ai-worker-cluster-cut-20261024','ai-cluster-cut-20261024','ai-cluster-cut-host-20261024','ai-cluster-goal-terminal-20261024','ai-cut-fixture-20261024',
    'ai-local-pending-20261024','ai-local-return-20261026','ai-local-pending-host-20261024','ai-local-pending-fixture-20261024')
EXTRA_FILES = (
    'ai-worker-transport-20261024/worker_execution_observation.hpp',
    'ai-worker-transport-20261024/graph_registry.hpp',
    'ai-native-timing-20261028/advance_timing.py',
    'ai-native-timing-20261028/timing_codegen.py',
    'ai-native-timing-20261028/updater_timing.py',
    'ai-path-expanded-20261023/retirement_event.py',
    'ai-local-return-20261026/return_codegen.py',
    'ai-local-return-20261026/return_mailbox.py',
    'ai-local-return-20261026/hold_codegen.py',
    'ai-local-return-20261026/hold_layout.py',
    'ai-local-return-20261026/layout.py',
    'ai-local-return-20261026/readset_codegen.py',
    'ai-local-return-20261026/cost_codegen.py',
    'ai-worker-prepared-20261024/transport.py',
    'ai-worker-prepared-20261024/plan.py',
    'ai-worker-prepared-20261024/worker_prepared_review.py',
    'ai-session-telemetry-20261024/session_telemetry.py',
    'ai-session-identity-20261024/session_identity.py',
    'ai-owner-readset-host-20261024/backend.py',
    'ai-owner-readset-host-20261024/native_mailbox.dll',
    'ai-owner-readset-20261024/readset_codegen.py',
    'ai-owner-readset-20261024/layout.py',
    'ai-resident-owner-20261024/local/observer_timed.exe',
    'ai-resident-owner-20261024/cluster/observer_timed.exe',
    'ai-shared-batch-lock-20261024/publisher_connection.py',
    'ai-shared-batch-lock-20261024/shared_mapping.py',
    'ai-shared-batch-lock-20261024/shared_access.dll',
    'ai-owned-cost-host-20261024/backend.py',
    'ai-owned-cost-host-20261024/plan.py',
    'ai-owned-cost-host-20261024/native_mailbox.dll',
    'ai-owned-cost-host-20261024/native_mailbox.cpp',
    'ai-owned-cost-host-20261024/cost_descriptor.py',
    'ai-owner-cost-readset-20261024/readset_codegen.py',
    'ai-owner-cost-readset-20261024/cost_codegen.py',
    'ai-owner-cost-readset-20261024/layout.py',
    'ai-owned-cost-snapshot-20261024/snapshot.exe',
    'ai-worker-material-20261024/transport.py',
    'ai-local-material-20261024/material.py',
    'ai-local-material-20261024/oracle_plan.py',
    'ai-local-material-20261024/numeric_review.py',
    'ai-cluster-cut-20261024/cut_codegen.py',
    'ai-cluster-cut-20261024/return_codegen.py',
    'ai-cluster-cut-host-20261024/return_mailbox.py',
    'ai-cluster-goal-terminal-20261024/payload.py',
    'ai-cluster-goal-terminal-20261024/mailbox.py',
    'ai-cluster-goal-terminal-20261024/realtime_reader.py',
    'ai-cluster-goal-terminal-20261024/dynamic_overlay.py',
    'ai-cluster-goal-terminal-20261024/native_checks.py',
    'ai-cluster-goal-terminal-20261024/cluster_checks.cpp',
    'ai-cluster-goal-terminal-20261024/cluster_checks.dll',
    'ai-joint-cancel-race-20261024/retention.py',
    'ai-cluster-cut-20261024/layout.py',
    'ai-cluster-cut-host-20261024/cut_layout.py',
    'ai-cluster-cut-host-20261024/cut_certificate.py',
    'ai-worker-cluster-cut-20261024/transport.py',
    'ai-cut-fixture-20261024/fixture_joint.exe',
    'ai-local-pending-20261024/hold_codegen.py',
    'ai-local-pending-20261024/hold_layout.py',
    'ai-local-pending-20261024/readset_codegen.py',
    'ai-local-pending-20261024/cost_codegen.py',
    'ai-local-pending-20261024/layout.py',
    'ai-local-pending-host-20261024/pending_policy.py',
    'ai-local-pending-fixture-20261024/fixture_joint.exe',
    'ai-joint-cancel-race-20261024/runtime_components.py',
    'ai-joint-cancel-race-20261024/lane.py',
    'ai-joint-cancel-race-20261024/cluster_runtime.py',
    'ai-joint-cancel-race-20261024/local_capture.py',
    'ai-joint-cancel-race-20261024/local_runtime.py',
    'ai-joint-cancel-race-20261024/runtime_telemetry.py',
    'ai-joint-cancel-race-20261024/controller_timing.py',
    'ai-joint-cancel-race-20261024/idle_poll.py',
    'ai-joint-cancel-race-20261024/telemetry_component.py',
    'ai-joint-cancel-race-20261024/map_support.py',
    'ai-joint-cancel-race-20261024/worker_pool.py')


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
    return dict(protocol='joint-local-native-return-v1',selected=COMPONENTS,
        computeThreadCap=4,perLaneThreadCap=2,validationMode='qualified-full',
        nativeMailboxAbiChanged='local-ORS1-CST1-and-cluster-CUT2-in-reserved-tail',
        publisherCopy='dirty-page-v1-full-proof',publisherLock='persistent-handle-per-batch',
        workerReplyProtocol='local-RES4-cluster-RES5',
        geometryValidation='original-owner-before-adopt-and-host-proof-after-release',
        costValidation='prepared-pointer-descriptor-and-guarded-owner-current-values',
        materialInput='request-bound-max-two-endpoint-observations-not-whole-map-epoch',
        clusterCut='current-live-directed-closure-8192-rows-65536-portals-not-future-open-timing',
        clusterNativeReturn='CNR1-exact-owner-GEN-unadvanced-request-return-not-path-adoption',
        localPending='proven-caller-owned-map-fresh-unadvanced-held-no-timeout-fallback')
