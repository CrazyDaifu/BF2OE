"""Real collector/target with only AI discovery and experiment replaced by stubs."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import time
import types
import uuid
import diagnose


def main():
    cases = []
    output = diagnose.HERE/'launcher-results'/(str(time.time_ns())+'-'+uuid.uuid4().hex[:8])
    output.mkdir(parents=True)
    original_preflight = diagnose.joint.preflight
    original_subprocess = diagnose.subprocess
    original_root, original_argv = diagnose.ROOT, sys.argv
    try:
        for case in ('normal', 'crash', 'pre_ready_failure', 'collector_loss'):
            folder = output/case
            folder.mkdir()
            target = subprocess.Popen([str(diagnose.COLLECTOR_HOME/'fixture_crash.exe')] +
                (['av'] if case == 'crash' else []), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            pid, ticks = map(int, target.stdout.readline().split())
            experiment_launched = []
            stub = folder/'experiment'
            stub.mkdir()

            def popen(command, **kwargs):
                if str(diagnose.ENGINE/'lifecycle.py') in command:
                    # This checkpoint must be after native attach READY, not just Popen.
                    ready = list(folder.glob('temp/runs/ai-joint-pipeline-diagnostic-20261024/*/debugger/READY.json'))
                    assert len(ready) == 1, ready
                    experiment_launched.append(True)
                    program = ('import time; print(' + repr('Results: '+str(stub)) +
                               ',flush=True); time.sleep(2.5)')
                    return subprocess.Popen([sys.executable, '-u', '-c', program], **kwargs)
                command = list(command)
                if str(diagnose.COLLECTOR_HOME/'crash_capture.exe') in command:
                    if case == 'pre_ready_failure':
                        command[command.index('--ticks')+1] = str(ticks+1)
                    elif case == 'collector_loss':
                        command[command.index('--seconds')+1] = '0.2'
                return subprocess.Popen(command, **kwargs)

            diagnose.subprocess = types.SimpleNamespace(Popen=popen, PIPE=subprocess.PIPE,
                STDOUT=subprocess.STDOUT, CREATE_NO_WINDOW=subprocess.CREATE_NO_WINDOW,
                TimeoutExpired=subprocess.TimeoutExpired)
            diagnose.joint.preflight = lambda supplied_pid=None: dict(pid=pid, creation_ticks=ticks)
            diagnose.ROOT = folder
            sys.argv = ['diagnose.py', '--pid', str(pid), '--delay', '0']
            stream = io.StringIO()
            try:
                caught = None
                with contextlib.redirect_stdout(stream):
                    try:
                        diagnose.main()
                    except RuntimeError as exc:
                        caught = str(exc)
                assert bool(caught) == (case == 'pre_ready_failure'), caught
                (folder/'stdout.txt').write_text(stream.getvalue(), encoding='utf-8')
                results = list(folder.glob('temp/runs/ai-joint-pipeline-diagnostic-20261024/*/RESULT.json'))
                assert len(results) == 1
                result = json.loads(results[0].read_text(encoding='utf-8'))
                capture = json.loads((results[0].parent/'debugger/CAPTURE.json').read_text(encoding='utf-8'))
                assert experiment_launched == ([] if case == 'pre_ready_failure' else [True])
                assert result['diagnostic_finished'], result
                if case != 'pre_ready_failure':
                    assert result['collector_exit'] == 0 and capture['detach_ok'], (result, capture)
                assert result['capture_lost'] == (case == 'collector_loss'), result
                exceptions = list((results[0].parent/'debugger').glob('exception_*.json'))
                if case != 'crash':
                    assert result['target_alive'] and target.poll() is None
                    assert not exceptions
                    if case == 'collector_loss':
                        assert (stub/'STOP').exists()
                else:
                    target.wait(timeout=6)
                    assert not result['target_alive']
                    records = [json.loads(p.read_text(encoding='utf-8')) for p in exceptions]
                    assert any(x['first_chance'] for x in records)
                    assert any(not x['first_chance'] and x['dump_ok'] for x in records)
                    assert all(x['code'] == 0xC0000005 and x['context_ok'] for x in records)
                    assert all(x['information'][1] == 0x1234 for x in records), records
                    dumps = list((results[0].parent/'debugger').glob('*.dmp'))
                    assert dumps and all(p.read_bytes()[:4] == b'MDMP' for p in dumps)
                cases.append(dict(case=case, passed=True, result=result, capture=capture))
            finally:
                if target.poll() is None:
                    target.terminate()  # This harness owns only the artificial target.
                target.communicate(timeout=6)
        diagnose.joint.save(output/'RESULT.json', dict(passed=True, cases=cases,
            scope='Real exception collector and artificial x86 target; AI experiment replaced with timing stub.'))
        print(json.dumps(dict(passed=True, out=str(output))))
    finally:
        diagnose.joint.preflight = original_preflight
        diagnose.subprocess = original_subprocess
        diagnose.ROOT, sys.argv = original_root, original_argv


if __name__ == '__main__':
    main()
