"""Read-only qualification gate for the binary owned-worker component."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def identity():
    paths = [HERE/name for name in ('service.py', 'binary.hpp', 'qualification.py',
             'local_worker.cpp', 'cluster_worker.cpp', 'local_worker.exe', 'cluster_worker.exe')]
    paths += [HERE.parent/'ai-path-expanded-20261023'/name for name in ('worker.cpp', 'clock_bridge.dll')]
    paths += [HERE.parent/'ai-cluster-pending-20261023/worker.cpp']
    return {path.relative_to(ROOT).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest().upper() for path in paths}


def require_validation():
    current = json.loads((HERE/'VALIDATION_CURRENT.json').read_text(encoding='utf-8'))
    if current['identity'] != identity():
        raise ValueError('binary worker component changed since validation')
    receipt = Path(current['receipt'])
    result = json.loads(receipt.read_text(encoding='utf-8'))
    if not result.get('passed') or result.get('identity') != current['identity']:
        raise ValueError('binary worker qualification receipt identity/status mismatch')
    replay = result['replay']
    if len(replay) != 6 or sum(r['requests'] for r in replay) != 2336 or {(r['lane'], r['round']) for r in replay} != {(lane, n) for lane in ('local', 'cluster') for n in (1, 2, 3)}:
        raise ValueError('binary worker saved-game request replay incomplete')
    for r in replay:
        m = r['metrics']
        if not m['quit_acknowledged'] or m['pending_batches'] or m['sent_batches'] != m['completed_batches'] or m['dropped_jobs']:
            raise ValueError('binary worker replay did not finish all batches')
    required = {'invalid_command', 'partial_header', 'missing_quit', 'huge_frame', 'truncated_body',
                'ready_generation_mismatch', 'worker_exit_detected', 'malformed_responses_rejected'}
    if not required <= result['boundaries'].keys():
        raise ValueError('binary worker failure boundary coverage incomplete')
    if result['cluster512']['nodes'] != 512 or not result['cluster512']['metrics']['quit_acknowledged']:
        raise ValueError('binary worker cluster 512-node response not qualified')
    pending = result['finish_pending']
    if len(pending) != 2 or {r['lane'] for r in pending} != {'local', 'cluster'} or any(
        r['batches'] != 9 or not r['all_threads_joined'] or not r['all_pipes_closed'] or not r['metrics']['quit_acknowledged'] for r in pending):
        raise ValueError('binary worker pending-finish lifecycle incomplete')
    return dict(passed=True, receipt=str(receipt), saved_game_requests=2336,
                cluster512_nodes=512, identity=current['identity'])
