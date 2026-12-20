"""Coordinated local+cluster AI offload test. Formal window defaults to 30 seconds."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import time
import traceback
from process_guard import current_identity
from session_lock import SessionLease
import bridge_support
import runtime_components
from product_preparation import waiting_progress

from monitoring import SessionTelemetry
from identity_component import create_session_identity,session_nonce
from process_policy import require_owner_read_policy
from session_mode import owner_path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCES = dict(local='ai-path-expanded-20261023', cluster='ai-cluster-pending-20261023')


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def save(path, value):
    path = Path(path)
    temp = path.with_suffix('.tmp')
    temp.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
    os.replace(temp, path)


def identity(*, development=True):
    files = [HERE/name for name in ('run.py', 'lane.py', 'local_capture.py', 'process_guard.py',
        'session_lock.py', 'worker_lifetime.py', 'lifecycle.py', 'publisher.py',
        'publisher_connection.py', 'cluster_runtime.py', 'coverage.py',
        'diagnose.py', 'final_report.py', 'qualification.py', 'local_review.py',
        'runtime_components.py','runtime_telemetry.py','telemetry_review.py','telemetry_component.py',
        'identity_component.py','monitoring.py','process_policy.py','session_mode.py',
        'session_guard.py','pack_evidence.py','migration_review.py','material_review.py','flow_ledger.py',
        'ail2_command_pipe.py')]
    files += [HERE.parent/'ai-local-controller-20261023'/'run.py']
    files += [HERE/lane/'observer_timed.exe' for lane in SOURCES]
    files += [HERE.parent/SOURCES['local']/name for name in ('payload.py', 'mailbox.py', 'plan.py')]
    files += [HERE.parent/SOURCES['local']/'observe.py', HERE.parent/SOURCES['cluster']/'run.py']
    files += [HERE.parent/'ai-cluster-cut-20261024'/name for name in ('payload.py', 'qualification.py')]
    files += [HERE.parent/'ai-cluster-goal-terminal-20261024'/name for name in ('payload.py','mailbox.py','realtime_reader.py','dynamic_overlay.py','qualification.py')]
    files += [HERE.parent/'ai-worker-goal-terminal-20261024'/name for name in ('service.py','cluster_worker.exe','qualification.py')]
    files += [HERE.parent/'ai-worker-transport-20261024'/name for name in
              ('service.py', 'local_worker.exe', 'cluster_worker.exe', 'qualification.py')]
    files += [HERE.parent/'ai-publisher-batch-20261024'/name for name in
              ('publisher_connection.py','packet_codec.dll','qualification.py')]
    files += [HERE.parent/'ai-native-plan-20261024'/name for name in
              ('plan.py','native_plan.dll','qualification.py')]
    files += [HERE.parent/'ai-native-mailbox-20261024'/name for name in
              ('mailbox.py','backend.py','native_mailbox.dll','qualification.py')]
    files += [HERE.parent/'ai-local-read-batch-20261024'/name for name in
              ('mailbox.py','backend.py','native_mailbox.dll','qualification.py')]
    files += [HERE.parent/'ai-local-terminal-20261024'/name for name in
              ('payload.py','terminal_mailbox.py','qualification.py')]
    files += [HERE.parent/'ai-worker-local-terminal-20261024'/name for name in
              ('service.py','local_worker.exe','qualification.py')]
    files += [HERE.parent/'ai-native-io-20261024'/name for name in
              ('publisher_connection.py','packet_codec.dll','qualification.py')]
    files += [HERE.parent/'ai-failure-owned-20261024'/'failure_summarize.py']
    files += [HERE.parent/'ai-preparation-address-20261023'/name for name in
              ('warmup.py', 'observe.py', 'payload.py', 'observer_timed.exe')]
    files += [HERE.parent/'ai-cluster-preparation-small-20261023'/name for name in
              ('preparation.py', 'prepare_cli.py', 'run.py', 'payload.py', 'observe.py',
               'realtime_reader.py', 'connection.py', 'observer_timed.exe', 'mailbox.py',
               'service.py', 'identity_gate.py')]
    files += [HERE/name for name in ('bridge_support.py', 'local_runtime.py')]
    files += [HERE.parent/'ai-bridge-owner-20261024'/lane/'observer_timed.exe' for lane in SOURCES]
    files += [runtime_components.SHARED/name for name in ('shared_mapping.py','publisher_connection.py','shared_access.dll')]
    files += [HERE.parent/'ai-aidll-bridge-20261024'/'output'/name for name in ('AIDLL.dll','ABI.json')]
    # Local native owners are built from this component, not historical copies.
    files = [p for p in files if p not in [HERE/lane/'observer_timed.exe' for lane in SOURCES]]
    files += runtime_components.files()
    if not development:
        # Development qualification/fixtures remain available to Verify_Package,
        # but neither receipt existence nor fixture binary identity admits a
        # product session. Actual runtime files and native binding stay pinned.
        files = [p for p in files if p.name != 'qualification.py'
                 and not p.name.startswith('fixture_')
                 and '-fixture-' not in p.parent.name
                 and p.suffix.lower() not in ('.dll', '.exe', '.pyd')]
        files += [HERE.parent / relative for relative in sorted(runtime_components.PRODUCT_BINARIES)]
        files += [HERE/name for name in ('product_controller.py','product_validation_mode.py',
            'product_live_adapter.py','product_binding_identity.py','live_binding.json',
            'product_receipts.py','product_preparation.py','product_numeric_audit.py')]
    return {str(p.relative_to(HERE.parent)): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}


def require_validation():
    # The lifecycle/worker/collector design is unchanged. Reuse the accepted
    # pipeline's existing receipts; new gates cover only this component delta.
    # The preceding runner also has modules named runtime_components/run.
    # Read its pure gate in its own interpreter rather than binding it to our
    # already-imported component selectors. This does not rerun any test body.
    baseline_dir=HERE.parent/'ai-joint-cut-20261024'
    command=('import sys,json;sys.path.insert(0,'+repr(str(baseline_dir))+');'
        'import run;print(json.dumps(run.require_validation()))')
    prior=subprocess.run([sys.executable,'-X','utf8','-B','-c',command],
        capture_output=True,text=True,encoding='utf-8')
    if prior.returncode:
        raise RuntimeError('已测基线资格读取失败：'+prior.stderr)
    baseline=json.loads(prior.stdout)
    components = runtime_components.require_validation()
    focused={}
    for name in ('RATE_EVIDENCE_VALIDATION.json','SESSION_GUARD_VALIDATION.json','MATERIAL_REVIEW_VALIDATION.json',
                 'CUT_INTEGRATION_VALIDATION.json','FLOW_LEDGER_VALIDATION.json','PENDING_INTEGRATION_VALIDATION.json',
                 'RETIREMENT_REPLAY_VALIDATION.json','RETENTION_VALIDATION.json'):
        item=read(HERE/name)
        if not item.get('passed') or any(hashlib.sha256((HERE/path).read_bytes()).hexdigest().lower()!=digest.lower()
                for path,digest in item['identity'].items()):
            raise RuntimeError('missing or mismatched focused component receipt: '+name)
        focused[name]=str(HERE/name)
    # Unchanged cluster tracker qualification is included in the baseline gate.
    current = identity()
    required = {'normal', 'stop', 'goal_terminal', 'local_terminal', 'resident_restart', 'prepare',
                'material_reopen', 'material_block','cut_terminal','cut_reopen',
                'local_pending','local_pending_blocked','peer_failure_local'}
    covered = {}
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'), reverse=True):
        r = read(p)
        if r.get('passed') and r.get('shared_bridge_passed') and r.get('identity') == current:
            covered.setdefault(r['case'], str(p))
    if not required.issubset(covered):
        raise RuntimeError('联合候选尚缺匹配人工回执：' + ','.join(sorted(required-set(covered))))
    return dict(joint=covered, components=components, focused=focused,reused_baseline=baseline,
        scope='Selected local pending plus verified unused native retirement; closure cut and request-bound endpoint materials retained. Current-state fail-fast, not future-open schedule equivalence.')


def qpc():
    value = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(value))
    return value.value


def frequency():
    value = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(value))
    return value.value


def preflight(pid=None, fixture=None):
    # Only the supervisor imports the local reader; controllers run in distinct
    # interpreters, keeping their equally named payload/service modules isolated.
    sys.path.insert(0, str(HERE.parent/SOURCES['local']))
    import observe
    if fixture:
        metadata = read(fixture)
        m = metadata['local']
    else:
        m = observe.helper.discover(pid)
        metadata = {lane: dict(m) for lane in SOURCES}
    args = (m['pid'],) if fixture else (m['pid'], m['process_started_utc'])
    with observe.helper.ProcessReader(*args) as reader:
        read_policy=require_owner_read_policy(m['pid'],reader.creation_ticks)
        if not fixture:
            profile, _ = bridge_support.attach(m, reader, observe.helper.runtime_gate)
            base = profile['aidll_base']
        else:
            base = m['module_base']
        ranges = []
        for lane, source in SOURCES.items():
            metadata[lane]['aidll_base'] = base
            path = (runtime_components.path('cluster','payload') if lane == 'cluster'
                else runtime_components.path('local','payload'))
            payload = runpy.run_path(str(path))
            for site in payload['SITES'].values():
                if reader.read(base+site['rva'], len(site['original'])) != bridge_support.expected_window(site['rva']):
                    raise ValueError('联合入口已被改动：' + lane + ':' + hex(site['rva']))
                ranges.append((site['rva'], site['rva']+len(site['original']), lane))
        ordered = sorted(ranges)
        if any(a[1] > b[0] for a, b in zip(ordered, ordered[1:])):
            raise ValueError('联合入口范围重叠')
        return dict(metadata=metadata,pid=m['pid'],creation_ticks=reader.creation_ticks,owner_read_policy=read_policy,
                    hook_windows=len(ranges), fixture=bool(fixture))


def capture_path(out, lane):
    return out/lane/('capture' if lane == 'local' else 'formal')


def lane_failure(out, lane):
    error=read(out/lane/'ERROR.json')
    return lane+': '+(error.get('traceback') or error.get('error') or str(error))


# An uncertain owner/worker exit retains its lease. No implicit force-release.
SERVICE_RECOVERY_DEBT = []


def capture_only_lane_command(lane, session):
    if lane not in SOURCES:
        raise ValueError('capture-only lane')
    return [sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'), lane,
            '--session', str(session), '--capture-only']


def validate_capture_only_record(record, pid, creation_ticks):
    if not isinstance(record, dict) or record.get('schema') != 'BF2OE_AI_CAPTURE_ONLY_V1':
        raise ValueError('capture-only receipt schema')
    if (record.get('pid'), record.get('creation_ticks')) != (pid, creation_ticks):
        raise ValueError('capture-only receipt process identity')
    if record.get('status') not in ('captured', 'partial', 'no_ready_contexts'):
        raise ValueError('capture-only receipt status')
    if (type(record.get('sample_limit')) is not int or not 1 <= record['sample_limit'] <= 2 or
            type(record.get('sample_count')) is not int or not 0 <= record['sample_count'] <= record['sample_limit']):
        raise ValueError('capture-only sample count/limit')
    if any(record.get(key) != 0 for key in ('workers_started', 'publish_calls', 'adopted_results')):
        raise ValueError('capture-only receipt reports functional work')
    if type(record.get('snapshot_completed')) is not bool:
        raise ValueError('capture-only snapshot completion state')
    if record['snapshot_completed'] and record.get('threads_resumed') is not True:
        raise ValueError('capture-only snapshot lacks thread-resume proof')
    if not record['snapshot_completed'] and record.get('threads_resumed') is not None:
        raise ValueError('capture-only snapshot state is inconsistent')
    expected_status=('captured' if record['snapshot_completed'] and record['sample_count']==record['sample_limit'] else
        'partial' if record['snapshot_completed'] and record['sample_count']>0 else
        'no_ready_contexts' if not record['snapshot_completed'] and record['sample_count']==0 else None)
    if record['status'] != expected_status:
        raise ValueError('capture-only status/context count mismatch')
    return record


def advance_service_lanes(out, config, stages, admit):
    """Start each prepared product lane without waiting for its idle peer."""
    for lane, state in stages.items():
        folder=out/lane
        capture=capture_path(out,lane)
        if state['phase']=='preparing':
            ready=folder/'READY.json'
            if ready.exists():
                value=read(ready)
                threads=value.get('worker_threads')
                if ((value.get('pid'),value.get('creation_ticks'))!=(config['pid'],config['creation_ticks']) or
                        type(threads) is not int or not 0<=threads<=2):
                    raise ValueError(lane+' READY identity or worker thread cap invalid')
                admit()
                (folder/'FORMAL_START').touch()
                state.update(phase='arming',deadline=time.monotonic()+20)
            elif waiting_progress(out,lane,config):
                state['deadline']=time.monotonic()+65
        if state['phase']=='arming' and (capture/'JOINT_ARMED.json').exists():
            allocation=read(capture/'ALLOCATED.json')
            target=qpc()+frequency()
            response=subprocess.run([str(owner_path(lane)), '--start', str(config['pid']),
                str(config['creation_ticks']),str(allocation['allocation_base']),str(target)],
                capture_output=True,text=True)
            if response.returncode:raise RuntimeError(lane+' formal start failed: '+response.stderr)
            state.update(phase='starting',deadline=time.monotonic()+5)
        if state['phase']=='starting' and (capture/'JOINT_START.json').exists():
            state['phase']='running'
            print('AI '+lane+' 已开始异步；其它通道可继续准备。',flush=True)
        if state['phase']!='running' and time.monotonic()>state['deadline']:
            raise TimeoutError(lane+' product lane stage timeout: '+state['phase'])


def execute(out, config, case='normal', *, product_adapter=None, host_guard=None, native_lifecycle=None,
            failure_callback=None, capture_only=False):
    service_mode = bool(config.get('service_mode'))
    if type(capture_only) is not bool:
        raise ValueError('capture-only flag must be boolean')
    if capture_only and (not service_mode or config.get('fixture')):
        raise ValueError('capture-only requires a live product service session')
    if service_mode and (native_lifecycle is None or not native_lifecycle.preflight_open):
        raise RuntimeError('authenticated native preflight execution reservation missing')
    if service_mode:
        if host_guard is None or host_guard.identity()!=config.get('host_identity') or not host_guard.alive():
            raise RuntimeError('retained original Host process identity/liveness required')
        if product_adapter is None:
            raise RuntimeError('live product adapter required before service admission')
        if case != 'normal' or config.get('fixture'):
            raise ValueError('product service cannot inject fixture/test faults')
        if not config.get('resident') or config.get('seconds') != 0:
            raise ValueError('product service requires explicit-STOP resident owners')
        if SERVICE_RECOVERY_DEBT:
            raise RuntimeError('prior service cleanup debt; original owner reconciliation required')
        from product_validation_mode import require_runtime_mode
        product_adapter.mode_guard = require_runtime_mode
        product_adapter.reconcile_previous(config)
        flags = product_adapter.check_live(config, admission=True)
        # Preserve loaded Config identity, but report the effective lane contract.
        from session_mode import payload_debug
        config = dict(config, debug=flags['debug'])
        config['effective_validation_mode']='debug-full' if payload_debug(config) else 'normal-compact'
    out.mkdir(parents=True, exist_ok=True)
    processes = {}
    logs = []
    lease = SessionLease(config['pid'], config['creation_ticks'])
    if service_mode: SERVICE_RECOVERY_DEBT.append((str(out),lease))
    errors = []
    first_exception = None
    first_exception_source = None
    first_exception_reason = None
    failure_record_error = None
    capture_only_results = {}
    config = dict(config, controller=current_identity(),components=runtime_components.describe())
    if service_mode:
        config['components'].update(validationMode=config['effective_validation_mode'],
            qualification='development-only-not-startup-admission')
    config.update(create_session_identity(config['pid'],config['creation_ticks'],run_id=config.get('run_id')))
    save(out/'SESSION.json', config)
    telemetry = SessionTelemetry(out/'telemetry',pid=config['pid'],
        creation_ticks=config['creation_ticks'],nonce=session_nonce(config),configured_threads=4,
        validation_mode=config.get('effective_validation_mode','qualified-full'),
        source_kind='product-live' if service_mode else 'reference-live')
    telemetry.transition('preparing',reason='independent_lane_preparation' if service_mode and not capture_only else 'serial_map_preparation')
    early_stop_confirmed=False
    try:
        if service_mode and out.with_name(out.name+'.stop-request').exists():
            raise RuntimeError('pending explicit start cancelled before lane spawn')
        for lane in SOURCES:
            if service_mode and not host_guard.alive():
                raise RuntimeError('original Host exited before lane spawn')
            (out/lane).mkdir(exist_ok=True)
            log = (out/lane/'lane.stdout.txt').open('w', encoding='utf-8')
            logs.append(log)
            command = (capture_only_lane_command(lane, out) if capture_only else
                [sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'), lane, '--session', str(out)])
            processes[lane] = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                env=native_lifecycle.lane_environment(lane) if service_mode else None)
            if service_mode:
                native_lifecycle.claim_lane(lane, processes[lane])

        save(out/'CHILDREN.json', {lane: dict(pid=p.pid) for lane, p in processes.items()})
        if service_mode:
            native_lifecycle.end_preflight()
            product_adapter.check_live(config, admission=True)

        def check():
            if service_mode:
                # The adapter checks this same PID/creation tuple through its
                # retained process handle; do not issue a second wait query here.
                requested_stop=out.with_name(out.name+'.stop-request').exists()
                requested_stop |= product_adapter.check_runtime_liveness(config).get('stopRequested',False)
                stop_marker=out/'STOP'
                if requested_stop and not stop_marker.exists(): stop_marker.touch()
            if telemetry.state == 'running' and ((out/'STOP').exists() or any(
                    (capture_path(out,lane)/'JOINT_END.json').exists() for lane in SOURCES)):
                telemetry.transition('stopping',reason='stop_requested_or_native_window_ended')
            telemetry.emit_due()
            for lane, child in processes.items():
                if (out/lane/'ERROR.json').exists():
                    raise RuntimeError(lane_failure(out,lane))
                if child.poll() is not None:
                    if capture_only:
                        receipt = out/lane/'CAPTURE_ONLY.json'
                        if child.returncode or not receipt.exists():
                            raise RuntimeError(lane + ' capture-only lane exited without a receipt: ' + str(out/lane/'lane.stdout.txt'))
                        validate_capture_only_record(read(receipt), config['pid'], config['creation_ticks'])
                    else:
                        done = out/lane/'DONE.json'
                        if child.returncode or not done.exists() or not read(done).get('passed'):
                            raise RuntimeError(lane + '提前退出或未完成DONE，见 ' + str(out/lane/'lane.stdout.txt'))

        def until(paths, timeout, discovery_lane=None):
            end = time.monotonic()+timeout
            while not all(p.exists() for p in paths):
                check()
                if (out/'STOP').exists():raise RuntimeError('joint stage cancelled by STOP')
                if discovery_lane is not None and waiting_progress(out,discovery_lane,config):
                    end=time.monotonic()+timeout
                if time.monotonic() > end:
                    raise TimeoutError('joint stage timeout: ' + ','.join(str(p) for p in paths))
                time.sleep(.02)

        service_stages=None
        if service_mode and not capture_only:
            service_stages={lane:dict(phase='preparing',deadline=time.monotonic()+65) for lane in SOURCES}
            for lane in SOURCES:(out/('PREPARE_'+lane.upper())).touch()

        for lane in (() if service_stages is not None else SOURCES):
            if capture_only:
                print('Capture-only diagnostic lane: ' + lane, flush=True)
            else:
                print('准备联合AI：' + lane, flush=True)
            (out/('PREPARE_' + lane.upper())).touch()
            if capture_only:
                receipt_path = out/lane/'CAPTURE_ONLY.json'
                until([receipt_path], 65, discovery_lane=lane if service_mode else None)
                capture_only_results[lane] = validate_capture_only_record(
                    read(receipt_path), config['pid'], config['creation_ticks'])
                child = processes[lane]
                deadline = time.monotonic() + 10
                while child.poll() is None and time.monotonic() < deadline:
                    check()
                    time.sleep(.02)
                check()
                if child.poll() is None:
                    raise TimeoutError(lane + ' capture-only lane cleanup did not finish')
            else:
                until([out/lane/'READY.json'], 65,discovery_lane=lane if service_mode else None)

        if capture_only:
            if len(capture_only_results) != len(SOURCES):
                raise RuntimeError('capture-only did not complete each bounded lane')
        elif service_stages is None:
            total = sum(read(out/lane/'READY.json')['worker_threads'] for lane in SOURCES)
            if total > 4:
                raise ValueError('联合worker实际线程总数超4')
            if service_mode:
                if not host_guard.alive():raise RuntimeError('original Host exited before formal admission')
                product_adapter.check_live(config, admission=True)
            (out/'FORMAL').touch()
            until([capture_path(out, lane)/'JOINT_ARMED.json' for lane in SOURCES], 20)
            if case == 'controller_loss_armed':
                save(out/'FAULT_READY.json', dict(stage='armed'))
                while True: time.sleep(.02)
            target = qpc()+frequency()  # both native owners receive the same future QPC
            for lane in SOURCES:
                a = read(capture_path(out, lane)/'ALLOCATED.json')
                p = subprocess.run([str(owner_path(lane)), '--start', str(config['pid']),
                    str(config['creation_ticks']), str(a['allocation_base']), str(target)], capture_output=True, text=True)
                if p.returncode:
                    raise RuntimeError('共同采集起点发布失败：' + p.stderr)
            mode_text=('原生owner持续运行，主控将在'+str(config['seconds'])+'秒后显式STOP'
                if config.get('resident') and config['seconds']>0 else
                '原生owner持续至显式STOP或资源上限' if config.get('resident') else
                f'共同正式{config["seconds"]:g}秒')
            print(f'两路已安装，共{total}个worker线程；'+mode_text+'。', flush=True)
            until([capture_path(out, lane)/'JOINT_START.json' for lane in SOURCES], 5)
            telemetry.transition('running',reason='both_native_start_barriers_observed')
            began = time.monotonic()
            stage = 0
            stop_observed = None
            if case == 'controller_loss_active':
                time.sleep(.6)
                save(out/'FAULT_READY.json', dict(stage='active'))
                while True: time.sleep(.02)
            injected = False
        if not capture_only:
            if service_stages is not None:
                began=time.monotonic();stage=0;stop_observed=None;injected=False
            def admit_product_lane():
                if not host_guard.alive():raise RuntimeError('original Host exited before formal admission')
                product_adapter.check_live(config,admission=True)
            while any(p.poll() is None for p in processes.values()):
                if not injected and case in ('stop', 'peer_failure_local', 'peer_failure_cluster') and time.monotonic()-began > .6:
                    marker = 'STOP' if case == 'stop' else 'FAIL_' + case.removeprefix('peer_failure_').upper()
                    (out/marker).touch()
                    injected = True
                check()
                if service_stages is not None and not (out/'STOP').exists():
                    advance_service_lanes(out,config,service_stages,admit_product_lane)
                    if telemetry.state=='preparing' and any(s['phase']=='running' for s in service_stages.values()):
                        telemetry.transition('running',reason='prepared_native_lane_started')
                elapsed = time.monotonic()-began
                current_stage = min(2, int(3*elapsed/config['seconds'])) if config['seconds']>0 else 0
                if current_stage > stage:
                    stage = current_stage
                    print('测试提示：'+('现在可发布较远的移动/攻击命令，增加区域寻路。' if stage == 1 else
                        '现在可改向或使用“跟我来”，增加取消和路径复用。'), flush=True)
                if config.get('resident') and config['seconds']>0 and elapsed>=config['seconds'] and not (out/'STOP').exists():
                    save(out/'PLANNED_STOP.json',dict(reason='planned_explicit_stop',elapsed=elapsed,
                        requested_seconds=config['seconds']))
                    (out/'STOP').touch()
                if (out/'STOP').exists():
                    if stop_observed is None:
                        stop_observed=time.monotonic()
                        # A rejected allocation may still be waiting for the supervisor
                        # to close admission. Do not wait for that lane to exit first.
                        if service_mode and native_lifecycle.stop_token is None:
                            native_lifecycle.request_stop(source='run.execute.cooperative_stop',
                                reason='STOP marker while lanes are running')
                            early_stop_confirmed=True
                    elif time.monotonic()-stop_observed>35:
                        raise TimeoutError('explicit STOP did not finish cooperative lane retirement')
                if config['seconds']>0 and time.monotonic()-began > config['seconds']+35:
                    raise TimeoutError('联合退出超过限时；保留恢复原件')
                time.sleep(.02)
    except BaseException as exc:
        first_exception=traceback.format_exc()
        frames=traceback.extract_tb(exc.__traceback__)
        if frames:
            runtime_root=Path(__file__).resolve().parent
            runtime_frames=[row for row in frames
                if Path(row.filename).resolve().parent==runtime_root]
            frame=(runtime_frames or frames)[-1]
            first_exception_source=f'{Path(frame.filename).name}:{frame.name}:{frame.lineno}'
        else:
            first_exception_source='run.execute'
        first_exception_reason=f'{type(exc).__name__}: {exc}'
        errors.append(str(exc))
        if failure_callback is not None:
            try:failure_callback(first_exception)
            except Exception:failure_record_error=traceback.format_exc()
        try:(out/'STOP').touch()
        except OSError as stop_error:errors.append('STOP marker unconfirmed: '+str(stop_error))
        write_error=bridge_support.save_diagnostic(save,out/'ERROR.json',
            dict(type=type(exc).__name__, error=str(exc),traceback=first_exception),exc)
        if write_error:failure_record_error=(failure_record_error+'\n' if failure_record_error else '')+write_error
    finally:
        cleanup_start=len(errors)
        if service_mode:
            try:native_lifecycle.end_preflight()
            except Exception as exc:errors.append('native preflight return unconfirmed: '+str(exc)+'\n'+traceback.format_exc())
            try:(out/'STOP').touch()
            except OSError as exc:errors.append('STOP marker unconfirmed: '+str(exc))
            if first_exception_source is not None:
                stop_source='exception:'+first_exception_source
                stop_reason='first exception: '+(first_exception_reason or 'details unavailable')
            else:
                stop_source='run.execute.finally'
                stop_reason=('planned explicit stop' if (out/'PLANNED_STOP.json').is_file() else
                    'cooperative STOP marker observed' if (out/'STOP').is_file() else
                    'service execution completed; cooperative cleanup')
            try:
                if not early_stop_confirmed:
                    native_lifecycle.request_stop(source=stop_source,reason=stop_reason)
            except Exception as exc:errors.append('native STOP unconfirmed: '+str(exc)+'\n'+traceback.format_exc())
        telemetry.transition('stopping',reason='cooperative_drain_and_worker_exit')
        # Never terminate native owners: cooperative STOP keeps release hooks
        # alive until every adopted result is retired and its allocation unpinned.
        until_exit = time.monotonic()+35
        while any(p.poll() is None for p in processes.values()) and time.monotonic()<until_exit:
            telemetry.emit_due()
            time.sleep(.02)
        for lane, child in processes.items():
            if child.poll() is None:
                errors.append(lane + '尚未退出，恢复未确认')
            elif child.returncode and not any(lane in e for e in errors):
                errors.append(lane + '退出码：' + str(child.returncode))
        for log in logs:
            log.close()
        if service_mode:
            from ail2_command_pipe import verified_unstarted, verified_phase_retirement
            try:
                for lane in native_lifecycle.owners:
                    args=(out,lane,processes[lane],native_lifecycle.owners[lane],config['pid'],config['creation_ticks'],
                          native_lifecycle.session,native_lifecycle.lease)
                    if (out/lane/'PREPARE_NOT_ENTERED.json').exists():
                        native_lifecycle.cancel_unstarted(lane,verified_unstarted(*args))
                    else:
                        # No legacy DONE/formal fallback: a new producer's
                        # missing/blocked phase receipt remains real debt.
                        target_exited=native_lifecycle.transport.target_exited()
                        native_lifecycle.retire_lane(lane,verified_phase_retirement(*args,
                            target_exited=target_exited))
                native_lifecycle.release()
                product_adapter.confirm_native_retired(config,native_lifecycle)
            except Exception as exc:
                errors.append('service recovery required: '+str(exc)+'\n'+traceback.format_exc())
                write_error=bridge_support.save_diagnostic(save,out/'RECOVERY_REQUIRED.json',
                    dict(reason=str(exc),traceback=traceback.format_exc(),leases_retained=not native_lifecycle.released))
                if write_error:failure_record_error=(failure_record_error+'\n' if failure_record_error else '')+write_error
            else:
                lease.close()
                SERVICE_RECOVERY_DEBT.remove((str(out),lease))
                write_error=bridge_support.save_diagnostic(save,out/'AIL2_RELEASE.json',dict(native_retirement_confirmed=True,
                    target_exited_confirmed=native_lifecycle.target_exit_confirmed,
                    session=list(native_lifecycle.session),lease=list(native_lifecycle.lease),
                    stop=list(native_lifecycle.stop_token)))
                if write_error:errors.append('native release record write failed: '+write_error)
        else:
            lease.close()
    if capture_only:
        records = {}
        worker_exit = {}
        record_errors = []
        for lane in SOURCES:
            receipt_path = out/lane/'CAPTURE_ONLY.json'
            if receipt_path.is_file():
                try:
                    records[lane] = validate_capture_only_record(read(receipt_path), config['pid'], config['creation_ticks'])
                except (OSError, ValueError, json.JSONDecodeError) as exc:
                    record_errors.append(lane + ': ' + str(exc))
            else:
                record_errors.append(lane + ': capture-only receipt missing')
            exit_path = out/lane/'WORKER_EXIT.json'
            if exit_path.is_file():
                try: worker_exit[lane] = read(exit_path)
                except (OSError, ValueError, json.JSONDecodeError) as exc: record_errors.append(lane + ' worker exit: ' + str(exc))
            else:
                record_errors.append(lane + ': worker-exit receipt missing')
        no_workers = all(isinstance(worker_exit.get(lane, {}).get('pids'), list) and
                         not worker_exit[lane]['pids'] for lane in SOURCES)
        cleanup_rows = {}
        cleanup_flags = ('restored', 'freed', 'static_dispatch_inactive', 'mapping_unmapped')
        all_cleaned = True
        for lane in SOURCES:
            capture_file = capture_path(out, lane)/'CAPTURE.json'
            if not capture_file.is_file():
                all_cleaned = False
                record_errors.append(lane + ': native capture cleanup receipt missing')
                continue
            try:
                native_receipt = read(capture_file)
                cleanup_rows[lane] = native_receipt
                if ((native_receipt.get('pid'), native_receipt.get('creation_ticks')) !=
                        (config['pid'], config['creation_ticks']) or
                        any(native_receipt.get(key) is not True for key in cleanup_flags) or
                        native_receipt.get('cleanup_error') or native_receipt.get('error')):
                    all_cleaned = False
                    record_errors.append(lane + ': native capture cleanup proof is incomplete')
            except (OSError, ValueError, json.JSONDecodeError) as exc:
                all_cleaned = False
                record_errors.append(lane + ': native capture cleanup receipt: ' + str(exc))
        cleanup_confirmed = (all_cleaned and len(cleanup_rows) == len(SOURCES) and
                             (out/'AIL2_RELEASE.json').is_file())
        telemetry.finalize(error='; '.join(errors + record_errors) or None, reason='bounded_capture_only_diagnostic',
            worker_exit=worker_exit, cleanup_confirmed={lane:cleanup_confirmed for lane in SOURCES})
        if telemetry.last_error: errors.append('AI telemetry final write failed: '+telemetry.last_error)
        if telemetry.monitor_error: errors.append('AI monitor final write failed: '+telemetry.monitor_error)
        child_codes={lane:processes[lane].poll() for lane in SOURCES if lane in processes}
        complete=(len(records)==len(SOURCES) and all(child_codes.get(lane)==0 for lane in SOURCES) and
                  no_workers and cleanup_confirmed and not errors and not record_errors)
        result=dict(schema='BF2OE_AI_CAPTURE_ONLY_RUN_V1',status='complete' if complete else 'failed',
            diagnostic_completed=complete,functional_acceptance='not_run',pid=config['pid'],
            creation_ticks=config['creation_ticks'],lanes=records,child_exit_codes=child_codes,
            contexts_captured=sum(row['sample_count'] for row in records.values()),
            workers_started=0,publish_calls=0,adopted_results=0,worker_processes_started=0,
            cleanup_confirmed=cleanup_confirmed,native_release_receipt=(out/'AIL2_RELEASE.json').is_file(),
            errors=errors+record_errors,
            scope='bounded live event capture and owned snapshot only; no formal lane start, workers, publication, or adoption')
        save(out/'CAPTURE_ONLY_SUMMARY.json', result)
        save(out/'SUMMARY.json', result)
        return result
    captures = {}
    restores = {}
    for lane in SOURCES:
        p = capture_path(out, lane)/'CAPTURE.json'
        captures[lane] = read(p) if p.exists() else {}
        restores[lane] = bool(captures[lane].get('restored') and captures[lane].get('freed'))
    windows = {}
    for lane in SOURCES:
        p = capture_path(out, lane)
        if (p/'JOINT_START.json').exists() and (p/'JOINT_END.json').exists():
            windows[lane] = dict(start=read(p/'JOINT_START.json'), end=read(p/'JOINT_END.json'))
    overlap = None
    if len(windows) == 2:
        overlap = (min(v['end']['qpc'] for v in windows.values()) -
                   max(v['start']['qpc'] for v in windows.values()))/frequency()
    lanes = {lane: read(out/lane/'DONE.json') if (out/lane/'DONE.json').exists() else None for lane in SOURCES}
    sufficient = all(v and v['adopted'] > 0 for v in lanes.values())
    done_passed = all(v and v.get('passed') for v in lanes.values())
    if not done_passed and not errors:
        errors.append('双方DONE未确认')
    summary = dict(passed=not errors and all(restores.values()) and done_passed, errors=errors,
        first_exception=first_exception,first_exception_source=first_exception_source,
        first_exception_reason=first_exception_reason,failure_record_error=failure_record_error,
        cleanup_errors=errors[cleanup_start:],restore_free=restores,
        same_process=True, child_exit_codes={lane: p.poll() for lane, p in processes.items()}, worker_threads=sum(read(out/lane/'READY.json')['worker_threads']
            for lane in SOURCES if (out/lane/'READY.json').exists()), lanes=lanes,
        formal_overlap_seconds=overlap, actual_windows=windows, both_lanes_adopted=sufficient,
        scope='Simultaneous local and cluster external adoption; not FPS or complete native search equivalence.',
        resident=bool(config.get('resident')),planned_explicit_stop=(out/'PLANNED_STOP.json').exists(),
        session_guard={lane:read(out/lane/'SESSION_GUARD.json') for lane in SOURCES
            if (out/lane/'SESSION_GUARD.json').exists()})
    workers = {lane:read(out/lane/'WORKER_EXIT.json') if (out/lane/'WORKER_EXIT.json').exists() else {}
        for lane in SOURCES}
    telemetry.finalize(error='; '.join(errors) or None,reason='finite_test_completed',
        worker_exit=workers,cleanup_confirmed=restores)
    summary['live_telemetry'] = dict(path=str(telemetry.path),write_error=telemetry.last_error,
        monitor_path=str(telemetry.monitor_path),monitor_error=telemetry.monitor_error,
        monitor_writes=telemetry.monitor_writes,rate_evidence_path=str(telemetry.rate_evidence_path),
        valid_rate_intervals=telemetry.valid_rate_intervals,
        rate_evidence_error=telemetry.rate_evidence_error)
    if telemetry.last_error:
        summary['passed'] = False
        errors.append('AI telemetry final write failed: '+telemetry.last_error)
    if telemetry.monitor_error:
        summary['passed'] = False
        errors.append('AI monitor final write failed: '+telemetry.monitor_error)
    summary['lifecycle_passed']=summary['passed']
    summary['passed_scope']='native retirement and cleanup only'
    summary['full_joint_window']=overlap is not None and overlap>=max(0,config['seconds']-.1)
    summary['functional_passed']=bool(summary['lifecycle_passed'] and done_passed and sufficient and
        summary['full_joint_window'] and not summary['session_guard'])
    summary['functional_status']=('failed' if errors or not all(restores.values()) or summary['session_guard'] else
        'passed' if summary['functional_passed'] else 'insufficient')
    summary['session_guard_status']={lane:read(out/lane/'SESSION_GUARD_STATUS.json')
        for lane in SOURCES if (out/lane/'SESSION_GUARD_STATUS.json').exists()}
    save(out/'SUMMARY.json', summary)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=float, default=30)
    parser.add_argument('--delay', type=float, default=8)
    parser.add_argument('--fixture-metadata', type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--case', default='normal', choices=('normal','stop','peer_failure_local','peer_failure_cluster','controller_loss_armed','controller_loss_active'))
    parser.add_argument('--resident',action='store_true',help='Native owner waits for explicit STOP; seconds=0 disables the planned host stop, subject to resource limits.')
    args = parser.parse_args()
    if not (0 <= args.seconds <= 120 if args.resident else 1 <= args.seconds <= 120) or not 0 <= args.delay <= 30:
        raise ValueError('joint duration/delay bounds')
    if not args.fixture_metadata:
        require_validation()
        for lane in SOURCES:
            p = subprocess.run([sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'), lane, '--validate'], capture_output=True, text=True)
            if p.returncode:
                raise RuntimeError('基础候选验证门未通过：' + lane + ':' + p.stderr)
    out = (args.out or ROOT/'temp/runs/ai-joint-cancel-race-20261024'/str(time.time_ns())).resolve()
    out.mkdir(parents=True, exist_ok=True)
    print('Results: ' + str(out), flush=True)
    print(f'{args.delay:g}秒后依次准备两路AI地图，随后共同正式{args.seconds:g}秒。', flush=True)
    time.sleep(args.delay)
    config = preflight(args.pid, args.fixture_metadata)
    config.update(seconds=args.seconds, identity=identity(),resident=args.resident)
    result = execute(out, config, args.case)
    print(json.dumps(result, ensure_ascii=False, indent=2), flush=True)
    print('Results: ' + str(out), flush=True)
    if not result['passed']:
        raise RuntimeError('联合实验未通过，请回传Results；恢复状态见SUMMARY')


if __name__ == '__main__':
    main()
