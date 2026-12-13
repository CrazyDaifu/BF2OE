"""Small actual pipe/worker fixture: moving geometry and cross-epoch rejection."""
import json
from pathlib import Path
import struct
import subprocess
import time

HERE = Path(__file__).resolve().parent
HEADER = struct.Struct('<IIIIQQ')
ROW = struct.Struct('<IIff')


def run(mode):
    p = subprocess.Popen([str(HERE/'ai_shadow_host_p1.exe'), mode, '100'],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    ticks = []
    try:
        p.stdin.write(struct.pack('<8sI', b'B2LIVE01', 1)); p.stdin.flush()
        assert json.loads(p.stdout.readline())['record'] == 'ready'
        for frame in range(14):
            epoch, sequence = (1, frame+1) if frame < 7 else (2, frame-6)
            stamp = time.monotonic_ns()
            rows = [(i+1, 1, float((i % 4)*20+frame), float((i//4)*20)) for i in range(16)]
            data = HEADER.pack(epoch, sequence, len(rows), 1, stamp, stamp)
            data += b''.join(ROW.pack(*row) for row in rows)
            p.stdin.write(data); p.stdin.flush()
            tick = json.loads(p.stdout.readline()); ticks.append(tick)
            if tick['decision'] == 'RefinedDiagnostic':
                assert tick['current_observed_oracle'] is True and tick['same_batch_oracle'] is True
            time.sleep(.2 if frame == 3 else .01)
        p.stdin.close()
        stopped = json.loads(p.stdout.readline())
        p.wait(timeout=5)
        assert p.returncode == 0, p.stderr.read().decode()
        assert stopped['record'] == 'stopped'
        decisions = [t['decision'] for t in ticks]
        assert 'RefinedDiagnostic' in decisions, decisions
        assert 'Expired' in decisions, decisions
        assert 'stale_epoch_or_session' in decisions, decisions
        return {'mode': mode, 'frames': len(ticks), 'decisions': decisions,
                'host_exit_code': p.returncode}
    finally:
        if p.poll() is None:
            p.kill(); p.wait(timeout=5)


if __name__ == '__main__':
    print(json.dumps({'scope': 'P1_PIPE_GEOMETRY_FIXTURE', 'engine_apply_allowed': False,
                      'modes': [run('thread'), run('process')]}))
