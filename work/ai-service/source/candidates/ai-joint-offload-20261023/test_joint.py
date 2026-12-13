"""Same-process, same-image local+cluster adoption and cooperative stop gate."""
import argparse
import json
import subprocess
import time
from pathlib import Path
import run

HERE = Path(__file__).resolve().parent
CASES = ('normal', 'grow', 'empty', 'stop', 'peer_failure_local', 'peer_failure_cluster')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', nargs='?', choices=CASES, default='normal')
    args = parser.parse_args()
    out = HERE/'fixture-results'/str(time.time_ns())
    out.mkdir(parents=True)
    host = None
    try:
        host = subprocess.Popen([str(HERE/'fixture_joint.exe'),
            (out/'host.json').as_posix(), '8', args.case if args.case in ('grow', 'empty') else 'normal'],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        metadata = json.loads(host.stdout.readline())
        assert metadata['local']['pid'] == metadata['cluster']['pid']
        assert metadata['local']['module_base'] == metadata['cluster']['module_base']
        run.save(out/'HOST.json', metadata)
        config = run.preflight(fixture=out/'HOST.json')
        current = run.identity()
        config.update(seconds=2, identity=current)
        summary = run.execute(out/'session', config, case=args.case)
        assert host.poll() is None, 'artificial host exited before controller restoration'
        assert summary['restore_free'] == dict(local=True, cluster=True), summary
        assert summary['worker_threads'] == 4, summary
        fault = args.case.startswith('peer_failure_')
        assert summary['passed'] is not fault, summary
        if args.case in ('normal', 'grow', 'empty'):
            assert summary['formal_overlap_seconds'] >= 1.8, summary
            assert summary['both_lanes_adopted'], summary
            assert all(summary['lanes'][lane]['adopted'] > 0 for lane in ('local', 'cluster'))
        stdout, stderr = host.communicate(timeout=12)
        assert host.returncode == 0, dict(exit=host.returncode, stdout=stdout, stderr=stderr)
        result = run.read(out/'host.json')
        local = run.read(out/'host.json.local.json')
        cluster = run.read(out/'host.json.cluster.json')
        assert result['local_exit'] == result['cluster_exit'] == 0, result
        assert not any(local[key] for key in ('wrong_gp', 'wrong_fp', 'wrong_pc', 'wrong_args', 'wrong_state')), local
        assert cluster['wrong_fp'] == 0, cluster
        run.save(out/'RESULT.json', dict(passed=True, case=args.case, identity=current,
            summary=summary, host=dict(joint=result, local=local, cluster=cluster),
            scope='Artificial same-image simultaneous owners; not game/FPS/native search equivalence.'))
        print(json.dumps(dict(passed=True, case=args.case, out=str(out), summary=summary), indent=2))
    except BaseException as exc:
        run.save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        raise
    finally:
        if host is not None and host.poll() is None:
            # Let the bounded fixture finish normally after controller cleanup.
            try:
                host.communicate(timeout=12)
            except subprocess.TimeoutExpired:
                host.terminate()
                host.wait(timeout=3)


if __name__ == '__main__':
    main()
