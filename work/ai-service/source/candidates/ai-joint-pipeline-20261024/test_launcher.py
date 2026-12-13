"""Exercise the public three-round launcher, substituting artificial discovery."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import time
import uuid
import lifecycle
import run


def main():
    out = run.HERE/'launcher-results'/(str(time.time_ns())+'-'+uuid.uuid4().hex[:8])
    out.mkdir(parents=True)
    host = subprocess.Popen([str(run.HERE/'fixture_joint.exe'), (out/'host.json').as_posix(),
        '16', 'normal'], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    original_root, original_preflight, original_argv = run.ROOT, run.preflight, sys.argv
    try:
        metadata = json.loads(host.stdout.readline())
        run.save(out/'HOST.json', metadata)
        run.ROOT = out
        run.preflight = lambda pid=None: original_preflight(fixture=out/'HOST.json')
        sys.argv = ['lifecycle.py', '--rounds', '3', '--seconds', '1', '--delay', '0']
        stream = io.StringIO()
        with contextlib.redirect_stdout(stream):
            lifecycle.main()
        (out/'launcher.stdout.txt').write_text(stream.getvalue(), encoding='utf-8')
        results = list((out/'temp/runs/ai-joint-pipeline-20261024').glob('*/RESULT.json'))
        assert len(results) == 1
        result = run.read(results[0])
        assert result['passed'] and len(result['rounds']) == 3, result
        assert host.poll() is None, 'host must survive all rounds'
        original_preflight(fixture=out/'HOST.json')
        stdout, stderr = host.communicate(timeout=20)
        assert host.returncode == 0, (stdout, stderr)
        local = run.read(out/'host.json.local.json')
        cluster = run.read(out/'host.json.cluster.json')
        assert not any(local[k] for k in ('wrong_gp', 'wrong_fp', 'wrong_pc', 'wrong_args', 'wrong_state'))
        assert cluster['wrong_fp'] == 0
        run.save(out/'RESULT.json', dict(passed=True, identity=run.identity(), result=result,
            scope='Exact public launcher with artificial preflight and private output root; three fresh finite sessions.'))
        print(json.dumps(dict(passed=True, out=str(out))))
    finally:
        run.ROOT, run.preflight, sys.argv = original_root, original_preflight, original_argv
        if host.poll() is None:
            try:
                host.communicate(timeout=20)
            except subprocess.TimeoutExpired:
                host.terminate()
                host.wait(timeout=5)


if __name__ == '__main__':
    main()
