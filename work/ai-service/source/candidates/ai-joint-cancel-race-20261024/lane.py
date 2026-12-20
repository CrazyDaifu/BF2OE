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
import traceback
from process_guard import ProcessGuard, current_identity
from session_lock import SessionLease
from worker_lifetime import wrap_service
import bridge_support
import runtime_components
from ail2_command_pipe import LaneRetirementJournal
import affinity_component
import map_support
import worker_pool
from product_preparation import Discovery, snapshot_specs, capture_only_record

from telemetry_component import LaneTelemetry
from identity_component import session_nonce
from process_policy import require_owner_read_policy
from process_guard import current_identity
from session_mode import owner_path,payload_debug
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


def save_first_error(out, value, primary=None):
    path=Path(out)/'ERROR.json'
    def persist(path,value):
        if path.exists():
            prior=read(path)
            # A lower runtime may have persisted this same primary exception.
            if not prior.get('traceback') and prior.get('error')==value.get('error'):
                prior['traceback']=value.get('traceback')
                save(path,prior)
            return
        save(path,value)
    return bridge_support.save_diagnostic(persist,path,value,primary)


def wait(path, session, timeout=90):
    until = None if timeout is None else time.monotonic() + timeout
    while not path.exists():
        if (session/'STOP').exists():
            raise RuntimeError('joint session stopped before stage admission')
        if until is not None and time.monotonic() > until:
            raise TimeoutError('joint stage deadline: ' + str(path))
        time.sleep(.01)
    if (session/'STOP').exists():
        raise RuntimeError('joint session stopped')


def configure_local_publisher(run):
    """Bind the selected numerical planner and its mailbox helper together."""
    binary_publisher = load('binary_local_publisher', HERE/'publisher.py')
    binary_publisher.plan_module = load('worker_prepared_plan',runtime_components.path('local','plan'))
    binary_publisher.HERE = HERE/'local'
    run.Publisher = binary_publisher.Publisher
    run.plan_module = binary_publisher.plan_module
    run.mailbox = load('native_local_mailbox', runtime_components.path('local','mailbox'))
    run.mailbox.REASONS.update(runtime_components.MAILBOX_REASONS)
    run.mailbox._PLAN_HELPER = binary_publisher.plan_module
    return binary_publisher


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('lane', choices=SOURCES)
    parser.add_argument('--session', type=Path)
    parser.add_argument('--validate', action='store_true')
    parser.add_argument('--capture-only', action='store_true',
                        help='bounded diagnostic capture and owned snapshot; never starts workers')
    args = parser.parse_args()
    max_async_maps = (map_support.LOCAL_MAX_ASYNC_MAPS if args.lane == 'local'
                      else map_support.CLUSTER_MAX_ASYNC_MAPS)
    source = HERE.parent/SOURCES[args.lane]
    sys.path.insert(0, str(source))
    if args.lane == 'local':
        sys.path.insert(0, str(HERE.parent/'ai-local-controller-20261023'))
    import run
    if args.lane == 'local':
        run = load('bridge_local_runtime', HERE/'local_runtime.py')
        run.native.payload = load('local_snapshot_payload', runtime_components.path('local','payload'))
    transport = load('binary_worker_transport', HERE.parent/'ai-worker-transport-20261024'/'service.py')
    if args.lane == 'local':
        binary_publisher = configure_local_publisher(run)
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
                super().__init__(allocation, out, variant=run.payload.VARIANT)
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
    if args.capture_only and (not config.get('service_mode') or config.get('fixture')):
        raise ValueError('capture-only requires a live product service session')
    if config.get('service_mode'):
        lane_identity=current_identity()
        os.environ['BF2OE_AIL2_LANE_PID']=str(lane_identity['pid'])
        os.environ['BF2OE_AIL2_LANE_CREATION']=str(lane_identity['creation_ticks'])
        os.environ['BF2OE_AIL2_STOP_PATH']=str(session/'STOP')
    run.EXECUTION_IDENTITY = config['identity']
    out = session/args.lane
    out.mkdir(exist_ok=True)
    metadata = config['metadata'][args.lane]
    pid = metadata['pid']
    telemetry = LaneTelemetry(session/'telemetry',pid=pid,creation_ticks=config['creation_ticks'],
        nonce=session_nonce(config),lane=args.lane,
        source_kind='product-live' if config.get('service_mode') else 'reference-live')
    control = ProcessGuard(**config['controller'])
    lane_lease = SessionLease(pid, config['creation_ticks'], 'Lane_' + args.lane)
    services = {}
    owned_workers = []
    finished = threading.Event()
    view = None
    native.NATIVE = owner_path(args.lane)
    debug=payload_debug(config)
    # Product monitoring uses validated compact receipts regardless of UI debug.
    # Offline harnesses retain their explicit full-proof mode.
    if config.get('service_mode'):
        import retention
        retention.BOUNDED_MONITOR=True
    run.VALIDATION_DEBUG=debug
    native.payload.DEBUG_ENABLED=debug
    if args.lane=='local':binary_publisher.DEBUG_ENABLED=debug
    else:run.payload.DEBUG_ENABLED=debug
    native.identity_gate.attach = bridge_support.attach
    if args.lane == 'local':
        binary_publisher.HERE = HERE/'local'
    else:
        import connection
        connection.HERE = HERE/'cluster'
    formal = out/('capture' if args.lane == 'local' else 'formal')
    native_fallbacks = {}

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
    retirement=LaneRetirementJournal(session,args.lane,config,current_identity()) if config.get('service_mode') else None
    target_admission_entered=False
    cancelled_before_target=False
    primary_error=None
    target_guard=None
    try:
        wait(session/('PREPARE_' + args.lane.upper()), session,timeout=None if config.get('service_mode') else 90)
        ensure_control()
        reader_args = (pid,) if config['fixture'] else (pid, metadata['process_started_utc'])
        target_admission_entered=True  # first target access; before this only controller/IPC setup.
        if retirement:
            target_guard=ProcessGuard(pid,config['creation_ticks'])
        with native.helper.ProcessReader(*reader_args) as reader:
            if reader.creation_ticks != config['creation_ticks']:
                raise ValueError('joint process creation identity changed')
            save(out/'OWNER_READ_POLICY.json',require_owner_read_policy(pid,reader.creation_ticks))
            if args.lane == 'local':
                if config['fixture'] and not config.get('exercise_preparation'):
                    specs = [(metadata['tree'], metadata.get('polygon_count', 2),
                              metadata['rows'], metadata['neighbors'], metadata['costobject'])]
                else:
                    discovery=(Discovery('local',session,out,config,current_identity(),run.realtime_reader,save,
                        config.get('preparation_seconds',8),max_async_maps,
                        capture_only=args.capture_only,max_wait_seconds=30,sample_limit=2) if config.get('service_mode') else None)
                    def capture_prepare(pid, seconds, folder):
                        ensure_control()
                        prepare_folder=folder/('preparation' if discovery is not None else 'preparation-'+str(time.time_ns()))
                        if retirement:
                            with retirement.native_call(prepare_folder):
                                result = bridge_support.prepare_local(native, native.payload, metadata, reader,
                                    config.get('preparation_seconds', seconds), prepare_folder, save,discovery=discovery)
                        else:
                            result = bridge_support.prepare_local(native, native.payload, metadata, reader,
                                config.get('preparation_seconds', seconds), prepare_folder, save,discovery=discovery)
                        ensure_control()
                        return result
                    warmup = (capture_prepare(pid,8,out) if discovery is not None else
                        run.prepare_requests(pid, out, capture=capture_prepare))
                    if args.capture_only:
                        samples=list(discovery.samples.values())
                        save(out/'CAPTURE_SAMPLES.json',dict(pid=pid,creation_ticks=reader.creation_ticks,samples=samples))
                        specs=snapshot_specs('local',samples,pid,reader.creation_ticks)
                        if not specs:
                            save(out/'CAPTURE_ONLY.json',capture_only_record(discovery,pid,reader.creation_ticks))
                            return
                    else:
                        specs = run.specs_from(warmup)
                    save(out/'WARMUP.json', dict(capture=str(warmup)))
                ensure_control()
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                if args.capture_only:
                    save(out/'CAPTURE_ONLY.json',capture_only_record(discovery,pid,reader.creation_ticks,snap))
                    return
                maps = run.prepare_maps(out/'before', snap)
                maps, native_fallbacks = map_support.select_mapping_prefix(maps)
                save(out/'ASYNC_MAP_POLICY.json', dict(schemaVersion=1,
                    allowlist=[map_support.local_allowlist_entry(m['entry']) for m in maps.values()],
                    nativeFallbacks=[dict(tree=key[0], costObject=key[1], reason=reason)
                        for key, reason in native_fallbacks.items()]))
                save(out/'MAP_SUPPORT.json', dict(maxAsyncMaps=max_async_maps,
                    selected=[dict(tree=key[0], costObject=key[1]) for key in maps],
                    nativeFallbacks=[dict(tree=key[0], costObject=key[1], reason=reason)
                        for key, reason in native_fallbacks.items()]))
            else:
                if config['fixture'] and not config.get('exercise_preparation'):
                    specs = [(metadata['tree'], metadata['graph'], 0, metadata['cluster_count'],
                              metadata['cluster_ptr'], metadata['portal_count'], metadata['portal_ptr'], 0)]
                    prepared = None
                else:
                    # Static hooks are permanent; preparation uses the same
                    # lane with its prepared-map allowlist empty (no offload).
                    if config.get('service_mode'):
                        prepared=Discovery('cluster',session,out,config,current_identity(),run.realtime_reader,save,
                            config.get('preparation_seconds',8),max_async_maps,
                            capture_only=args.capture_only,max_wait_seconds=30,sample_limit=2)
                        with retirement.native_call(out/'preparation'):
                            bridge_support.prepare_local(native,native.payload,metadata,reader,
                                config.get('preparation_seconds',8),out/'preparation',save,discovery=prepared)
                    elif retirement:
                        with retirement.native_call(out/'preparation'):
                            prepared, _ = run.phase(metadata, reader, config.get('preparation_seconds', 8), out/'preparation')
                    else:
                        prepared, _ = run.phase(metadata, reader, config.get('preparation_seconds', 8), out/'preparation')
                    if args.capture_only:
                        samples=list(prepared.samples.values())
                        save(out/'CAPTURE_SAMPLES.json',dict(pid=pid,creation_ticks=reader.creation_ticks,samples=samples))
                        specs=snapshot_specs('cluster',samples,pid,reader.creation_ticks)
                        if not specs:
                            save(out/'CAPTURE_ONLY.json',capture_only_record(prepared,pid,reader.creation_ticks))
                            return
                    else:
                        selected = {}
                        for r in prepared.requests.values():
                            if 'ready_event' in r:
                                e = r['ready_event']
                                selected[r['graph'], r['selector'] & 65535] = (r['tree'], r['graph'],
                                    r['selector'] & 65535, e['w2'], e['w3'], e['w4'], e['w5'], 0)
                        specs = list(selected.values())
                        if not specs:
                            raise ValueError('no cluster requests during joint preparation')
                    ensure_control()
                ensure_control()
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                if args.capture_only:
                    save(out/'CAPTURE_ONLY.json',capture_only_record(prepared,pid,reader.creation_ticks,snap))
                    return
                selected_maps, native_fallbacks = map_support.select_cluster_snapshot_maps(
                    snap['maps'], run.payload)
                selected_snapshot = dict(snap, maps=selected_maps)
                maps = run.prepare_graphs(out/'before', selected_snapshot)
                save(out/'MAP_SUPPORT.json', dict(maxAsyncMaps=max_async_maps,
                    selected=[dict(graph=key[0], selector=key[1]) for key in maps],
                    nativeFallbacks=[dict(graph=key[0], selector=key[1], **value)
                        for key, value in native_fallbacks.items()],
                    clusterCapacityUpperBound='19 + 3*clusters + 5*portals + weights checks; at most 12 bytes/check'))
                if prepared:
                    for key, m in maps.items():
                        m['runtime_selectors'] = sorted({r['selector'] for r in prepared.requests.values()
                            if (r['graph'], r['selector'] & 65535) == key and r.get('ready_event')})
            if len(maps) > max_async_maps:
                raise ValueError('joint asynchronous map selection exceeded worker cap')
            ensure_control()
            clock = run.Clock()
            if maps:
                def before_worker():
                    ensure_control()
                    if retirement:retirement.before_worker()
                pool = worker_pool.SharedPool(args.lane, runtime_components.path(args.lane,'worker'),
                    maps, clock, out, before_worker, owned_workers=owned_workers,
                    compact=(args.lane == 'local' and not debug))
                services.update(pool.endpoints)
            if maps:
                original_route = pool.route
                # Failure files belong to explicit development/fixture runs.
                # Resident product failures arrive through the real pool route.
                fault_marker = (session/('FAIL_' + args.lane.upper())
                    if config.get('fixture') or not config.get('service_mode') else None)
                def guarded_route(route=original_route):
                    try:
                        if fault_marker is not None and fault_marker.exists():
                            raise RuntimeError('injected joint worker failure: ' + args.lane)
                        return route()
                    except BaseException:
                        (session/'STOP').touch()
                        raise
                pool.route = guarded_route
            physical_workers = worker_pool.physical_services(services)
            actual_threads = sum(s.ready_value['actual_threads'] for s in physical_workers)
            if actual_threads > 2:
                raise ValueError('joint lane actual worker thread cap exceeded')
            worker_affinity=[affinity_component.observe_worker_affinity(service.process.pid) for service in physical_workers]
            affinity_ok=bool(worker_affinity) and all(row.get('status')=='confirmed' for row in worker_affinity)
            save(out/'READY.json', dict(pid=pid, creation_ticks=reader.creation_ticks,
                worker_threads=actual_threads, maps=len(maps), prepared=True,
                async_maps=len(maps), async_ready=bool(maps),
                native_fallback_only=not bool(maps), native_fallback_maps=len(native_fallbacks),
                worker_pids=[service.process.pid for service in physical_workers],
                controller_affinity=config.get('controller_affinity'),worker_affinity=worker_affinity,
                affinity_confirmed=affinity_ok,
                affinity_status=('confirmed' if affinity_ok else
                    'no asynchronous maps selected; native fallback only' if not maps else
                    'degraded; actual worker mask unavailable or single-CPU')))
            wait(out/'FORMAL_START' if config.get('service_mode') else session/'FORMAL',
                session,timeout=None if config.get('service_mode') else 90)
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
                if retirement:
                    with retirement.native_call(formal,formal=True):
                        capture, tracker, summary = run.live_phase(pid, config['seconds'], out, maps, services,
                            clock, view, command=command)
                else:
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
                if retirement:
                    with retirement.native_call(formal,formal=True):
                        tracker, summary = run.phase(metadata, view, config['seconds'], formal, maps, services,
                            native_fallbacks=native_fallbacks)
                else:
                    tracker, summary = run.phase(metadata, view, config['seconds'], formal, maps, services,
                        native_fallbacks=native_fallbacks)
                save(out/'SUMMARY.json', summary)
                if not summary['passed']:
                    raise RuntimeError('cluster requested joint stop: ' + str(summary['abort_reason']))
                adopted = summary['adopted']+summary['terminal_adopted']
            save(out/'SHARED_READER_METRICS.json', view.metrics)
            if run.SESSION_GUARD is not None:
                save(out/'SESSION_GUARD_STATUS.json',run.SESSION_GUARD.summary())
            view.close()
            save(out/'SUMMARY.json', summary)
            save(out/'DONE.json', dict(passed=True, adopted=adopted, worker_threads=actual_threads))
    except BaseException as exc:
        primary_error=exc
        if config.get('service_mode') and not target_admission_entered and (session/'STOP').exists():
            cancelled_before_target=True
            return  # finally joins the watcher before the no-target receipt.
        save_first_error(out, dict(type=type(exc).__name__, error=str(exc),traceback=traceback.format_exc(),
            record_write_error=getattr(exc,'diagnostic_write_error',None)),exc)
        (session/'STOP').touch()
        raise
    finally:
        try:
            if view is not None:
                view.close()
            cleanup_errors = []
            cleanup_traces = []
            for service in worker_pool.physical_services(services, owned=owned_workers):
                try:
                    service.finish()
                except Exception as exc:
                    cleanup_errors.append(str(exc))
                    cleanup_traces.append(traceback.format_exc())
            physical_workers = worker_pool.physical_services(services, owned=owned_workers)
            write_error=bridge_support.save_diagnostic(save,out/'WORKER_EXIT.json', dict(pids=[service.process.pid for service in physical_workers],
                exit_codes=[service.process.poll() for service in physical_workers], errors=cleanup_errors,
                transport=[service.metrics() for service in physical_workers]),primary_error)
            if write_error:cleanup_errors.append('worker exit record write failed: '+write_error)
            finished.set()
            watcher.join(timeout=10)
            if watcher.is_alive():
                cleanup_errors.append('stop watcher did not exit')
            if telemetry.last_error:
                cleanup_errors.append('AI live telemetry write failed: '+telemetry.last_error)
            control.close()
            if cleanup_errors:
                bridge_support.save_diagnostic(save,out/'WORKER_CLEANUP_ERROR.json',
                    dict(errors=cleanup_errors,tracebacks=cleanup_traces),primary_error)
                (session/'STOP').touch()
                save_first_error(out, dict(type='CleanupError', error='; '.join(cleanup_errors),
                                          traceback='\n'.join(cleanup_traces)),primary_error)
            if cancelled_before_target and not cleanup_errors:
                identity=current_identity();binding=config['native_lifecycle']
                save(out/'PREPARE_NOT_ENTERED.json',dict(schema='BF2OE_AIL2_NO_TARGET_V1',
                    lane=args.lane,pid=pid,creation_ticks=config['creation_ticks'],
                    owner_pid=identity['pid'],owner_creation_ticks=identity['creation_ticks'],
                    session=binding['session'],lease=binding['lease'],target_access_started=False,
                    workers_started=0,stop_watcher_joined=True))
            if retirement and not cancelled_before_target and not cleanup_errors:
                try:retirement.finish(watcher_joined=not watcher.is_alive(),cleanup_errors=cleanup_errors,
                    target_exited=target_guard is not None and not target_guard.alive())
                except Exception as exc:bridge_support.save_diagnostic(save,out/'RETIREMENT_BLOCKED.json',dict(error=str(exc)),primary_error)
            if cleanup_errors and primary_error is None:
                raise RuntimeError('lane cleanup failed: ' + '; '.join(cleanup_errors))
        finally:
            if target_guard is not None:
                target_guard.close()
            lane_lease.close()


if __name__ == '__main__':
    main()
