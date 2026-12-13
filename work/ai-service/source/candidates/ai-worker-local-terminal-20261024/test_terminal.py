"""Directed current-snapshot negative-goal checks; no game access."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import time

import qualification
import service

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = HERE / 'fixture-results' / str(time.time_ns())
EXE = HERE / 'local_worker.exe'


def write_graph(path, goal_material=0, negative_bits=0xBF800000):
    raw = bytearray(struct.pack('<8s6IQ', b'PASTAR01', 3, 3, 3, 3, 2, 0, 7))
    for k in range(3):
        raw += struct.pack('<BBHI3f', 1, goal_material if k == 2 else 1, 0, k, 0, 1, 0)
    for x in range(3):
        raw += struct.pack('<3f', x, 0, 0)
    raw += struct.pack('<3I', 0, 1, 2)
    raw += struct.pack('<3I', 1, 2, 0xFFFFFFFF)
    raw += struct.pack('<II', negative_bits, 0x3F800000)
    path.write_bytes(raw)


def job(index, **overrides):
    value = dict(request_id=index, generation=index + 100, start=0, goal=2,
                 xyz_bits=list(struct.unpack('<6I', struct.pack('<6f', 0, 0, 0, 2, 0, 0))),
                 config2c=0, config30=0, flag34=0, slope_mode=1,
                 alternate_goals=[], allowed_regions=[])
    value.update(overrides)
    return value


def wait(worker):
    until = time.monotonic() + 10
    while time.monotonic() < until:
        answer = worker.drain()
        if answer:
            assert len(answer) == 1
            return answer[0]['result']['results']
        time.sleep(.001)
    raise TimeoutError('owned local worker did not finish')


def certificate(answer, goal, material=0, bits=0xBF800000):
    assert answer['status'] == answer['terminal_reason'] == 'negative_goal'
    assert answer['terminal_polygon'] == goal
    assert answer['goal_material'] == material and answer['goal_cost_bits'] == bits
    assert answer['expansions'] == answer['updates'] == answer['reopens'] == 0
    assert answer['polygon_path'] == answer['portal_steps'] == []
    assert answer['cost'] == struct.unpack('<f', struct.pack('<I', bits))[0]


def directed():
    graph = OUT / 'negative.bin'
    write_graph(graph)
    original = graph.read_bytes()
    worker = service.Service(EXE, graph, 4, 7, service.Clock())
    try:
        cases = [
            ('negative_goal', job(1), 'negative_goal'),
            ('same_polygon_precedes_negative', job(2, start=2), 'found'),
            ('invalid_start_precedes_negative', job(3, start=3), 'invalid_id'),
            ('invalid_goal', job(4, goal=3), 'invalid_id'),
            ('invalid_xyz_precedes_negative', job(5, xyz_bits=[0x7FC00000, 0, 0, 0, 0, 0]), 'invalid_xyz'),
            ('invalid_slope_precedes_negative', job(6, slope_mode=2), 'unsupported_slope_mode'),
            ('alternate_goal_retains_success', job(7, config2c=1, alternate_goals=[1]), 'found'),
            ('nonzero_empty_alternate_config_stays_blocked', job(8, config2c=1), 'blocked'),
            ('nonzero_region_config_stays_blocked', job(9, config30=1, allowed_regions=[0]), 'blocked'),
            ('invalid_owned_config_precedes_negative', job(10, alternate_goals=[1]), 'invalid_owned_config'),
        ]
        results = {}
        for index, (name, value, expected) in enumerate(cases, 1):
            assert worker.submit(index, [value])
            answer = wait(worker)[0]
            assert answer['status'] == expected, (name, answer)
            if expected == 'negative_goal':
                certificate(answer, 2)
            else:
                assert 'goal_cost_bits' not in answer
            results[name] = dict(status=answer['status'], terminal_reason=answer['terminal_reason'], expansions=answer['expansions'])
        jobs = [job(100 + i, start=2 if i % 2 else 0) for i in range(60)]
        assert worker.submit(20, jobs)
        jobs[0]['goal'] = 0
        replies = wait(worker)
        for i, answer in enumerate(replies):
            assert answer['request_id'] == 100 + i and answer['goal'] == 2
            if i % 2:
                assert answer['status'] == 'found' and answer['polygon_path'] == [2]
            else:
                certificate(answer, 2)
        worker.finish()
        assert graph.read_bytes() == original
        return dict(passed=True, cases=results, independent_jobs=60, threads=4, copied_submit_input=True,
                    graph_unchanged=True, quit_acknowledged=worker.acknowledged, worker_exit=worker.process.returncode)
    finally:
        if not worker.closed:
            worker.abort()


def graph_boundaries():
    outcomes = {}
    for name, material, bits in [('material_0_to_1_reopens', 1, 0xBF800000),
                                 ('negative_zero_is_not_blocked', 0, 0x80000000),
                                 ('positive_zero_is_not_blocked', 0, 0)]:
        path = OUT / f'{name}.bin'
        write_graph(path, material, bits)
        worker = service.Service(EXE, path, 1, 7, service.Clock())
        try:
            assert worker.submit(1, [job(1)])
            answer = wait(worker)[0]
            assert answer['status'] == 'found' and 'goal_cost_bits' not in answer
            worker.finish()
            outcomes[name] = dict(status=answer['status'], path=answer['polygon_path'], worker_exit=worker.process.returncode)
        finally:
            if not worker.closed:
                worker.abort()
    for name, bits in [('nan_cost_rejected', 0x7FC00000), ('negative_inf_cost_rejected', 0xFF800000), ('positive_inf_cost_rejected', 0x7F800000)]:
        path = OUT / f'{name}.bin'
        write_graph(path, 0, bits)
        result = subprocess.run([str(EXE), '--serve-binary', str(path), '1'], input=b'', capture_output=True,
                                creationflags=subprocess.CREATE_NO_WINDOW, timeout=5)
        assert result.returncode == 1 and not result.stdout and b'nonfinite cost' in result.stderr
        outcomes[name] = dict(worker_exit=result.returncode, message=result.stderr.decode().strip())
    return dict(passed=True, cases=outcomes,
                limitation='Material 0 to 1 is an owned-graph replay. The owner must reject a stale negative certificate against current live input.')


def real_capture():
    base = ROOT / 'temp/runs/ai-joint-terminal-20261024/1792787124641069900/round-1/local'
    requests = json.loads((base / 'STREAM_REQUESTS.json').read_text(encoding='utf-8'))
    negative = next(value for value in requests if value['request_id'] == 25927)
    replies = json.loads((base / 'STREAM_REPLIES.json').read_text(encoding='utf-8'))
    found_ids = [row['request_id'] for row in replies if row['result']['status'] == 'found'][:3]
    jobs = [negative] + [next(value for value in requests if value['request_id'] == rid) for rid in found_ids]
    path = base / 'before/map-0-persistent.bin'
    graph = path.read_bytes()
    generation = struct.unpack_from('<Q', graph, 32)[0]
    worker = service.Service(EXE, path, 2, generation, service.Clock())
    try:
        assert worker.submit(1, jobs)
        new = wait(worker)
        certificate(new[0], negative['goal'])
        worker.finish()
    finally:
        if not worker.closed:
            worker.abort()
    old = service.legacy.Service(HERE.parent / 'ai-worker-transport-20261024/local_worker.exe', path, 2, generation, service.Clock())
    try:
        assert old.submit(1, jobs)
        prior = wait(old)
        assert prior[0]['status'] == 'blocked'
        for before, after in zip(prior[1:], new[1:]):
            for name in ('status', 'terminal_reason', 'terminal_polygon', 'cost', 'expansions', 'updates', 'reopens', 'path_hash', 'polygon_path', 'portal_steps'):
                assert before[name] == after[name], (name, before, after)
        old.finish()
    finally:
        if not old.closed:
            old.abort()
    reopened_path = OUT / 'real-goal-material-1.bin'
    reopened_graph = bytearray(graph)
    reopened_graph[41 + 20 * negative['goal']] = 1
    reopened_path.write_bytes(reopened_graph)
    reopened_worker = service.Service(EXE, reopened_path, 2, generation, service.Clock())
    try:
        assert reopened_worker.submit(1, [negative])
        reopened = wait(reopened_worker)[0]
        assert reopened['status'] != 'negative_goal' and 'goal_cost_bits' not in reopened
        reopened_worker.finish()
    finally:
        if not reopened_worker.closed:
            reopened_worker.abort()
    assert hashlib.sha256(path.read_bytes()).digest() == hashlib.sha256(graph).digest()
    return dict(passed=True, source=str(base), request_id=25927, prior_status=prior[0]['status'],
                status=new[0]['status'], goal_material=new[0]['goal_material'], goal_cost_bits=new[0]['goal_cost_bits'],
                expansions=new[0]['expansions'], success_replay_unchanged=found_ids, graph_unchanged=True,
                goal_material_1_status=reopened['status'], goal_material_1_expansions=reopened['expansions'],
                goal_material_1_path=reopened['polygon_path'])


if __name__ == '__main__':
    OUT.mkdir(parents=True)
    raw = EXE.read_bytes()
    pe = struct.unpack_from('<I', raw, 0x3C)[0]
    assert struct.unpack_from('<H', raw, pe + 4)[0] == 0x14C
    assert struct.unpack_from('<H', raw, pe + 24)[0] == 0x10B
    assert struct.unpack_from('<H', raw, pe + 22)[0] & 0x20
    report = dict(passed=True, identity=qualification.identity(), binary=dict(machine='i386', optional_header='PE32', large_address_aware=True),
                  directed=directed(), graph_boundaries=graph_boundaries(), real_capture=real_capture())
    receipt = OUT / 'RESULT.json'
    receipt.write_text(json.dumps(report, indent=2), encoding='utf-8')
    (HERE / 'VALIDATION_CURRENT.json').write_text(json.dumps(dict(identity=report['identity'], receipt=str(receipt.relative_to(HERE))), indent=2), encoding='utf-8')
    print(receipt)
