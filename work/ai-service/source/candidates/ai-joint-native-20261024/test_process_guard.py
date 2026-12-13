"""Real child-process identity and abandoned-session/living-lane lock checks."""
import ctypes as C
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from process_guard import ProcessGuard, current_identity
from session_lock import SessionLease

HERE = Path(__file__).resolve().parent


def child(kind, pid, ticks):
    lease = SessionLease(pid, ticks, kind) if kind != 'process' else None
    try:
        print(json.dumps(current_identity()), flush=True)
        sys.stdin.buffer.read(1)
    finally:
        if lease is not None:
            lease.close()


def start(kind, identity, children):
    process = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', str(Path(__file__).resolve()),
        '--child', kind, str(identity['pid']), str(identity['creation_ticks'])],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    children.append(process)
    line = process.stdout.readline()
    if not line:
        raise RuntimeError('guard fixture child failed: ' + process.stderr.read())
    return process, json.loads(line)


def reject_session(identity, expected):
    try:
        lease = SessionLease(identity['pid'], identity['creation_ticks'])
    except RuntimeError as exc:
        message = str(exc)
        assert expected in message, message
        return message
    else:
        lease.close()
        raise AssertionError('overlapping session lease unexpectedly acquired')


def main():
    out = HERE/'guard-results'/str(time.time_ns())
    out.mkdir(parents=True)
    namespace = current_identity()  # This test's own PID/FILETIME; never game IDs.
    result = dict(passed=False, namespace=namespace, checks={})
    children, guards = [], []
    api, retained = None, None
    try:
        process, identity = start('process', namespace, children)
        guard = ProcessGuard(**identity)
        guards.append(guard)
        assert guard.identity() == identity and guard.alive()
        result['checks']['correct_filetime'] = identity
        try:
            bad = ProcessGuard(identity['pid'], identity['creation_ticks'] + 1)
        except ValueError as exc:
            result['checks']['wrong_filetime_rejected'] = str(exc)
        else:
            bad.close()
            raise AssertionError('wrong FILETIME was accepted')
        process.terminate()
        process.wait(timeout=5)
        assert not guard.alive()
        # A retained process-object handle must stay signaled even while a new
        # child exists; it must never reopen a PID on each alive() check.
        replacement, replacement_identity = start('process', namespace, children)
        states = [guard.alive() for _ in range(10)]
        assert states == [False] * 10
        result['checks']['exit_latched'] = dict(pid=identity['pid'], returncode=process.returncode,
            repeated_alive=states, replacement=replacement_identity)
        replacement.stdin.write('x')
        replacement.stdin.flush()
        replacement.wait(timeout=5)

        supervisor, supervisor_identity = start('Session', namespace, children)
        result['checks']['active_session_rejected'] = reject_session(namespace, 'Session')
        lane, lane_identity = start('Lane_local', namespace, children)
        api = C.WinDLL('kernel32', use_last_error=True)
        api.CreateMutexW.argtypes = [C.c_void_p, C.c_int, C.c_wchar_p]
        api.CreateMutexW.restype = C.c_void_p
        api.CloseHandle.argtypes = [C.c_void_p]
        retained = api.CreateMutexW(None, False,
            f'Local\\BF2AIJointSession_{namespace["pid"]}_{namespace["creation_ticks"]}')
        if not retained:
            raise C.WinError(C.get_last_error())
        supervisor.terminate()
        supervisor.wait(timeout=5)
        assert lane.poll() is None
        message = reject_session(namespace, 'Lane_local')
        result['checks']['abandoned_supervisor_living_lane_rejected'] = dict(
            supervisor=supervisor_identity, supervisor_returncode=supervisor.returncode,
            lane=lane_identity, lane_alive=True, session_mutex_object_retained=True, error=message)
        lane.stdin.write('x')
        lane.stdin.flush()
        lane.wait(timeout=5)
        assert lane.returncode == 0
        lease = SessionLease(namespace['pid'], namespace['creation_ticks'])
        lease.close()
        result['checks']['after_lane_exit_reacquired'] = dict(lane_returncode=lane.returncode, acquired=True)
        result['passed'] = True
    except BaseException as exc:
        result['error'] = dict(type=type(exc).__name__, message=str(exc))
        raise
    finally:
        for guard in guards:
            guard.close()
        if retained is not None:
            api.CloseHandle(retained)
        result['children'] = []
        for process in children:
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=5)
            result['children'].append(dict(pid=process.pid, returncode=process.returncode))
            for stream in (process.stdin, process.stdout, process.stderr):
                if stream is not None:
                    stream.close()
        (out/'RESULT.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
        print('Results: ' + str(out), flush=True)
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--child':
        child(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]))
    else:
        main()
