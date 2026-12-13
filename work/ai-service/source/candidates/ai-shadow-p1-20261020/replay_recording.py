"""Saved observations through P1 native worker; explicitly offline, no source refresh."""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import statistics
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'ai-shadow-host-20261020'))
from testkit import Host


def distribution(values):
    if not values:
        return {'count': 0}
    ordered = sorted(values)
    return {'count': len(values), 'sum': sum(values), 'median': statistics.median(values),
            'p95': ordered[math.ceil(.95*len(values))-1], 'max': ordered[-1]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('--out-dir', type=Path, required=True)
    args = parser.parse_args()
    args.out_dir.mkdir(parents=True, exist_ok=False)
    with args.input.open(encoding='utf-8-sig') as file:
        records = [json.loads(line) for line in file if line.strip()]
    report = {'scope': 'OFFLINE_RECORDED_GAME_CANDIDATE_REPLAY', 'source': str(args.input.resolve()),
              'runtime_collection_performed': False, 'engine_apply_allowed': False,
              'native_ai_work_replaced': False, 'input_frames': len(records), 'modes': {}}
    for mode in ('thread', 'process'):
        host = Host(mode, variant='p1')
        decisions, sums, times = Counter(), Counter(), {}
        try:
            with (args.out_dir/f'{mode}.jsonl').open('x', encoding='utf-8') as output:
                for record in records:
                    time.sleep(.002)  # Replay driver only; not source capture spacing.
                    result = host.tick(record)
                    if result['decision'] == 'RefinedDiagnostic':
                        if result.get('same_batch_oracle') is not True or result.get('current_observed_oracle') is not True:
                            raise ValueError('candidate/current geometry oracle failed')
                    decisions[result['decision']] += 1
                    if result['result_sequence'] is not None:
                        for key in ('worker_distance_tested', 'worker_candidates', 'host_distance_tested',
                                    'bounds_checked', 'repairs', 'fallback_queries', 'refined_queries',
                                    'fast_bound_queries', 'direct_candidate_visits'):
                            if result.get(key) is not None:
                                sums[key] += result[key]
                        for key in ('worker_build_wall_us', 'refine_wall_us', 'current_oracle_wall_us', 'candidate_oracle_wall_us'):
                            if result.get(key) is not None:
                                times.setdefault(key, []).append(result[key])
                    output.write(json.dumps(result)+'\n')
        finally:
            host.close()
        if host.process.returncode or not decisions['RefinedDiagnostic']:
            raise ValueError(f'replay failed: {mode}, {host.process.returncode}, {host.errors}')
        report['modes'][mode] = {'decisions': dict(decisions), 'work_counts': dict(sums),
                                 'phase_wall_us': {k: distribution(v) for k, v in times.items()},
                                 'host_exit_code': host.process.returncode}
    report['boundary'] = ('Only the current observed geometry is checked, not native perception. Driver pacing is '
                          'synthetic and old capture timestamps remain unchanged. No CPU/FPS causal comparison; '
                          'host mapping/displacement/bounds are included in refine, oracle is separate diagnostic work.')
    (args.out_dir/'RESULT.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
