"""One isolated local/cluster controller for a jointly owned test session."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import threading
import time
from process_guard import ProcessGuard
from session_lock import SessionLease
from worker_lifetime import wrap_service
import bridge_support
import runtime_components

from telemetry_component import LaneTelemetry
from identity_component import session_nonce
from process_policy import require_owner_read_policy
from process_guard import current_identity
from session_mode import owner_path
from session_guard import SessionGuard

HERE = Path(__file__).resolve().parent
SOURCES = dict(local='ai-path-expanded-20261023', cluster='ai-cluster-pending-20261023')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def save(path, value):
    path = Path(path)
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
    os.replace(temporary, path)


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def wait(path, session, timeout=90):
    until = time.monotonic() + timeout
    while not path.exists():
        if (session/'STOP').exists():
            raise RuntimeError('joint session stopped before stage admission')
        if time.monotonic() > until:
            raise TimeoutError('joint stage deadline: ' + str(path))
        time.sleep(.01)
    if (session/'STOP').exists():
        raise RuntimeError('joint session stopped')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('lane', choices=SOURCES)
    parser.add_argument('--session', type=Path)
    parser.add_argument('--validate', action='store_true')
    args = parser.parse_args()
    source = HERE.parent/SOURCES[args.lane]
    sys.path.insert(0, str(source))
    if args.lane == 'local':
        sys.path.insert(0, str(HERE.parent/'ai-local-controller-20261023'))
    import run
    if args.lane == 'local':
        run = load('bridge_local_runtime', HERE/'local_runtime.py')
        run.native.payload = load('local_snapshot_payload', runtime_components.path('local','payload'))
        run.Tracker = load('material_local_controller',runtime_components.path('local','controller')).Tracker
    transport = load('binary_worker_transport', HERE.parent/'ai-worker-transport-20261024'/'service.py')
    if args.lane == 'local':
        binary_publisher = load('binary_local_publisher', HERE/'publisher.py')
        binary_publisher.plan_module = load('worker_prepared_plan',runtime_components.path('local','plan'))
        binary_publisher.HERE = HERE/'local'
        run.Publisher = binary_publisher.Publisher
        run.plan_module = binary_publisher.plan_module
        run.mailbox = load('native_local_mailbox', runtime_components.path('local','mailbox'))
        run.mailbox.REASONS.update(runtime_components.MAILBOX_REASONS)
        run.mailbox._PLAN_HELPER = binary_publisher.plan_module
    else:
        run = load('joint_cluster_runtime', HERE/'cluster_runtime.py')
        expanded = HERE.parent/'ai-cluster-goal-terminal-20261024'
        run.payload = load('expanded_cluster_payload', runtime_components.path('cluster','payload'))
        previous_payload = sys.modules.get('payload')
        sys.modules['payload'] = run.payload
        try:
            run.mailbox = load('expanded_cluster_mailbox', runtime_components.path('cluster','mailbox'))
        finally:
            sys.modules['payload'] = previous_payload
        run.realtime_reader = load('expanded_cluster_reader', expanded/'realtime_reader.py')
        run.overlay = load('owned_cluster_overlay', expanded/'dynamic_overlay.py')
        run.observe.payload = run.payload
        # mailbox imports payload by its ordinary name; explicitly bind the
        # new layout after isolated loading to avoid reusing variant28.
        run.mailbox.payload = run.payload
        binary_connection = load('shared_publisher_connection', HERE/'publisher_connection.py')
        class ClusterConnection(binary_connection.Connection):
            def __init__(self, allocation, out):
                super().__init__(allocation, out, variant=29)
        run.Connection = ClusterConnection
    run.Clock = transport.Clock
    prep_spec = importlib.util.spec_from_file_location('compact_cluster_preparation',
        HERE.parent/'ai-cluster-preparation-small-20261023'/'preparation.py')
    preparation = importlib.util.module_from_spec(prep_spec)
    prep_spec.loader.exec_module(preparation)
    if args.lane == 'local':
        run.WARMUP = HERE.parent/'ai-preparation-address-20261023'/'warmup.py'
    transport = load('selected_lane_transport',runtime_components.path(args.lane,'service'))
    run.Service = wrap_service(transport.Service)
    native = run.native if args.lane == 'local' else run.observe
    if args.validate:
        selected = runtime_components.require_validation()
        # Existing unchanged baseline receipts and new component receipts cover
        # different contracts. Neither is a substitute for the joint gate.
        print(json.dumps(dict(selected=selected,base=native.require_validation(),
            worker=load('worker_qualification', HERE.parent/'ai-worker-transport-20261024/qualification.py').require_validation(),
            compute=load('compute_qualification', HERE.parent/'ai-compute-batch-20261024/qualification.py').require_validation(),
            publisher=load('publisher_qualification', HERE.parent/'ai-publisher-batch-20261024/qualification.py').require_validation(),
            native_io=load('native_io_qualification', HERE.parent/'ai-native-io-20261024/qualification.py').require_validation(),
            native_mailbox=load('native_mailbox_qualification', HERE.parent/'ai-local-read-batch-20261024/qualification.py').require_validation(),
            local_terminal=load('local_terminal_qualification', HERE.parent/'ai-local-terminal-20261024/qualification.py').require_validation(),
            local_worker=load('local_worker_qualification', HERE.parent/'ai-worker-local-terminal-20261024/qualification.py').require_validation(),
            plan=load('plan_qualification', HERE.parent/'ai-native-plan-20261024/qualification.py').require_validation())))
        return
    session = args.session.resolve()
    config = read(session/'SESSION.json')
    run.EXECUTION_IDENTITY = config['identity']
    out = session/args.lane
    out.mkdir(exist_ok=True)
    metadata = config['metadata'][args.lane]
    pid = metadata['pid']
    telemetry = LaneTelemetry(session/'telemetry',pid=pid,creation_ticks=config['creation_ticks'],
        nonce=session_nonce(config),lane=args.lane)
    control = ProcessGuard(**config['controller'])
    lane_lease = SessionLease(pid, config['creation_ticks'], 'Lane_' + args.lane)
    services = {}
    finished = threading.Event()
    view = None
    native.NATIVE = owner_path(args.lane)
    native.identity_gate.attach = bridge_support.attach
    if args.lane == 'local':
        binary_publisher.HERE = HERE/'local'
    else:
        import connection
        connection.HERE = HERE/'cluster'
    formal = out/('capture' if args.lane == 'local' else 'formal')

    def ensure_control():
        if not control.alive():
            (session/'STOP').touch()
            save(out/'CONTROLLER_LOST.json', dict(controller=config['controller']))
        if (session/'STOP').exists():
            raise RuntimeError('joint controller stopped; no further stage admission')

    def stop_watcher():
        sent = set()
        while not finished.wait(.02):
            try:
                if not control.alive():
                    (session/'STOP').touch()
                    save(out/'CONTROLLER_LOST.json', dict(controller=config['controller']))
                if not (session/'STOP').exists():
                    continue
                for folder in (*out.glob('preparation*'), formal):
                    if not folder.is_dir():
                        continue
                    allocation = folder/'ALLOCATED.json'
                    if folder in sent or not allocation.exists():
                        continue
                    a = read(allocation)
                    # A completed prepare allocation may already be freed.
                    if (folder/'CAPTURE.json').exists():
                        sent.add(folder)
                        continue
                    owner = native.NATIVE
                    result = subprocess.run([str(owner), '--request-stop', str(pid),
                        str(a['creation_ticks']), str(a['allocation_base'])],
                        capture_output=True, text=True, timeout=7)
                    if result.returncode:
                        raise RuntimeError(result.stderr or result.stdout)
                    save(out/('STOP_SENT_' + folder.name.upper() + '.json'), dict(sent=True))
                    sent.add(folder)
            except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as exc:
                save(out/'STOP_RETRY.json', dict(error=str(exc)))

    watcher = threading.Thread(target=stop_watcher, daemon=True)
    watcher.start()
    try:
        wait(session/('PREPARE_' + args.lane.upper()), session)
        ensure_control()
        reader_args = (pid,) if config['fixture'] else (pid, metadata['process_started_utc'])
        with native.helper.ProcessReader(*reader_args) as reader:
            if reader.creation_ticks != config['creation_ticks']:
                raise ValueError('joint process creation identity changed')
            save(out/'OWNER_READ_POLICY.json',require_owner_read_policy(pid,reader.creation_ticks))
            if args.lane == 'local':
                if config['fixture'] and not config.get('exercise_preparation'):
                    specs = [(metadata['tree'], metadata.get('polygon_count', 2),
                              metadata['rows'], metadata['neighbors'], metadata['costobject'])]
                else:
                    def capture_prepare(pid, seconds, folder):
                        ensure_control()
                        result = bridge_support.prepare_local(native, native.payload, metadata, reader,
                            config.get('preparation_seconds', seconds), folder/('preparation-'+str(time.time_ns())), save)
                        ensure_control()
                        return result
                    warmup = run.prepare_requests(pid, out, capture=capture_prepare)
                    specs = run.specs_from(warmup)
                    save(out/'WARMUP.json', dict(capture=str(warmup)))
                ensure_control()
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                maps = run.prepare_maps(out/'before', snap)
            else:
                if config['fixture'] and not config.get('exercise_preparation'):
                    specs = [(metadata['tree'], metadata['graph'], 0, metadata['cluster_count'],
                              metadata['cluster_ptr'], metadata['portal_count'], metadata['portal_ptr'], 0)]
                    prepared = None
                else:
                    # Static hooks are permanent; preparation uses the same
                    # lane with its prepared-map allowlist empty (no offload).
                    prepared, _ = run.phase(metadata, reader, config.get('preparation_seconds', 8), out/'preparation')
                    selected = {}
                    for r in prepared.requests.values():
                        if 'ready_event' in r:
                            e = r['ready_event']
                            selected[r['graph'], r['selector'] & 65535] = (r['tree'], r['graph'],
                                r['selector'] & 65535, e['w2'], e['w3'], e['w4'], e['w5'], 0)
                    ensure_control()
                    specs = list(selected.values())
                    if not specs:
                        raise ValueError('no cluster requests during joint preparation')
                ensure_control()
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                maps = run.prepare_graphs(out/'before', snap)
                if prepared:
                    for key, m in maps.items():
                        m['runtime_selectors'] = sorted({r['selector'] for r in prepared.requests.values()
                            if (r['graph'], r['selector'] & 65535) == key and r.get('ready_event')})
            if not 1 <= len(maps) <= 2:
                raise ValueError('joint experiment supports 1..2 owned maps per lane; thread cap is 2')
            ensure_control()
            clock = run.Clock()
            count = 2 if len(maps) == 1 else 1
            for key, m in maps.items():
                ensure_control()
                graph = m['graph'] if args.lane == 'local' else m['graph_file']
                worker = runtime_components.path(args.lane,'worker')
                services[key] = run.Service(worker, graph, count, m['generation'], clock)
                ready = services[key].ready_value
                if not ready.get('ready') or ready['graph_generation'] != m['generation']:
                    raise ValueError('joint worker READY/generation mismatch')
                original_drain = services[key].drain
                def guarded_drain(drain=original_drain):
                    try:
                        if (session/('FAIL_' + args.lane.upper())).exists():
                            raise RuntimeError('injected joint worker failure: ' + args.lane)
                        return drain()
                    except BaseException:
                        (session/'STOP').touch()
                        raise
                services[key].drain = guarded_drain
            actual_threads = sum(s.ready_value['actual_threads'] for s in services.values())
            if actual_threads > 2:
                raise ValueError('joint lane actual worker thread cap exceeded')
            save(out/'READY.json', dict(pid=pid, creation_ticks=reader.creation_ticks,
                worker_threads=actual_threads, maps=len(maps), prepared=True,
                worker_pids=[service.process.pid for service in services.values()]))
            wait(session/'FORMAL', session)
            ensure_control()
            view = bridge_support.shared_reader(reader, formal/'ALLOCATED.json')
            run.TELEMETRY = telemetry
            run.RESIDENT_CONFIG = config
            run.PUBLISHER_IDENTITY = current_identity()
            save(out/'PUBLISHER_IDENTITY.json',run.PUBLISHER_IDENTITY)
            run.SESSION_GUARD = SessionGuard(args.lane,maps,session,out,save,
                config.get('resource_limits')) if config.get('resident') else None
            if args.lane == 'local':
                command = [sys.executable, '-X', 'utf8', '-B', str(HERE/'local_capture.py'), str(session)]
                capture, tracker, summary = run.live_phase(pid, config['seconds'], out, maps, services,
                    clock, view, command=command)
                adopted = summary['adoption']['adopted']+summary['adoption']['terminal_adopted']
                failure = load('native_failure_coverage', HERE.parent/'ai-failure-owned-20261024/failure_summarize.py')
                save(out/'FAILURE_COVERAGE.json', failure.summarize(read(out/'STREAM_REQUESTS.json'),
                    read(out/'STREAM_EVENTS.json')))
                if summary.get('pending_abort'):
                    save(out/'SUMMARY.json',summary)
                    raise RuntimeError('local pending requested joint stop: '+str(summary['pending_abort']['reason']))
            else:
                original_build = run.payload.build
                def joint_build(allocation, module):
                    data = bytearray(original_build(allocation, module))
                    struct.pack_into('<I', data, 0x58, 1)
                    return bytes(data)
                run.payload.build = joint_build
                tracker, summary = run.phase(metadata, view, config['seconds'], formal, maps, services)
                save(out/'SUMMARY.json', summary)
                if not summary['passed']:
                    raise RuntimeError('cluster requested joint stop: ' + str(summary['abort_reason']))
                adopted = summary['adopted']+summary['terminal_adopted']
            save(out/'SHARED_READER_METRICS.json', view.metrics)
            view.close()
            save(out/'SUMMARY.json', summary)
            save(out/'DONE.json', dict(passed=True, adopted=adopted, worker_threads=actual_threads))
    except BaseException as exc:
        save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        (session/'STOP').touch()
        raise
    finally:
        if view is not None:
            view.close()
        cleanup_errors = []
        for service in services.values():
            try:
                service.finish()
            except Exception as exc:
                cleanup_errors.append(str(exc))
        save(out/'WORKER_EXIT.json', dict(pids=[service.process.pid for service in services.values()],
            exit_codes=[service.process.poll() for service in services.values()], errors=cleanup_errors,
            transport=[service.metrics() for service in services.values()]))
        finished.set()
        watcher.join(timeout=10)
        if watcher.is_alive():
            cleanup_errors.append('stop watcher did not exit')
        if telemetry.last_error:
            cleanup_errors.append('AI live telemetry write failed: '+telemetry.last_error)
        control.close()
        if cleanup_errors:
            save(out/'WORKER_CLEANUP_ERROR.json', dict(errors=cleanup_errors))
            (session/'STOP').touch()
            save(out/'ERROR.json', dict(type='CleanupError', error='; '.join(cleanup_errors)))
        lane_lease.close()
        if cleanup_errors:
            raise RuntimeError('lane cleanup failed: ' + '; '.join(cleanup_errors))


if __name__ == '__main__':
    main()
