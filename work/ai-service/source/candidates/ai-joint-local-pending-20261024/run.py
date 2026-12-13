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
from process_guard import current_identity
from session_lock import SessionLease
import bridge_support
import runtime_components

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


def identity():
    files = [HERE/name for name in ('run.py', 'lane.py', 'local_capture.py', 'process_guard.py',
        'session_lock.py', 'worker_lifetime.py', 'lifecycle.py', 'publisher.py',
        'publisher_connection.py', 'cluster_runtime.py', 'coverage.py',
        'diagnose.py', 'final_report.py', 'qualification.py', 'local_review.py',
        'runtime_components.py','runtime_telemetry.py','telemetry_review.py','telemetry_component.py',
        'identity_component.py','monitoring.py','process_policy.py','session_mode.py',
        'session_guard.py','pack_evidence.py','migration_review.py','material_review.py','flow_ledger.py')]
    files += [HERE.parent/'ai-local-controller-20261023'/'run.py']
    files += [HERE/lane/'observer_timed.exe' for lane in SOURCES]
    files += [HERE.parent/SOURCES['local']/name for name in ('payload.py', 'mailbox.py', 'plan.py')]
    files += [HERE.parent/'ai-cluster-cut-20261024'/name for name in ('payload.py', 'qualification.py')]
    files += [HERE.parent/'ai-cluster-goal-terminal-20261024'/'dynamic_overlay.py']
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
    files += [HERE.parent/'ai-shared-mailbox-20261024'/name for name in ('shared_mapping.py','publisher_connection.py','shared_access.dll')]
    files += [HERE.parent/'ai-aidll-bridge-20261024'/'output'/name for name in ('AIDLL.dll','ABI.json')]
    # Local native owners are built from this component, not historical copies.
    files = [p for p in files if p not in [HERE/lane/'observer_timed.exe' for lane in SOURCES]]
    files += runtime_components.files()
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
                 'CUT_INTEGRATION_VALIDATION.json','FLOW_LEDGER_VALIDATION.json','PENDING_INTEGRATION_VALIDATION.json'):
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
        scope='Directed closure cut independently validated by original owner; request-bound endpoint materials and existing success/terminal paths retained. Current-state fail-fast, not future-open schedule equivalence.')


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


def execute(out, config, case='normal'):
    out.mkdir(parents=True, exist_ok=True)
    processes = {}
    logs = []
    lease = SessionLease(config['pid'], config['creation_ticks'])
    errors = []
    config = dict(config, controller=current_identity(),components=runtime_components.describe())
    config.update(create_session_identity(config['pid'],config['creation_ticks'],run_id=config.get('run_id')))
    save(out/'SESSION.json', config)
    telemetry = SessionTelemetry(out/'telemetry',pid=config['pid'],
        creation_ticks=config['creation_ticks'],nonce=session_nonce(config),configured_threads=4)
    telemetry.transition('preparing',reason='serial_map_preparation')
    try:
        for lane in SOURCES:
            (out/lane).mkdir(exist_ok=True)
            log = (out/lane/'lane.stdout.txt').open('w', encoding='utf-8')
            logs.append(log)
            processes[lane] = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'),
                lane, '--session', str(out)], stdout=log, stderr=subprocess.STDOUT)

        save(out/'CHILDREN.json', {lane: dict(pid=p.pid) for lane, p in processes.items()})

        def check():
            if telemetry.state == 'running' and ((out/'STOP').exists() or any(
                    (capture_path(out,lane)/'JOINT_END.json').exists() for lane in SOURCES)):
                telemetry.transition('stopping',reason='stop_requested_or_native_window_ended')
            telemetry.emit_due()
            for lane, child in processes.items():
                if (out/lane/'ERROR.json').exists():
                    raise RuntimeError(lane + ': ' + read(out/lane/'ERROR.json')['error'])
                if child.poll() is not None:
                    done = out/lane/'DONE.json'
                    if child.returncode or not done.exists() or not read(done).get('passed'):
                        raise RuntimeError(lane + '提前退出或未完成DONE，见 ' + str(out/lane/'lane.stdout.txt'))

        def until(paths, timeout):
            end = time.monotonic()+timeout
            while not all(p.exists() for p in paths):
                check()
                if time.monotonic() > end:
                    raise TimeoutError('joint stage timeout: ' + ','.join(str(p) for p in paths))
                time.sleep(.02)

        for lane in SOURCES:
            print('准备联合AI：' + lane, flush=True)
            (out/('PREPARE_' + lane.upper())).touch()
            until([out/lane/'READY.json'], 65)
        total = sum(read(out/lane/'READY.json')['worker_threads'] for lane in SOURCES)
        if total > 4:
            raise ValueError('联合worker实际线程总数超4')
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
        while any(p.poll() is None for p in processes.values()):
            if not injected and case in ('stop', 'peer_failure_local', 'peer_failure_cluster') and time.monotonic()-began > .6:
                marker = 'STOP' if case == 'stop' else 'FAIL_' + case.removeprefix('peer_failure_').upper()
                (out/marker).touch()
                injected = True
            check()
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
                if stop_observed is None:stop_observed=time.monotonic()
                elif time.monotonic()-stop_observed>35:
                    raise TimeoutError('explicit STOP did not finish cooperative lane retirement')
            if config['seconds']>0 and time.monotonic()-began > config['seconds']+35:
                raise TimeoutError('联合退出超过限时；保留恢复原件')
            time.sleep(.02)
    except BaseException as exc:
        errors.append(str(exc))
        (out/'STOP').touch()
        save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
    finally:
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
        lease.close()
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
    summary = dict(passed=not errors and all(restores.values()) and done_passed, errors=errors, restore_free=restores,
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
    out = (args.out or ROOT/'temp/runs/ai-joint-local-pending-20261024'/str(time.time_ns())).resolve()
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
