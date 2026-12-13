"""Balanced narrow/bulk/bulk/narrow game capture, retaining P1 correctness gates."""
import argparse
import json
import math
from pathlib import Path
import statistics
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent/'ai-shadow-p1-20261020'))
from game_test import summarize, testkit


def stats(values):
    if not values:
        return {'count': 0}
    ordered = sorted(values)
    return {'count': len(values), 'sum': sum(values), 'median': statistics.median(values),
            'p95': ordered[math.ceil(.95*len(values))-1], 'max': ordered[-1]}


def measurements(folder):
    values = {}
    with (folder/'host-ticks.jsonl').open(encoding='utf-8') as file:
        for line in file:
            row = json.loads(line)
            reads = row['capture_read_metrics']
            items = dict(capture_ms=row['stage_wall_ms']['capture_read'],
                         rows=row['observed_entities'], read_calls=reads['calls'],
                         requested_bytes=reads['requested_bytes'], failed_calls=reads['failed_calls'])
            if 'capture_controller' in row['stage_wall_ms']:
                items['capture_controller_ms'] = row['stage_wall_ms']['capture_controller']
            if 'bulk_read_metrics' in row:
                for key in ('bulk_attempts', 'bulk_successes', 'fallback_groups'):
                    items[key] = row['bulk_read_metrics'][key]
            if row['observed_entities']:
                items['capture_ms_per_observed_row'] = items['capture_ms']/row['observed_entities']
                items['read_calls_per_observed_row'] = reads['calls']/row['observed_entities']
            for key, value in items.items():
                values.setdefault(key, []).append(value)
    return values


def comparison(phases):
    backends = list(dict.fromkeys(p['backend'] for p in phases))
    if len(backends) != 2:
        raise ValueError('comparison needs exactly two capture backends')
    pooled = {backend: {} for backend in backends}
    for phase in phases:
        for key, values in measurements(Path(phase['directory'])).items():
            pooled[phase['backend']].setdefault(key, []).extend(values)
    result = {backend: {key: stats(values) for key, values in keys.items()} for backend, keys in pooled.items()}
    if all('capture_ms' in pooled[b] for b in pooled):
        baseline, candidate = backends
        prefix = candidate+'_over_'+baseline+'_median_'
        result[prefix+'capture_time'] = result[candidate]['capture_ms']['median']/result[baseline]['capture_ms']['median']
        result[prefix+'read_calls'] = result[candidate]['read_calls']['median']/result[baseline]['read_calls']['median']
        if all('capture_controller_ms' in pooled[b] for b in backends):
            result[prefix+'capture_controller_time'] = (result[candidate]['capture_controller_ms']['median']/
                                                       result[baseline]['capture_controller_ms']['median'])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--phase-seconds', type=int, default=15)
    parser.add_argument('--hz', type=int, default=20)
    parser.add_argument('--compare-native', action='store_true', help='compare accepted Python bulk against native bulk')
    parser.add_argument('--out-dir', type=Path)
    args = parser.parse_args()
    if not 5 <= args.phase_seconds <= 60 or not 1 <= args.hz <= 20:
        parser.error('phase-seconds must be 5..60; hz must be 1..20')
    run_family = 'ai-native-reader-ab-20261020' if args.compare_native else 'ai-reader-ab-20261020'
    out = (args.out_dir or ROOT/'temp/runs'/run_family/str(time.time_ns())).resolve()
    out.mkdir(parents=True, exist_ok=False)
    report = {'scope': 'P1_LIVE_READER_ABBA', 'phases': [], 'engine_apply_allowed': False,
              'native_ai_work_replaced': False,
              'boundary': 'Separate live windows, not identical simultaneous snapshots. ABBA balances order, '
                          'not scene changes. Capture metrics exclude attach/module checks and include rejected rows; '
                          'results do not measure native AI/FPS gains.'}
    code = 0
    try:
        initial = None
        print(f'Results: {out}', flush=True)
        order = ('bulk', 'native', 'native', 'bulk') if args.compare_native else ('narrow', 'bulk', 'bulk', 'narrow')
        for n, backend in enumerate(order, 1):
            folder = out/f'{n}-{backend}'
            folder.mkdir()
            print(f'Phase {n}/4: {backend} reader, {args.phase_seconds}s. Keep the same BOT map running.', flush=True)
            live = testkit.live(folder, pid=args.pid, seconds=args.phase_seconds, hz=args.hz,
                                mode='process', variant='p1', capture_backend=backend)
            (folder/'RESULT.json').write_text(json.dumps({'live': live}, indent=2)+'\n', encoding='utf-8')
            summary = summarize(folder, live)
            report['phases'].append({'backend': backend, 'directory': str(folder), 'live': live, 'summary': summary})
            if summary['status'] != 'observation_test_passed':
                raise ValueError(f"phase {n} incomplete: {live.get('status')}; {live.get('reason', live.get('decisions'))}")
            if initial is None:
                initial = live['identity']
                args.pid = initial['pid']
            elif live['identity'] != initial:
                raise ValueError('process/module identity changed between phases; comparison invalid')
            print(f"Accepted current geometry: {summary['current_geometry_accepted_with_capture_age']}", flush=True)
        report['comparison'] = comparison(report['phases'])
        report['status'] = 'four_phase_observation_passed_performance_pending_review'
        print(json.dumps(report['comparison'], indent=2), flush=True)
    except KeyboardInterrupt:
        report['error'] = 'Interrupted by user'
        code = 130
    except Exception as error:
        report['error'] = f'{type(error).__name__}: {error}'
        print(report['error'], flush=True)
        code = 2
    finally:
        report['exit_code'] = code
        report.setdefault('status', 'incomplete')
        (out/'READER_AB_RESULT.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        print(f'Results: {out}', flush=True)
    return code


if __name__ == '__main__':
    raise SystemExit(main())
