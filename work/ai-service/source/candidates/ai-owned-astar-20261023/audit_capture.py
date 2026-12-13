"""Audit an existing owned-shadow run without accessing BF2."""
import argparse
from collections import Counter
import importlib.util
import math
from pathlib import Path
import struct
import tempfile
import run


def audit(out):
    summary = run.read(out / 'SUMMARY.json')
    capture = Path(summary['capture'])
    cap = run.read(capture / 'CAPTURE.json')
    analysis = run.read(capture / 'ANALYSIS.json')
    assert cap['restored'] and cap['freed'] and not cap['error'] and not cap['cleanup_error']
    assert run.read(capture / 'RESTORE_READBACK.json')['original_windows_match']
    assert not analysis['errors'] and not analysis['fxsave_unavailable'] and not analysis['pending_at_end']
    snapshot = run.read(out / 'SNAPSHOT.json')
    assert snapshot['threads_resumed']
    assert cap['pid'] == snapshot['pid'] and cap['creation_ticks'] == snapshot['creation_ticks']
    spec = importlib.util.spec_from_file_location('audited_input_payload', run.CAPTURE.parent / 'payload.py')
    payload = importlib.util.module_from_spec(spec); spec.loader.exec_module(payload)
    metadata = run.read(capture / 'EXPECTATION.json')
    allocation = run.read(capture / 'ALLOCATED.json')
    assert (capture / 'payload.bin').read_bytes() == payload.build(allocation['allocation_base'], metadata['identity']['aidll_base'])
    events = run.read(capture / 'EVENTS.json')
    raw = (capture / 'events.bin').read_bytes()
    assert len(raw) == len(events) * 128
    first = struct.unpack_from('<I', raw)[0]
    for i, row in enumerate(struct.iter_unpack('<32I', raw)):
        e = events[i]
        assert row[0] == first + i*2 and row[16] == first+i*2+1
        assert row[1] == e['kind'] and row[7] == payload.SITES[e['kind']]['rva']
        assert all(row[j] == row[j+16] for j in (1,2,3,4,5,7))
        assert row[2] + (row[3]<<32) == e['tsc'] and row[4] == e['tid'] and row[22] == e['aux']
        assert list(row[8:16] + row[24:32]) == [e[f'w{k}'] for k in range(16)]
    requests = run.read(capture / 'REQUESTS.json')
    releases = run.read(capture / 'RELEASES.json')
    canceled = {r['before']['epoch'] for r in releases if r['route'] == 'navigation_cancel'}
    specs = run.make_specs(requests)
    assert (out / 'snapshot-spec.bin').read_bytes() == struct.pack('<8sI', b'BF2NAVS1', len(specs)) + b''.join(struct.pack('<5I', *s) for s in specs)
    details = []
    for idx, entry in enumerate(snapshot['maps']):
        expected = specs[entry['spec_index']]
        assert (entry['tree'], entry['counts']['polygons'], entry['polygon_array'], entry['neighbor_array'], entry['cost_object']) == expected
        graph = run.build_graph(out, entry)
        selected = run.read(out / f'map-{idx}-replay-requests.json')
        assert all(run.matches(r, graph, entry) for r in selected)
        originals = {r['epoch']: r for r in requests}
        assert all(originals[r['epoch']] == r for r in selected)
        jobs = [dict(request_id=r['epoch'], generation=r['epoch'], start=r['start_polygon'], goal=r['goal_polygon'], xyz_bits=r['position_bits']) for r in selected]
        with tempfile.TemporaryDirectory() as temp:
            reconstructed = Path(temp) / 'worker.bin'
            run.worker.write_input(reconstructed, graph['nodes'], graph['adjacency'], graph['costs'], jobs, idx+1)
            assert reconstructed.read_bytes() == (out / f'map-{idx}-worker.bin').read_bytes()
        baseline = run.read(out / f'map-{idx}-worker-1.json')
        for threads in (2,4):
            other = run.read(out / f'map-{idx}-worker-{threads}.json')
            assert other['actual_threads'] == threads and baseline['results'] == other['results']
        assert len(baseline['results']) == len(jobs)
        blocked, transitions = [], Counter()
        for r, job, result in zip(selected, jobs, baseline['results']):
            assert all(result[k] == job[k] for k in ('request_id','generation','xyz_bits'))
            start_cost = graph['costs'][graph['nodes'][job['start']][3]]
            goal_cost = graph['costs'][graph['nodes'][job['goal']][3]]
            transitions[(result['status'], 'native_consume' if 'consume_event' in r else 'no_native_consume')] += 1
            if result['status'] == 'found':
                path = result['path']
                assert path[0] == job['start'] and path[-1] == job['goal']
                assert len(path) == len(set(path))
                total = 0.0
                for a,b in zip(path,path[1:]):
                    weights = [weight for dest,weight in graph['adjacency'][a] if dest == b]
                    assert weights and all(x == weights[0] for x in weights)
                    cost = graph['costs'][graph['nodes'][b][3]]
                    assert cost >= 0
                    total += weights[0] * cost
                assert math.isclose(total,result['cost'],rel_tol=1e-12,abs_tol=1e-9)
            elif result['status'] == 'blocked':
                assert start_cost < 0 or goal_cost < 0
                blocked.append(dict(epoch=r['epoch'], start_cost=start_cost, goal_cost=goal_cost,
                    native_consume='consume_event' in r, canceled=r['epoch'] in canceled))
        active = {j['request_id']:j['generation'] for j in jobs if j['request_id'] not in canceled}
        assert not any(r['request_id'] in canceled for r in run.worker.select_publishable(baseline,idx+1,active))
        details.append(dict(checked_paths=sum(r['status']=='found' for r in baseline['results']),
            blocked=blocked, outcome_cross_tab={f'{a}/{b}':n for (a,b),n in transitions.items()},
            canceled_selected=sum(j['request_id'] in canceled for j in jobs)))
    review = dict(passed=True, capture_seconds=cap['elapsed_seconds'], events_checked=len(events),
        restored_freed_readback=True, payload_reconstruction=True, raw_fields_and_worker_input_match=True,
        complete_array_copy_bytes=snapshot['owned_bytes'], freeze_ms=snapshot['freeze_ms'], maps=details,
        limitation='Path validity is for shadow center graph; no native full path oracle or gameplay/FPS acceptance.')
    run.save(out / 'CAPTURE_REVIEW.json', review)
    return review


if __name__ == '__main__':
    p = argparse.ArgumentParser(); p.add_argument('folder',type=Path)
    print(audit(p.parse_args().folder))
