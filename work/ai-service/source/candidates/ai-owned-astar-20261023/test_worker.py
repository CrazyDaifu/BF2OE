"""Offline owned graph worker contracts; no game memory or native equivalence.

Protocol little endian: OAStar01, u32 N/M/J/C, u64 graph_generation;
N * (3 f32 center, u32 material), (N+1) u32 CSR offsets,
M * (u32 target,f32 weight), C f32 material costs,
J * (u64 request_id,u64 request_generation,u32 start,u32 goal,6 u32 XYZ bits).
request_generation is distinct from graph_generation. Parent owner validates
both against its current state when committing; worker only returns owned data.
"""
from pathlib import Path
import heapq
import json
import math
import struct
import subprocess
import time

ROOT = Path(__file__).resolve().parent


def write_input(path, nodes, adjacency, costs, jobs, graph_generation=1):
    offsets = [0]
    edges = []
    for row in adjacency:
        edges.extend(row)
        offsets.append(len(edges))
    with Path(path).open('wb') as f:
        f.write(struct.pack('<8sIIIIQ', b'OAStar01', len(nodes), len(edges), len(jobs), len(costs), graph_generation))
        for x, y, z, material in nodes:
            f.write(struct.pack('<fffI', x, y, z, material))
        f.write(struct.pack('<' + 'I' * len(offsets), *offsets))
        for target, weight in edges:
            f.write(struct.pack('<If', target, weight))
        f.write(struct.pack('<' + 'f' * len(costs), *costs))
        for j in jobs:
            f.write(struct.pack('<QQII6I', j['request_id'], j['generation'], j['start'], j['goal'], *j['xyz_bits']))


def run_input(path, threads):
    p = subprocess.run([str(ROOT / 'worker.exe'), str(path), str(threads)], capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def select_publishable(result, current_graph_generation, active_requests):
    """Owner-side example: never publish a stale/cancelled shadow result.

    active_requests maps request_id to current request generation. Removing a
    request cancels it; replacing its generation supersedes earlier work.
    This pure helper does not install any paths into BF2.
    """
    if result['graph_generation'] != current_graph_generation:
        return []
    return [r for r in result['results']
            if active_requests.get(r['request_id']) == r['generation']
            and r['status'] == 'found']


def job(i, start, goal, generation=7):
    return dict(request_id=i, generation=generation, start=start, goal=goal,
                xyz_bits=[0x80000000, 0x3F800000, 0x3F000000, 0x40000000, 0, 0x40400000])


def reference(nodes, adjacency, costs, j):
    n = len(nodes)
    if not (j['start'] < n and j['goal'] < n):
        return 'invalid_id', [], 0, 0
    if costs[nodes[j['start']][3]] < 0 or costs[nodes[j['goal']][3]] < 0:
        return 'blocked', [], 0, 0
    # Inputs deliberately exactly representable float32 for this oracle suite.
    dist = [math.inf] * n
    parent = [None] * n
    start, goal = j['start'], j['goal']
    dist[start] = 0
    q, expansions = [(0, start)], 0
    while q:
        d, v = heapq.heappop(q)
        if d != dist[v]:
            continue
        expansions += 1
        if v == goal:
            path = [v]
            while v != start:
                v = parent[v]
                path.append(v)
            return 'found', path[::-1], expansions, d
        for to, weight in adjacency[v]:
            if costs[nodes[to][3]] < 0:
                continue
            candidate = d + weight * costs[nodes[to][3]]
            if candidate < dist[to]:
                dist[to], parent[to] = candidate, v
                heapq.heappush(q, (candidate, to))
    return 'disconnected', [], expansions, 0


def check_batch(out, label, nodes, adjacency, costs, jobs):
    path = out / (label + '.bin')
    write_input(path, nodes, adjacency, costs, jobs, graph_generation=19)
    baseline = None
    metrics = {}
    for threads in (1, 2, 4):
        result = run_input(path, threads)
        assert result['actual_threads'] == threads
        assert result['graph_generation'] == 19
        assert len(result['results']) == len(jobs)
        for j, r in zip(jobs, result['results']):
            assert (r['request_id'], r['generation'], r['xyz_bits']) == (j['request_id'], j['generation'], j['xyz_bits'])
            expected = reference(nodes, adjacency, costs, j)
            assert (r['status'], r['path'], r['expansions'], r['cost']) == expected
        if baseline is None:
            baseline = result['results']
        else:
            assert baseline == result['results'], (label, threads)
        metrics[str(threads)] = {'host_wall_ms': result['host_wall_ms'], 'jobs_per_host_second': len(jobs) * 1000 / result['host_wall_ms']}
        (out / f'{label}-{threads}.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    return baseline, metrics


def main():
    out = ROOT / 'worker-fixture-results' / str(time.time_ns())
    out.mkdir(parents=True)
    nodes = [(float(i), 0., 0., i % 2) for i in range(6)]
    adjacency = [[(2, 1.), (1, 1.)], [(3, 1.)], [(3, 1.)], [(4, 0.)], [(3, 0.)], []]
    jobs = [job(1, 0, 4), job(2, 2, 2), job(3, 0, 5), job(4, 50, 2), job(5, 0, 4, 8)]
    rows, small = check_batch(out, 'boundaries', nodes, adjacency, [1., 1.], jobs)
    assert rows[0]['path'] == [0, 1, 3, 4], 'equal costs tie breaks by node id'
    _, material = check_batch(out, 'material-costs', nodes, adjacency, [1., 2.], jobs)
    blocked_rows, _ = check_batch(out, 'blocked-material', nodes, adjacency, [1., -1.], jobs + [job(6, 1, 2), job(7, 0, 1)])
    assert blocked_rows[-1]['status'] == blocked_rows[-2]['status'] == 'blocked'
    assert blocked_rows[0]['status'] == 'disconnected'
    _, _ = check_batch(out, 'zero-cost', nodes, adjacency, [0., 0.], jobs)
    # Main-owner commit simulation: superseded request, cancelled request, and
    # replaced map must not publish late worker results.
    current = {1: 8, 2: 7, 4: 7, 5: 8}  # request 3 cancelled; request 1 replaced
    completed = {'graph_generation': 19, 'results': rows}
    adopted = [r['request_id'] for r in select_publishable(completed, 19, current)]
    assert adopted == [2, 5]
    assert select_publishable(completed, 20, current) == []
    assert select_publishable(completed, 19, {}) == []
    n = 4096
    large_nodes = [(float(i % 64), 0., float(i // 64), i % 2) for i in range(n)]
    large_adj = []
    for i in range(n):
        neighbors = []
        if i % 64: neighbors.append((i - 1, 1.))
        if i % 64 < 63: neighbors.append((i + 1, 1.))
        if i >= 64: neighbors.append((i - 64, 1.))
        if i + 64 < n: neighbors.append((i + 64, 1.))
        large_adj.append(neighbors)
    _, large = check_batch(out, 'large-batch', large_nodes, large_adj, [1., 1.5], [job(i + 100, i * 31 % n, n - 1 - i * 17 % n) for i in range(256)])
    rejections = []
    for label, weight, costs in [('negative-weight', -1., [1., 1.]), ('nan-weight', math.nan, [1., 1.]), ('infinite-weight', math.inf, [1., 1.]), ('nan-cost', 1., [math.nan, 1.]), ('infinite-cost', 1., [math.inf, 1.])]:
        bad = out / (label + '.bin')
        write_input(bad, nodes, [[(1, weight)], [], [], [], [], []], costs, jobs)
        p = subprocess.run([str(ROOT / 'worker.exe'), str(bad), '2'], capture_output=True, text=True)
        assert p.returncode != 0 and ('nonfinite' in p.stderr or 'negative' in p.stderr)
        rejections.append(label)
    summary = dict(passed=True, policy='shadow h=0; f32 inputs, binary64 distances, /fp:strict; no native equivalence',
                   request_generation_distinct_from_graph_generation=True,
                   cancellation={'adopted': adopted, 'superseded': [1], 'cancelled': [3], 'map_epoch_mismatch_dropped_all': True},
                   rejected=rejections, host_wall_only={'boundaries': small, 'material': material, 'large': large})
    (out / 'RESULT.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    print('Results:', out)
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    main()
