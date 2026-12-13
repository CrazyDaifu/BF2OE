"""Analyze saved external-shadow evidence; does not read or write BF2."""
from collections import Counter
import argparse
import json
import math
from pathlib import Path
import statistics


def distribution(values):
    if not values:
        return {'count': 0}
    ordered = sorted(values)
    return {'count': len(values), 'min': ordered[0], 'median': statistics.median(ordered),
            'p95': ordered[math.ceil(len(ordered)*.95)-1], 'max': ordered[-1]}


def records(path):
    with path.open(encoding='utf-8-sig') as file:
        for line in file:
            if line.strip():
                yield json.loads(line)


def analyze(directory):
    result = json.loads((directory/'LIVE_RESULT.json').read_text(encoding='utf-8-sig'))
    raw = list(records(directory/'raw-observations.jsonl'))
    normalized = list(records(directory/'normalized.jsonl'))
    ticks = list(records(directory/'host-ticks.jsonl'))
    valid = [r for r in raw if r.get('scope') == 'runtime_raw_spatial_observation']
    by_key = {(n['worker_batch']['capture_epoch'], n['worker_batch']['sequence']): n['worker_batch']
              for n in normalized}
    changed, shared, lost, added, distances, ages = [], [], [], [], [], []
    checked = 0
    for tick in ticks:
        if tick.get('capture_age_ms') is not None:
            ages.append(tick['capture_age_ms'])
        if tick.get('same_batch_oracle') is not True:
            continue
        checked += 1
        previous = by_key[(tick['epoch'], tick['result_sequence'])]
        current = by_key[(tick['epoch'], tick['sequence'])]
        old = {r['observation_token']: r for r in previous['entities']}
        new = {r['observation_token']: r for r in current['entities']}
        common = old.keys() & new.keys()
        shared.append(len(common)); lost.append(len(old.keys()-new.keys())); added.append(len(new.keys()-old.keys()))
        moves = [math.hypot(old[k]['x']-new[k]['x'], old[k]['z']-new[k]['z']) for k in common]
        distances.extend(moves)
        changed.append(sum(d != 0 for d in moves))
    producer = Counter()
    raw_values = Counter()
    for frame in valid:
        producer.update(frame.get('producer_rejected', {}))
        raw_values.update(row['team_raw'] for row in frame['entities'])
    modules = json.loads((directory/'discovery.json').read_text(encoding='utf-8-sig'))['modules']
    exe_rows = [r for r in modules if r['name'].lower() == 'bf2.exe']
    unique_exe = {(r['path'].casefold(), r['base'], r['size']) for r in exe_rows}
    if checked != result['counters']['worker_results_checked']:
        raise ValueError('saved result count differs from trace')
    return {
        'scope': 'SAVED_GAME_CAPTURE_ANALYSIS', 'source_directory': str(directory.resolve()),
        'identity': result['identity'], 'engine_apply_allowed': False, 'native_ai_work_replaced': False,
        'status': result['status'], 'raw_frames': len(valid), 'normalized_frames': len(normalized),
        'host_ticks': len(ticks), 'same_batch_oracle_checked': checked,
        'observed_rows': sum(len(r['entities']) for r in valid),
        'rows_per_capture': distribution([len(r['entities']) for r in valid]),
        'producer_rejected': dict(producer),
        'source_capture_interval_ms': distribution([(r['capture_end_ns']-r['capture_start_ns'])/1e6 for r in valid]),
        'zero_measured_capture_intervals': sum(r['capture_end_ns'] == r['capture_start_ns'] for r in valid),
        'capture_age_at_result_ms': distribution(ages),
        'decisions': dict(Counter(t['decision'] for t in ticks)),
        'shared_tokens_per_result': distribution(shared), 'lost_tokens_per_result': distribution(lost),
        'added_tokens_per_result': distribution(added), 'moving_shared_tokens_per_result': distribution(changed),
        'shared_token_xz_displacement': distribution(distances),
        'raw_team_value_counts_not_faction_decoding': dict(raw_values),
        'exe_enumeration_rows': len(exe_rows), 'exe_unique_mappings': len(unique_exe),
        'boundary': 'Saved game observations and offline analysis; oracle compares submitted batch, '
                    'not current-world equivalence. Timing is producer-clock quantized, not precise CPU cost. '
                    'Observation tokens do not prove native identity; missing rows are not deaths.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    value = analyze(args.directory)
    with args.output.open('x', encoding='utf-8') as file:
        json.dump(value, file, indent=2, ensure_ascii=False)
        file.write('\n')
    print(json.dumps(value, ensure_ascii=False))


if __name__ == '__main__':
    main()
