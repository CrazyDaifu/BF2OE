"""30-second native input capture -> owned map copy -> threaded shadow search.

The center graph is a connectivity/throughput prototype, not native A* parity.
No returned path is installed into BF2. Map copy occurs after capture, not at
each historical request's epoch; matching endpoint rows is only a filter.
"""
from pathlib import Path
import argparse
from collections import Counter
import json
import math
import struct
import subprocess
import sys
import time

import test_worker as worker

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CAPTURE = HERE.parent / 'ai-astar-inputs-20261023' / 'observe.py'
STRIDES = dict(nodes=24, polygons=20, node_polygons=4, vertices=12,
               vertex_indices=4, neighbors=4)


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def save(path, value):
    Path(path).write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def build_graph(folder, entry):
    """Validate all six copied arrays; retain native neighbor order/multiplicity."""
    arrays = {}
    for key, stride in STRIDES.items():
        raw = (folder / entry['files'][key]).read_bytes()
        if len(raw) != entry['counts'][key] * stride:
            raise ValueError(f'{key}: inconsistent byte count')
        arrays[key] = raw
    costs_raw = (folder / entry['files']['costs']).read_bytes()
    if not costs_raw or len(costs_raw) % 4:
        raise ValueError('invalid cost array')
    costs = [v[0] for v in struct.iter_unpack('<f', costs_raw)]
    if not all(math.isfinite(x) for x in costs):
        raise ValueError('nonfinite cost')
    vertices = list(struct.iter_unpack('<fff', arrays['vertices']))
    vi = [v[0] for v in struct.iter_unpack('<I', arrays['vertex_indices'])]
    neighbors = [v[0] for v in struct.iter_unpack('<I', arrays['neighbors'])]
    count = entry['counts']['polygons']
    nodes, rows = [], []
    for i in range(count):
        degree, material, region, first = struct.unpack_from('<BBHI', arrays['polygons'], i * 20)
        normal = struct.unpack_from('<fff', arrays['polygons'], i * 20 + 8)
        if not degree or material >= len(costs) or not all(map(math.isfinite, normal)):
            raise ValueError(f'polygon {i}: degree/material/normal invalid')
        if first + degree > len(vi) or first + degree > len(neighbors):
            raise ValueError(f'polygon {i}: index range')
        center = [0.0] * 3
        for v in vi[first:first + degree]:
            if v >= len(vertices):
                raise ValueError(f'polygon {i}: vertex ID')
            if not all(map(math.isfinite, vertices[v])):
                raise ValueError('nonfinite vertex')
            for axis in range(3):
                center[axis] = f32(center[axis] + vertices[v][axis])
        center = [f32(x / degree) for x in center]
        if not all(map(math.isfinite, center)):
            raise ValueError('nonfinite center')
        nodes.append((*center, material))
        rows.append((degree, material, region, first))
    adjacency, portals = [], []
    for i, (degree, material, region, first) in enumerate(rows):
        edges, mids = [], []
        for ordinal, dest in enumerate(neighbors[first:first + degree]):
            # Retain portal positions for subsequent native-model development.
            a = vertices[vi[first + ordinal]]
            b = vertices[vi[first + (ordinal + 1) % degree]]
            mids.append([f32((a[k] + b[k]) * 0.5) for k in range(3)])
            if dest == 0xffffffff:
                continue
            if dest >= count:
                raise ValueError(f'polygon {i}: neighbor ID {dest}')
            distance = f32(math.dist(nodes[i][:3], nodes[dest][:3]))
            edges.append((dest, distance))
        adjacency.append(edges)
        portals.append(mids)
    return dict(nodes=nodes, adjacency=adjacency, costs=costs, rows=rows,
                cost_bits=[v[0] for v in struct.iter_unpack('<I', costs_raw)], portals=portals)


def make_specs(requests):
    specs = []
    for r in reversed(requests):
        g = r.get('selected_geometry')
        if not g or not r.get('inputs_seen'):
            continue
        spec = (r['tree'], g['polygon_count'], g['polygon_array'], g['neighbor_array'], r['cost_object'])
        if spec not in specs:
            specs.append(spec)
    if not specs or len(specs) > 16:
        raise ValueError(f'expected 1..16 map/cost combinations, found {len(specs)}')
    return specs


def matches(r, graph, entry):
    g = r.get('selected_geometry')
    if not g or r.get('tree') != entry['tree'] or r.get('cost_object') != entry['cost_object']:
        return False
    if g['polygon_count'] != len(graph['nodes']):
        return False
    if any(g[k] != entry[k] for k in ('polygon_array', 'neighbor_array')):
        return False
    for label, pid in (('start', r['start_polygon']), ('goal', r['goal_polygon'])):
        if not 0 <= pid < len(graph['nodes']):
            return False
        degree, mat, region, first = graph['rows'][pid]
        event = r['ready_event']
        captured_row = event['w7' if label == 'start' else 'w9']
        row = degree | mat << 8 | region << 16
        if row != captured_row or first != g[label + '_neighbor_offset']:
            return False
        selected = g['selected_cost_bits'][0 if label == 'start' else 1]
        if selected != graph['cost_bits'][mat]:
            return False
    return True


def replay(capture, snapshot, out, limit=256):
    requests = read(capture / 'REQUESTS.json')
    releases = read(capture / 'RELEASES.json')
    # Cancellation routing is already associated by the input analyzer.
    cancelled = set()
    # Some analyzer versions attach epoch through before/check event.
    for x in releases:
        if x.get('route') == 'navigation_cancel':
            for value in x.values():
                if isinstance(value, dict) and 'epoch' in value:
                    cancelled.add(value['epoch'])
    report = []
    for idx, entry in enumerate(snapshot['maps']):
        graph = build_graph(out, entry)
        eligible = [r for r in requests if matches(r, graph, entry)]
        if not eligible:
            raise ValueError(f'map {idx}: no request matches current endpoint snapshots')
        canceled_jobs = [r for r in eligible if r['epoch'] in cancelled]
        stride = max(1, math.ceil(len(eligible) / limit))
        chosen = {r['epoch']: r for r in eligible[::stride][:limit]}
        for r in canceled_jobs:
            chosen[r['epoch']] = r
        selected = list(sorted(chosen.values(), key=lambda r: r['epoch']))
        save(out / f'map-{idx}-replay-requests.json', selected)
        jobs = [dict(request_id=r['epoch'], generation=r['epoch'],
                     start=r['start_polygon'], goal=r['goal_polygon'], xyz_bits=r['position_bits']) for r in selected]
        generation = idx + 1
        path = out / f'map-{idx}-worker.bin'
        worker.write_input(path, graph['nodes'], graph['adjacency'], graph['costs'], jobs, generation)
        save(out / f'map-{idx}-portals.json', graph['portals'])
        baseline, timings = None, {}
        for threads in (1, 2, 4):
            result = worker.run_input(path, threads)
            save(out / f'map-{idx}-worker-{threads}.json', result)
            if result['actual_threads'] != threads or result['graph_generation'] != generation:
                raise ValueError('worker threads/graph echo mismatch')
            if len(result['results']) != len(jobs):
                raise ValueError('worker result count mismatch')
            for actual, job in zip(result['results'], jobs):
                if any(actual[k] != job[k] for k in ('request_id', 'generation', 'xyz_bits')):
                    raise ValueError('worker request echo mismatch')
            if baseline is None:
                baseline = result['results']
            elif baseline != result['results']:
                raise ValueError('1/2/4 thread search mismatch')
            timings[str(threads)] = result['host_wall_ms']
        current = {j['request_id']: j['generation'] for j in jobs if j['request_id'] not in cancelled}
        publishable = worker.select_publishable(result, generation, current)
        if any(r['request_id'] in cancelled for r in publishable):
            raise ValueError('canceled shadow result escaped fence')
        if worker.select_publishable(result, generation + 1, current):
            raise ValueError('stale graph result escaped fence')
        superseded = {k: v + 1 for k, v in current.items()}
        if worker.select_publishable(result, generation, superseded):
            raise ValueError('superseded request escaped fence')
        latest_by_resource = {}
        for r in requests:
            if r.get('inputs_seen'):
                latest_by_resource[r['resource']] = r['epoch']
        observed_active = {r['epoch']: r['epoch'] for r in selected
            if latest_by_resource[r['resource']] == r['epoch'] and 'clear_event' not in r}
        active_results = worker.select_publishable(result, generation, observed_active)
        if any(r['request_id'] not in observed_active for r in active_results):
            raise ValueError('retired resource escaped observed ownership fence')
        report.append(dict(tree=entry['tree'], cost_object=entry['cost_object'],
            polygons=len(graph['nodes']), edges=sum(map(len, graph['adjacency'])),
            eligible_requests=len(eligible), replayed=len(jobs),
            selected_canceled=sum(j['request_id'] in cancelled for j in jobs),
            statuses=dict(Counter(r['status'] for r in baseline)), host_wall_ms=timings,
            cancellation_and_generation_fences=True, thread_results_identical=True,
            observed_reused_requests=sum(latest_by_resource[r['resource']] != r['epoch'] for r in selected),
            observed_active_at_capture_end=len(observed_active),
            nonzero_native_config_requests=sum(any(r.get('config_raw', [])) for r in selected),
            native_consume_observed=sum('consume_event' in r for r in selected)))
    summary = dict(scope='OWNED_GRAPH_MULTITHREADED_SHADOW', maps=report,
        capture=str(capture), no_live_path_commit=True,
        limitations=['Map snapshot is after capture, not request-time revision; endpoint agreement does not prove global immutability.',
          'Center graph h=0/destination material cost differs from native portal/slope/region/filter/tie behavior.',
          'Thread timings are post-capture host work, not FPS or removed game CPU cost.',
          'Cancellation/generation fences replay observation-local identities; no native lifetime pin or live commit.'])
    save(out / 'SUMMARY.json', summary)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=float, default=30)
    parser.add_argument('--delay', type=float, default=8)
    args = parser.parse_args()
    out = ROOT / 'temp/runs/ai-owned-astar-20261023' / str(time.time_ns())
    out.mkdir(parents=True)
    print(f'Results: {out}', flush=True)
    try:
        command = [sys.executable, '-X', 'utf8', '-B', str(CAPTURE), '--seconds', str(args.seconds), '--delay', str(args.delay)]
        if args.pid:
            command += ['--pid', str(args.pid)]
        capture = None
        with (out / 'capture.stdout.txt').open('w', encoding='utf-8') as log:
            process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8')
            for line in process.stdout:
                log.write(line)
                log.flush()
                if line.startswith('Results: '):
                    capture = Path(line[len('Results: '):].strip())
                else:
                    print(line, end='', flush=True)
            if process.wait():
                raise RuntimeError(f'input capture failed; see {out / "capture.stdout.txt"}')
        if capture is None:
            raise ValueError('missing capture directory')
        cap = read(capture / 'CAPTURE.json')
        if not cap['restored'] or not cap['freed'] or not read(capture / 'RESTORE_READBACK.json')['original_windows_match']:
            raise ValueError('capture restoration not confirmed')
        specs = make_specs(read(capture / 'REQUESTS.json'))
        specfile = out / 'snapshot-spec.bin'
        specfile.write_bytes(struct.pack('<8sI', b'BF2NAVS1', len(specs)) + b''.join(struct.pack('<5I', *s) for s in specs))
        allocation = read(capture / 'ALLOCATED.json')
        print('采集已完成；现在短暂停住游戏线程，复制完整地图和成本表，恢复后运行1/2/4线程影子搜索。', flush=True)
        result = subprocess.run([str(HERE / 'snapshot.exe'), '--snapshot', str(allocation['pid']),
            str(allocation['creation_ticks']), str(specfile), str(out)], capture_output=True, text=True)
        (out / 'snapshot.stdout.txt').write_text(result.stdout, encoding='utf-8')
        (out / 'snapshot.stderr.txt').write_text(result.stderr, encoding='utf-8')
        if result.returncode:
            if 'THREAD_RESTORE_UNCONFIRMED' in result.stderr:
                print('未确认游戏线程恢复；请退出 BF2。', flush=True)
            raise RuntimeError(f'map copy failed: {result.stderr.strip()}')
        snapshot = read(out / 'SNAPSHOT.json')
        if not snapshot.get('threads_resumed'):
            raise RuntimeError('map copy has not confirmed thread resume; exit BF2')
        summary = replay(capture, snapshot, out)
        print('完成：完整地图/成本已独立复制；1/2/4线程结果一致，取消及代际失效检查通过。', flush=True)
        for m in summary['maps']:
            print(f"地图 {m['polygons']} polygon，回放 {m['replayed']} 请求：{m['statuses']}。", flush=True)
        print('本轮未替换游戏寻路，影子耗时不代表FPS收益。', flush=True)
    except BaseException as exc:
        save(out / 'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        raise
    finally:
        print(f'Results: {out}', flush=True)


if __name__ == '__main__':
    main()
