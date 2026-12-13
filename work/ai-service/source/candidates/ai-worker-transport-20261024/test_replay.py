"""Replay saved game requests and native binary transport boundaries, offline."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import service
import qualification

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = ROOT/'temp/runs/ai-joint-address-20261023/1792771969098851500'


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def canon(row):
    return {k: v for k, v in row.items() if k not in ('finished_tsc', 'finished_aux')}


def receive(worker, count):
    output = []
    until = time.monotonic() + 20
    while len(output) < count and time.monotonic() < until:
        output.extend(worker.drain())
        if len(output) < count:
            time.sleep(.001)
    assert len(output) == count, (len(output), count)
    return output


def replay(lane, round_number):
    folder = SOURCE/f'round-{round_number}'/lane
    requests = read(folder/('STREAM_REQUESTS.json' if lane == 'local' else 'formal/REQUESTS.json'))
    selected = [r for r in requests if 'reply' in r]
    graph = folder/'before'/('map-0-persistent.bin' if lane == 'local' else 'cluster-0.bin')
    generation = struct.unpack_from('<Q', graph.read_bytes(), 32 if lane == 'local' else 24)[0]
    worker = service.Service(HERE/f'{lane}_worker.exe', graph, 2, generation, service.Clock())
    batches = [selected[i:i+16] for i in range(0, len(selected), 16)]
    all_outputs = []
    try:
        for index, batch in enumerate(batches, 1):
            assert worker.submit(index, batch)
            # Prevent a synthetic burst from hitting the intentional queue bound.
            if index % 16 == 0:
                all_outputs.extend(receive(worker, 16))
        remaining = len(batches) % 16
        if remaining:
            all_outputs.extend(receive(worker, remaining))
        worker.finish()
        results = [r for e in all_outputs for r in e['result']['results']]
        assert len(results) == len(selected)
        for request, row in zip(selected, results):
            assert canon(row) == canon(request['reply']), (lane, round_number, request['request_id'])
        metrics = worker.metrics()
        assert metrics['quit_acknowledged'] and not metrics['pending_batches'] and metrics['sent_batches'] == metrics['completed_batches']
        # Equivalent old response size, including actual legacy separators.
        json_bytes = sum(len(json.dumps(e['result'], separators=(',', ':')).encode()) + 1 for e in all_outputs)
        return dict(lane=lane, round=round_number, requests=len(selected), graph=str(graph), metrics=metrics,
                    equivalent_json_response_bytes=json_bytes,
                    binary_response_fraction=metrics['response_bytes']/json_bytes)
    finally:
        if not worker.closed:
            worker.abort()


def malformed(out):
    graph = SOURCE/'round-1/local/before/map-0-persistent.bin'
    executable = HERE/'local_worker.exe'
    cases = {}
    for name, data in [('invalid_command', struct.pack('<I', 4)+b'WRNG'),
                       ('partial_header', b'\x01\x00'),
                       ('missing_quit', b''),
                       ('huge_frame', struct.pack('<I', service.MAX_FRAME+1)),
                       ('truncated_body', struct.pack('<I', 24)+b'JOB2')]:
        process = subprocess.run([str(executable), '--serve-binary', str(graph), '1'], input=data,
                                 capture_output=True, timeout=10)
        assert process.returncode != 0 and process.stderr, name
        cases[name] = dict(returncode=process.returncode, error=process.stderr.decode().strip())
    # Service constructor cannot accept a graph-generation mismatch as READY.
    try:
        service.Service(executable, graph, 1, 987654321, service.Clock())
    except RuntimeError as exc:
        cases['ready_generation_mismatch'] = str(exc)
    else:
        raise AssertionError('READY mismatch accepted')
    # A worker killed after READY must produce an explicit service failure.
    generation = struct.unpack_from('<Q', graph.read_bytes(), 32)[0]
    worker = service.Service(executable, graph, 1, generation, service.Clock())
    worker.process.terminate(); worker.process.wait(timeout=3)
    try:
        until = time.monotonic()+3
        while time.monotonic() < until:
            try:
                worker.drain()
            except RuntimeError as exc:
                cases['worker_exit_detected'] = str(exc)
                break
            time.sleep(.001)
        else:
            raise AssertionError('worker loss was hidden')
    finally:
        worker.abort()
    # Decoder rejects malformed identity and length before any caller can publish.
    for raw in (b'RES1', struct.pack('<4sIQQIdQII', b'RES1', 1, 999, generation, 1, 0., 0, 0, 0)):
        try:
            service.decode_result(raw, {}, 1, 1, generation)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid response accepted')
    cases['malformed_responses_rejected'] = 2
    return cases


def cluster_long(out):
    # 512-node replies exercise the new cluster capacity without live arrays.
    n = 512
    clusters, portals, weights = [], [], [0.]
    for c in range(n):
        degree = int(c > 0)+int(c < n-1)
        clusters.append((0, 0, len(portals), degree, len(weights), 1, 0))
        if degree == 2:
            weights.append(1.)
        if c > 0:
            portals.append((float(c)-.5, 0., 0., c-1, 0, c-1))
        if c < n-1:
            portals.append((float(c)+.5, 0., 0., c+1, 0, c))
    data = bytearray(struct.pack('<8s4IQ', b'CASTAR01', n, len(portals), len(weights), 0, 55))
    for c in clusters:
        data += struct.pack('<IIHHHBB', *c)
    for p in portals:
        data += struct.pack('<fffHHI', *p)
    data += struct.pack(f'<{len(weights)}f', *weights)
    graph = out/'cluster512.bin'; graph.write_bytes(data)
    f = lambda x: struct.unpack('<I', struct.pack('<f', x))[0]
    job = dict(request_id=0xfffffff123456789, generation=2**48+1, start=0, goal=n-1,
               xyz_bits=[f(x) for x in (0., 0., 0., float(n-1), 0., 0.)], selector=0,
               max_iterations=0, max_depth=0xffffffff)
    worker = service.Service(HERE/'cluster_worker.exe', graph, 4, 55, service.Clock())
    try:
        assert worker.submit(1, [job])
        row = receive(worker, 1)[0]['result']['results'][0]
        assert row['status'] == 'found' and row['cluster_path'] == list(range(n))
        assert len(row['nodes']) == len(row['incoming_portals']) == n
        worker.finish()
        return dict(nodes=n, expansions=row['expansions'], metrics=worker.metrics())
    finally:
        if not worker.closed:
            worker.abort()


def finish_pending():
    # Graceful QUIT follows queued work, acknowledges it, and leaves replies
    # available through the old drain API even after every pipe was closed.
    records = []
    for lane in ('local', 'cluster'):
        folder = SOURCE/'round-1'/lane
        requests = read(folder/('STREAM_REQUESTS.json' if lane == 'local' else 'formal/REQUESTS.json'))
        jobs = [r for r in requests if 'reply' in r][:8]
        graph = folder/'before'/('map-0-persistent.bin' if lane == 'local' else 'cluster-0.bin')
        generation = struct.unpack_from('<Q', graph.read_bytes(), 32 if lane == 'local' else 24)[0]
        worker = service.Service(HERE/f'{lane}_worker.exe', graph, 2, generation, service.Clock())
        try:
            assert worker.submit(1, [])
            for batch, job in enumerate(jobs, 2):
                assert worker.submit(batch, [job])
            worker.finish()
            output = worker.drain()
            assert len(output) == len(jobs)+1 and output[0]['result']['results'] == []
            assert [canon(e['result']['results'][0]) for e in output[1:]] == [canon(r['reply']) for r in jobs]
            try:
                worker.submit(100, [])
            except RuntimeError:
                pass
            else:
                raise AssertionError('submit after finish accepted')
            assert not any(t.is_alive() for t in (worker.reader, worker.writer, worker.stderr_thread))
            assert all(p.closed for p in (worker.process.stdin, worker.process.stdout, worker.process.stderr))
            records.append(dict(lane=lane, batches=len(output), metrics=worker.metrics(), all_threads_joined=True, all_pipes_closed=True))
        finally:
            if not worker.closed:
                worker.abort()
    return records


def main():
    out = HERE/'fixture-results'/str(time.time_ns()); out.mkdir(parents=True)
    execution_identity = qualification.identity()
    result = dict(source=str(SOURCE), evidence='offline native worker replay; no game access',
                  replay=[replay(lane, r) for r in range(1, 4) for lane in ('local', 'cluster')],
                  boundaries=malformed(out), cluster512=cluster_long(out), finish_pending=finish_pending(), passed=True)
    assert execution_identity == qualification.identity(), 'execution files changed during qualification'
    result['identity'] = execution_identity
    (out/'RESULT.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(identity=execution_identity, receipt=str(out/'RESULT.json')), indent=2), encoding='utf-8')
    assert qualification.require_validation()['passed']
    print(out/'RESULT.json')
    print(json.dumps(dict(requests=sum(r['requests'] for r in result['replay']),
                         response_fraction={lane:sum(r['metrics']['response_bytes'] for r in result['replay'] if r['lane']==lane)/sum(r['equivalent_json_response_bytes'] for r in result['replay'] if r['lane']==lane) for lane in ('local','cluster')}, passed=True), indent=2))


if __name__ == '__main__':
    main()
