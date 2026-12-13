"""Directed disabled-goal certificate checks, without game access."""
import hashlib
import json
from pathlib import Path
import struct
import time

import qualification
import service

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
EXE = HERE / 'cluster_worker.exe'
OUT = HERE / 'fixture-results' / str(time.time_ns())


def write_graph(path):
    raw = bytearray(struct.pack('<8s4IQ', b'CASTAR01', 3, 4, 1, 0, 7))
    # The shared graph's flags are deliberately disabled, independently of jobs.
    for first, degree in ((0, 1), (1, 2), (3, 1)):
        raw += struct.pack('<IIHHHBB', 0xCDCDCDCD, 0xCCCCCCCC, first, degree, 0, 0, 0xCD)
    for x, dst, poly in ((0, 1, 10), (0, 0, 10), (10, 2, 20), (10, 1, 20)):
        raw += struct.pack('<3fHHI', x, 0, 0, dst, 0xCDCD, poly)
    raw += struct.pack('<f', 10)
    path.write_bytes(raw)


def job(index, middle=1, goal_enabled=1, **overrides):
    value = dict(request_id=index, generation=index + 100, start=0, goal=2,
                 xyz_bits=list(struct.unpack('<6I', struct.pack('<6f', 0, 0, 0, 10, 0, 0))),
                 selector=0, max_iterations=0, max_depth=0xFFFFFFFF,
                 input_revision=index, enabled_overlay=[1, middle, goal_enabled])
    value.update(overrides)
    return value


def wait(worker):
    until = time.monotonic() + 8
    while time.monotonic() < until:
        answer = worker.drain()
        if answer:
            assert len(answer) == 1
            return answer[0]['result']['results']
        time.sleep(.001)
    raise TimeoutError('worker did not complete owned test')


def require_certificate(answer, goal):
    assert answer['status'] == 'disabled_goal'
    assert answer['expansions'] == answer['counter'] == answer['updates'] == answer['reopens'] == 0
    assert answer['cluster_path'] == answer['incoming_portals'] == answer['nodes'] == []
    assert answer['read_indices'] == dict(clusters=[], portals=[], weights=[], enabled=[goal])


def directed():
    graph = OUT / 'fixture.bin'
    write_graph(graph)
    initial_bytes = graph.read_bytes()
    worker = service.Service(EXE, graph, 4, 7, service.Clock())
    try:
        cases = [
            ('disabled_goal', job(1, goal_enabled=0), 'disabled_goal'),
            ('enabled_goal', job(2), 'found'),
            ('disconnected_other_reason', job(3, middle=0), 'disconnected'),
            ('start_equals_disabled_goal', job(4, goal_enabled=0, start=2), 'found'),
            ('invalid_id_before_disabled_goal', job(5, goal_enabled=0, start=3), 'invalid_id'),
            ('invalid_goal_id', job(6, goal=3), 'invalid_id'),
            ('invalid_xyz_before_disabled_goal', job(7, goal_enabled=0, xyz_bits=[0x7FC00000, 0, 0, 0, 0, 0]), 'invalid_xyz'),
            ('iteration_limit_remains_distinct', job(8, max_iterations=1), 'iteration_limit'),
            ('depth_limit_remains_distinct', job(9, max_depth=0), 'depth_limit'),
            ('disabled_start_enabled_goal', job(10, enabled_overlay=[0, 1, 1]), 'found'),
        ]
        results = {}
        for batch, (name, value, expected) in enumerate(cases, 1):
            assert worker.submit(batch, [value])
            answer = wait(worker)[0]
            assert answer['status'] == expected, (name, answer)
            assert answer['input_revision'] == value['input_revision']
            if expected == 'disabled_goal':
                require_certificate(answer, value['goal'])
            if name == 'start_equals_disabled_goal':
                assert answer['cluster_path'] == [2] and answer['expansions'] == 0
                assert answer['read_indices'] == dict(clusters=[], portals=[], weights=[], enabled=[])
            results[name] = dict(status=answer['status'], expansions=answer['expansions'], reads=answer['read_indices'])
        jobs = [job(100 + i, middle=0 if i % 3 == 1 else 1, goal_enabled=0 if i % 3 == 2 else 1) for i in range(60)]
        assert worker.submit(20, jobs)
        jobs[0]['input_revision'] = 99999
        jobs[0]['enabled_overlay'][2] = 0
        replies = wait(worker)
        assert len(replies) == 60
        for i, answer in enumerate(replies):
            assert answer['request_id'] == answer['input_revision'] == 100 + i
            assert answer['status'] == ('found', 'disconnected', 'disabled_goal')[i % 3]
            if i % 3 == 2:
                require_certificate(answer, 2)
        worker.finish()
        assert graph.read_bytes() == initial_bytes
        return dict(passed=True, cases=results, independent_jobs=60, threads=4,
                    graph_unchanged=True, copied_submit_input=True, worker_exit=worker.process.returncode)
    finally:
        if not worker.closed:
            worker.abort()


def real_capture():
    base = ROOT / 'temp/runs/ai-joint-refresh-20261024/1792785946287161900/round-1/cluster'
    requests = json.loads((base / 'formal/REQUESTS.json').read_text(encoding='utf-8'))
    request = next(value for value in requests if value['request_id'] == 813)
    graph = base / 'before/cluster-0.bin'
    initial_sha = hashlib.sha256(graph.read_bytes()).hexdigest()
    generation = struct.unpack_from('<Q', graph.read_bytes(), 24)[0]
    worker = service.Service(EXE, graph, 2, generation, service.Clock())
    try:
        assert worker.submit(1, [request])
        disabled = wait(worker)[0]
        require_certificate(disabled, 1051)
        enabled = dict(request, input_revision=2, enabled_overlay=list(request['enabled_overlay']))
        enabled['enabled_overlay'][1051] = 1
        assert worker.submit(2, [enabled])
        found = wait(worker)[0]
        assert found['status'] == 'found' and found['expansions'] == 23
        assert found['cluster_path'] == [1112, 1117, 1115, 1116, 1113, 1015, 1017, 1018, 1040, 1043, 1044, 1051]
        worker.finish()
        assert hashlib.sha256(graph.read_bytes()).hexdigest() == initial_sha
        return dict(passed=True, source=str(base), request_id=813,
                    captured_status=disabled['status'], captured_expansions=disabled['expansions'],
                    captured_reads=disabled['read_indices'], goal_only_enabled_status=found['status'],
                    goal_only_enabled_expansions=found['expansions'], goal_only_enabled_path=found['cluster_path'],
                    graph_unchanged=True, worker_exit=worker.process.returncode)
    finally:
        if not worker.closed:
            worker.abort()


def binary_identity():
    raw = EXE.read_bytes()
    pe = struct.unpack_from('<I', raw, 0x3C)[0]
    machine, characteristics = struct.unpack_from('<H', raw, pe + 4)[0], struct.unpack_from('<H', raw, pe + 22)[0]
    optional_magic = struct.unpack_from('<H', raw, pe + 24)[0]
    assert machine == 0x14C and optional_magic == 0x10B and characteristics & 0x20
    return dict(machine='i386', optional_header='PE32', large_address_aware=True)


if __name__ == '__main__':
    OUT.mkdir(parents=True)
    report = dict(passed=True, identity=qualification.identity(), binary=binary_identity(),
                  directed=directed(), real_capture=real_capture())
    result = OUT / 'RESULT.json'
    result.write_text(json.dumps(report, indent=2), encoding='utf-8')
    (HERE / 'VALIDATION_CURRENT.json').write_text(json.dumps(dict(identity=report['identity'], receipt=str(result.relative_to(HERE))), indent=2), encoding='utf-8')
    print(result)
