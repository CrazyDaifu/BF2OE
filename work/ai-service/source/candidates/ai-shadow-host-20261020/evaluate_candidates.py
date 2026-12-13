"""Offline proof on recorded, unclassified observed positions, never engine state."""
import argparse
import json
import math
from pathlib import Path
import statistics


def load(path):
    frames = []
    with path.open(encoding='utf-8-sig') as file:
        for line in file:
            batch = json.loads(line)['worker_batch']
            if batch['query_semantics'] != 'unclassified_xz_proximity_no_team_semantics':
                raise ValueError('requires unclassified observation batches')
            if any(e['team'] != 1 for e in batch['entities']):
                raise ValueError('query group is not constant')
            frames.append(batch)
    return frames


def d2(a, b):
    return (a['x']-b['x'])**2+(a['z']-b['z'])**2


def signature(rows):
    return (len(rows), min(rows)[1] if rows else 0)


def evaluate(frames, margin):
    statistics_ = dict(frame_pairs=0, queries=0, oracle_pairs=0, worker_pairs=0,
                       worker_candidates=0, bounds_checked=0, host_distance_tested=0,
                       safe_exclusions=0, new_entity_tests=0, fast_entity_repairs=0,
                       fallback_queries=0)
    pair_reductions = []
    for old, current in zip(frames, frames[1:]):
        if old['capture_epoch'] != current['capture_epoch']:
            continue
        old_rows, current_rows = old['entities'], current['entities']
        old_map = {e['observation_token']: e for e in old_rows}
        old_queries = {e['observation_token'] for e in old_rows[:128]}
        moved = {e['observation_token']: math.sqrt(d2(e, old_map[e['observation_token']]))
                 for e in current_rows if e['observation_token'] in old_map}
        tested_before = statistics_['host_distance_tested']
        baseline = 0
        for query in current_rows[:128]:
            token = query['observation_token']
            oracle = [(d2(query, e), e['observation_token']) for e in current_rows if e['observation_token'] != token
                      and d2(query, e) <= 80**2]
            statistics_['oracle_pairs'] += len(current_rows)-1
            baseline += len(current_rows)-1
            statistics_['queries'] += 1
            fallback = token not in old_queries or moved[token] > margin-1e-6
            if fallback:
                statistics_['fallback_queries'] += 1
                candidates = None
            else:
                previous_query = old_map[token]
                candidates = {e['observation_token'] for e in old_rows
                              if e['observation_token'] != token and d2(previous_query, e) <= (80+margin+1e-6)**2}
                statistics_['worker_pairs'] += len(old_rows)-1
                statistics_['worker_candidates'] += len(candidates)
            refined = []
            for entity in current_rows:
                target = entity['observation_token']
                if target == token:
                    continue
                test = fallback
                if not fallback:
                    statistics_['bounds_checked'] += 1
                    if target not in old_map:
                        statistics_['new_entity_tests'] += 1
                        test = True
                    elif moved[token]+moved[target] > margin-1e-6:
                        statistics_['fast_entity_repairs'] += 1
                        test = True
                    elif target in candidates:
                        test = True
                    else:
                        statistics_['safe_exclusions'] += 1
                if test:
                    statistics_['host_distance_tested'] += 1
                    distance = d2(query, entity)
                    if distance <= 80**2:
                        refined.append((distance, target))
            if signature(refined) != signature(oracle) or set(refined) != set(oracle):
                raise ValueError(f'candidate refinement missed current observed neighbor: {current["sequence"]}/{token}')
        statistics_['frame_pairs'] += 1
        pair_reductions.append(1-(statistics_['host_distance_tested']-tested_before)/baseline if baseline else 0)
    statistics_['host_exact_distance_reduction'] = 1-statistics_['host_distance_tested']/statistics_['oracle_pairs']
    statistics_['per_pair_median_distance_reduction'] = statistics.median(pair_reductions)
    return statistics_


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('normalized', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    frames = load(args.normalized)
    result = {'scope': 'OFFLINE_RECORDED_OBSERVATION_CANDIDATE_PROOF',
              'source': str(args.normalized.resolve()), 'frames': len(frames),
              'engine_apply_allowed': False, 'native_ai_work_replaced': False,
              'margins': {str(margin): evaluate(frames, margin) for margin in (2, 4, 8)},
              'boundary': 'Triangle bound proves only current observed geometry. Host still performs O(B*N) cheap '
                          'bounds plus token mapping/displacement preparation. Exact-distance counts are not CPU savings. '
                          'Historical capture retains its scope; no new runtime execution.'}
    with args.output.open('x', encoding='utf-8') as file:
        json.dump(result, file, indent=2)
    print(json.dumps(result))


if __name__ == '__main__':
    main()
