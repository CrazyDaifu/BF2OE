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
    files = [HERE/name for name in ('run.py', 'lane.py', 'local_capture.py')]
    files += [HERE/lane/'observer_timed.exe' for lane in SOURCES]
    files += [HERE.parent/source/name for source in SOURCES.values()
              for name in ('payload.py', 'mailbox.py', 'worker.exe')]
    return {str(p.relative_to(HERE.parent)): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}


def require_validation():
    current = identity()
    required = {'normal', 'grow', 'empty', 'stop', 'peer_failure_local', 'peer_failure_cluster'}
    covered = {}
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'), reverse=True):
        r = read(p)
        if r.get('passed') and r.get('identity') == current:
            covered.setdefault(r['case'], str(p))
    if not required.issubset(covered):
        raise RuntimeError('联合候选尚缺匹配人工回执：' + ','.join(sorted(required-set(covered))))
    return covered


def qpc():
    value = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(value))
    return value.value


def frequency():
    value = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(value))
    return value.value


class SessionLease:
    def __init__(self, pid, ticks):
        self.api = ctypes.WinDLL('kernel32', use_last_error=True)
        self.api.CreateMutexW.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_wchar_p]
        self.api.CreateMutexW.restype = ctypes.c_void_p
        self.api.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint]
        self.api.ReleaseMutex.argtypes = [ctypes.c_void_p]
        self.api.CloseHandle.argtypes = [ctypes.c_void_p]
        self.handle = self.api.CreateMutexW(None, False, f'Local\\BF2AIJointSession_{pid}_{ticks}')
        if not self.handle:
            raise ctypes.WinError(ctypes.get_last_error())
        if self.api.WaitForSingleObject(self.handle, 0) not in (0, 0x80):
            self.api.CloseHandle(self.handle)
            self.handle = None
            raise RuntimeError('已有联合会话控制该游戏实例')

    def close(self):
        if self.handle:
            self.api.ReleaseMutex(self.handle)
            self.api.CloseHandle(self.handle)
            self.handle = None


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
        if not fixture:
            profile, _ = observe.identity_gate.attach(m, reader, observe.helper.runtime_gate)
            base = profile['aidll_base']
        else:
            base = m['module_base']
        ranges = []
        for lane, source in SOURCES.items():
            metadata[lane]['aidll_base'] = base
            payload = runpy.run_path(str(HERE.parent/source/'payload.py'))
            for site in payload['SITES'].values():
                if reader.read(base+site['rva'], len(site['original'])) != site['original']:
                    raise ValueError('联合入口已被改动：' + lane + ':' + hex(site['rva']))
                ranges.append((site['rva'], site['rva']+len(site['original']), lane))
        ordered = sorted(ranges)
        if any(a[1] > b[0] for a, b in zip(ordered, ordered[1:])):
            raise ValueError('联合入口范围重叠')
        return dict(metadata=metadata, pid=m['pid'], creation_ticks=reader.creation_ticks,
                    hook_windows=len(ranges), fixture=bool(fixture))


def capture_path(out, lane):
    return out/lane/('capture' if lane == 'local' else 'formal')


def execute(out, config, case='normal'):
    out.mkdir(parents=True, exist_ok=True)
    save(out/'SESSION.json', config)
    processes = {}
    logs = []
    lease = SessionLease(config['pid'], config['creation_ticks'])
    errors = []
    try:
        for lane in SOURCES:
            (out/lane).mkdir(exist_ok=True)
            log = (out/lane/'lane.stdout.txt').open('w', encoding='utf-8')
            logs.append(log)
            processes[lane] = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'),
                lane, '--session', str(out)], stdout=log, stderr=subprocess.STDOUT)

        def check():
            for lane, child in processes.items():
                if (out/lane/'ERROR.json').exists():
                    raise RuntimeError(lane + ': ' + read(out/lane/'ERROR.json')['error'])
                if child.poll() is not None and child.returncode:
                    raise RuntimeError(lane + '退出失败，见 ' + str(out/lane/'lane.stdout.txt'))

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
        target = qpc()+frequency()  # both native owners receive the same future QPC
        for lane in SOURCES:
            a = read(capture_path(out, lane)/'ALLOCATED.json')
            p = subprocess.run([str(HERE/lane/'observer_timed.exe'), '--start', str(config['pid']),
                str(config['creation_ticks']), str(a['allocation_base']), str(target)], capture_output=True, text=True)
            if p.returncode:
                raise RuntimeError('共同采集起点发布失败：' + p.stderr)
        print(f'两路已安装，共{total}个worker线程；现在开始共同正式{config["seconds"]:g}秒。', flush=True)
        until([capture_path(out, lane)/'JOINT_START.json' for lane in SOURCES], 5)
        began = time.monotonic()
        injected = False
        while any(p.poll() is None for p in processes.values()):
            if not injected and case in ('stop', 'peer_failure_local', 'peer_failure_cluster') and time.monotonic()-began > .6:
                marker = 'STOP' if case == 'stop' else 'FAIL_' + case.removeprefix('peer_failure_').upper()
                (out/marker).touch()
                injected = True
            check()
            if time.monotonic()-began > config['seconds']+35:
                raise TimeoutError('联合退出超过限时；保留恢复原件')
            time.sleep(.02)
    except BaseException as exc:
        errors.append(str(exc))
        (out/'STOP').touch()
        save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
    finally:
        # Never terminate native owners: cooperative STOP keeps release hooks
        # alive until every adopted result is retired and its allocation unpinned.
        until_exit = time.monotonic()+35
        while any(p.poll() is None for p in processes.values()) and time.monotonic()<until_exit:
            time.sleep(.02)
        for lane, child in processes.items():
            if child.poll() is None:
                errors.append(lane + '尚未退出，恢复未确认')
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
    summary = dict(passed=not errors and all(restores.values()), errors=errors, restore_free=restores,
        same_process=True, worker_threads=sum(read(out/lane/'READY.json')['worker_threads']
            for lane in SOURCES if (out/lane/'READY.json').exists()), lanes=lanes,
        formal_overlap_seconds=overlap, actual_windows=windows, both_lanes_adopted=sufficient,
        scope='Simultaneous local and cluster external adoption; not FPS or complete native search equivalence.')
    save(out/'SUMMARY.json', summary)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=float, default=30)
    parser.add_argument('--delay', type=float, default=8)
    parser.add_argument('--fixture-metadata', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    if not 1 <= args.seconds <= 120 or not 0 <= args.delay <= 30:
        raise ValueError('joint duration/delay bounds')
    if not args.fixture_metadata:
        require_validation()
        for lane in SOURCES:
            p = subprocess.run([sys.executable, '-X', 'utf8', '-B', str(HERE/'lane.py'), lane, '--validate'], capture_output=True, text=True)
            if p.returncode:
                raise RuntimeError('基础候选验证门未通过：' + lane + ':' + p.stderr)
    out = (args.out or ROOT/'temp/runs/ai-joint-offload-20261023'/str(time.time_ns())).resolve()
    out.mkdir(parents=True, exist_ok=True)
    print('Results: ' + str(out), flush=True)
    print(f'{args.delay:g}秒后依次准备两路AI地图，随后共同正式{args.seconds:g}秒。', flush=True)
    time.sleep(args.delay)
    config = preflight(args.pid, args.fixture_metadata)
    config.update(seconds=args.seconds, identity=identity())
    result = execute(out, config)
    print(json.dumps(result, ensure_ascii=False, indent=2), flush=True)
    print('Results: ' + str(out), flush=True)
    if not result['passed']:
        raise RuntimeError('联合实验未通过，请回传Results；恢复状态见SUMMARY')


if __name__ == '__main__':
    main()
