"""Offline directed hop fields. Never replace a path or infer dynamic reachability."""
import argparse
from collections import Counter, OrderedDict, deque
import json
from pathlib import Path
import struct


def reverse_edges(graph):
    data = graph.read_bytes()
    magic, count, vertices, indices, neighbors, costs, jobs, generation = struct.unpack_from('<8s6IQ', data)
    offset = 40 + count*20 + vertices*12 + indices*4
    if (magic != b'PASTAR01' or not 0 < count <= 1_000_000 or not generation or jobs
            or offset + (neighbors+costs)*4 != len(data)):
        raise ValueError('invalid local graph')
    edges = [[] for _ in range(count)]
    for src in range(count):
        degree, first = struct.unpack_from('<B3xI', data, 40+src*20)
        if first+degree > neighbors:
            raise ValueError('invalid neighbor range')
        for dst in struct.unpack_from(f'<{degree}I', data, offset+first*4):
            if dst == 0xffffffff:
                continue
            if dst >= count:
                raise ValueError('invalid neighbor')
            edges[dst].append(src)
    return generation, edges


def distances(edges, goal, radius):
    queue = deque([goal])
    hops = {goal: 0}
    while queue:
        node = queue.popleft()
        if hops[node] == radius:
            continue
        for parent in edges[node]:
            if parent not in hops:
                hops[parent] = hops[node]+1
                queue.append(parent)
    return hops


def study(edges, rows, radius):
    # One graph per call. Ignore dynamic restrictions to get an optimistic
    # lower bound on hop count only, never on weighted traversal cost.
    fields = OrderedDict()
    last = {}
    totals = Counter()
    for row in sorted(rows, key=lambda r: r['submitted']['host_ns']):
        if row['alternate_goals']:
            continue
        start, goal = row['start'], row['goal']
        if not (0 <= start < len(edges) and 0 <= goal < len(edges)):
            raise ValueError('request outside graph')
        totals['requests'] += 1
        now = row['submitted']['host_ns']
        previous = last.get(goal)
        last[goal] = now
        if previous is None or now-previous > 1_000_000_000:
            fields.pop(goal, None)
            continue
        if goal not in fields:
            if len(fields) == 8:
                fields.popitem(last=False)
            hops = distances(edges, goal, radius)
            totals['builds'] += 1
            totals['visited'] += len(hops)
            fields[goal] = (row['batch_id'], hops)
            continue
        batch, hops = fields[goal]
        if batch == row['batch_id']:
            continue
        fields.move_to_end(goal)
        totals['reuse'] += 1
        if start not in hops:
            continue
        totals['hits'] += 1
        reply = row['reply']
        if reply['status'] == 'found':
            path = reply['polygon_path']
            if not path or path[0] != start or path[-1] != goal or len(path)-1 < hops[start]:
                raise ValueError('saved path contradicts hop bound')
            totals['found'] += 1
            totals['hit_expansions'] += reply['expansions']
    return totals


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session', type=Path, nargs='+', help='session directories containing local/before')
    args = parser.parse_args()
    totals = {radius: Counter() for radius in (8, 16, 32, 64)}
    for session in args.session:
        folder = session / 'local'
        rows = {}
        for name in ('LOCAL_REQUESTS.jsonl', 'STREAM_REQUESTS.json'):
            source = folder / name
            if source.is_file():
                text = source.read_text(encoding='utf-8-sig')
                records = json.loads(text) if name.endswith('.json') else map(json.loads, text.splitlines())
                rows.update((r['request_id'], r) for r in records)
        graphs = set()
        for path in sorted((folder/'before').glob('*.bin')):
            with path.open('rb') as stream:
                if stream.read(8) != b'PASTAR01':
                    continue
            generation, edges = reverse_edges(path)
            if generation in graphs:
                raise ValueError('ambiguous local graph generation')
            graphs.add(generation)
            selected = [r for r in rows.values() if r.get('map_generation') == generation and
                        r.get('submitted') and r.get('received') and 'expansions' in (r.get('reply') or {})]
            for radius in totals:
                totals[radius].update(study(edges, selected, radius))
    if not totals[8]['requests']:
        parser.error('no usable local requests')
    print(json.dumps(totals, indent=2))


if __name__ == '__main__':
    main()
