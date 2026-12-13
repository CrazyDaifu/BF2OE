"""Exact 30s public diagnostic flow with real collectors/owners and artificial AI."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import time
import types
import diagnose


def main():
    out = diagnose.HERE / 'combined-results' / str(time.time_ns())
    out.mkdir(parents=True)
    initial = diagnose.joint.identity()
    host = subprocess.Popen([str(diagnose.HERE / 'fixture_joint.exe'),
        str(out / 'host.json'), '50', 'normal'], stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True)
    old_preflight, old_subprocess = diagnose.joint.preflight, diagnose.subprocess
    old_root, old_argv = diagnose.ROOT, sys.argv
    try:
        metadata = json.loads(host.stdout.readline())
        diagnose.joint.save(out / 'HOST.json', metadata)
        diagnose.joint.preflight = lambda pid=None: old_preflight(fixture=out / 'HOST.json')
        launched = []
        def popen(command, **kwargs):
            if str(diagnose.ENGINE / 'lifecycle.py') in command:
                # Only discovery/output root change; lifecycle, both native
                # owners, workers, collector and formal30s policy stay real.
                code = ('import sys; from pathlib import Path; '
                    f'sys.path.insert(0,{str(diagnose.HERE)!r}); import run,lifecycle; '
                    'original=run.preflight; '
                    f'run.preflight=lambda pid=None: original(fixture=Path({str(out / "HOST.json")!r})); '
                    f'run.ROOT=Path({str(out)!r}); '
                    f'sys.argv=[{str(diagnose.ENGINE / "lifecycle.py")!r}]+sys.argv[1:]; lifecycle.main()')
                command = [sys.executable, '-X', 'utf8', '-B', '-c', code, *command[5:]]
                launched.append(True)
            return subprocess.Popen(command, **kwargs)
        diagnose.subprocess = types.SimpleNamespace(Popen=popen, PIPE=subprocess.PIPE,
            STDOUT=subprocess.STDOUT, CREATE_NO_WINDOW=subprocess.CREATE_NO_WINDOW,
            TimeoutExpired=subprocess.TimeoutExpired)
        diagnose.ROOT = out
        sys.argv = ['diagnose.py', '--delay', '0']
        stream = io.StringIO()
        with contextlib.redirect_stdout(stream):
            diagnose.main()
        (out / 'stdout.txt').write_text(stream.getvalue(), encoding='utf-8')
        reports = list(out.glob('temp/runs/ai-joint-pipeline-diagnostic-20261024/*/COMBINED_REPORT.json'))
        assert len(reports) == 1
        combined = diagnose.joint.read(reports[0])
        assert combined['passed'] and launched == [True], combined
        assert len(combined['sessions']) == 1
        session = combined['sessions'][0]
        assert session['simultaneous_seconds'] >= 29.9 and session['worker_threads'] == 4, session
        for lane in session['lanes'].values():
            assert lane['adopted'] > 0 and lane['adopted'] == lane['output_verified'] == lane['released']
            assert lane['publisher_transport']['protocol'] == 'PWB2' and lane['above_2g']
            assert lane['missed_ring_slots'] == 0 and not lane['worker_cleanup_errors']
        local = session['lanes']['local']
        assert local['native_plan']['plan_calls'] >= local['adopted']
        assert local['publisher_transport']['batch_operations_saved'] > 0
        assert local['failure_coverage']['event_count'] > 0
        assert host.poll() is None
        old_preflight(fixture=out / 'HOST.json')
        stdout, stderr = host.communicate(timeout=20)
        assert host.returncode == 0, (stdout, stderr)
        actual = {name: diagnose.joint.read(out / f'host.json.{name}.json') for name in ('local', 'cluster')}
        assert not any(actual['local'][key] for key in ('wrong_gp','wrong_fp','wrong_pc','wrong_args','wrong_state'))
        assert actual['cluster']['wrong_fp'] == 0
        assert initial == diagnose.joint.identity()
        diagnose.joint.save(out / 'RESULT.json', dict(passed=True, identity=initial,
            combined_report=str(reports[0]), actual=actual, summary=combined,
            scope='Full public 30s flow with real native owners/worker/collector and synthetic AI host. No game or FPS acceptance.'))
        print(json.dumps(dict(passed=True, out=str(out), formal_seconds=session['simultaneous_seconds'],
            adopted={name: lane['adopted'] for name,lane in session['lanes'].items()})))
    finally:
        diagnose.joint.preflight, diagnose.subprocess = old_preflight, old_subprocess
        diagnose.ROOT, sys.argv = old_root, old_argv
        if host.poll() is None:
            try:
                host.communicate(timeout=20)
            except subprocess.TimeoutExpired:
                host.terminate(); host.wait(timeout=5)


if __name__ == '__main__':
    main()
