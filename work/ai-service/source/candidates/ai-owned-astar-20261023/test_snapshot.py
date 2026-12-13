"""Exercise only snapshot.exe's synthetic child, never BF2."""
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time

HERE = Path(__file__).resolve().parent


def main():
    out = HERE / 'snapshot-fixture-results' / str(time.time_ns())
    out.mkdir(parents=True)
    process = subprocess.Popen([str(HERE / 'snapshot.exe'), '--fixture'],
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, text=True, encoding='utf-8')
    lines = queue.Queue()

    def pump():
        for line in process.stdout:
            lines.put(line)

    threading.Thread(target=pump, daemon=True).start()

    def receive():
        try:
            return json.loads(lines.get(timeout=5))
        except queue.Empty as exc:
            raise AssertionError('fixture stopped responding, possible suspended thread') from exc

    def command(value):
        process.stdin.write(value + '\n')
        process.stdin.flush()
        return receive()

    cases = []
    try:
        metadata = receive()
        (out / 'FIXTURE.json').write_text(json.dumps(metadata, indent=2), encoding='utf-8')
        base = [metadata[k] for k in ('tree', 'expectedpolygoncount', 'expectedpolyptr',
                                     'expectedneighborptr', 'costobj')]
        last_heartbeat = command('ping')['heartbeat']

        def run(name, *, values=None, ticks=None, success=False, count=1, raw=None):
            nonlocal last_heartbeat
            spec = out / (name + '.spec.bin')
            spec.write_bytes(raw if raw is not None else b'BF2NAVS1' + struct.pack('<I', count)
                             + struct.pack('<5I', *(values or base)) * count)
            target = out / name
            result = subprocess.run([str(HERE / 'snapshot.exe'), '--snapshot',
                                     str(metadata['pid']), str(ticks or metadata['creation_ticks']),
                                     str(spec), str(target)], capture_output=True, text=True,
                                    encoding='utf-8', timeout=15)
            assert (result.returncode == 0) == success, (name, result.stdout, result.stderr)
            time.sleep(0.025)
            heartbeat = command('ping')['heartbeat']
            assert heartbeat > last_heartbeat, (name, heartbeat, last_heartbeat)
            last_heartbeat = heartbeat
            cases.append(dict(name=name, expected_success=success, exit_code=result.returncode,
                              heartbeat=heartbeat, stdout=result.stdout, stderr=result.stderr))
            if success:
                data = json.loads((target / 'SNAPSHOT.json').read_text(encoding='utf-8'))
                assert data['threads_resumed'] is True
                assert data['suspended_threads'] >= 2
                assert data['freeze_ms'] >= 0
                assert len(data['maps']) == count
                for index, item in enumerate(data['maps']):
                    assert item['spec_index'] == index
                    assert item['tree'] == base[0] and item['cost_object'] == base[4]
                    assert item['counts'] == dict(nodes=1, polygons=2, node_polygons=2,
                                                  vertices=4, vertex_indices=6, neighbors=6)
                    assert item['cost_count'] == 9
                    for key, stride in dict(nodes=24, polygons=20, node_polygons=4,
                                            vertices=12, vertex_indices=4, neighbors=4).items():
                        assert (target / item['files'][key]).stat().st_size == item['counts'][key]*stride
                    costs = struct.unpack('<9f', (target / item['files']['costs']).read_bytes())
                    assert costs == (-1, 1, 1, 1, 1, 1000, 1, 1000, 1)
                return data
            assert not (target / 'SNAPSHOT.json').exists()
            return None

        run('valid', success=True)
        run('two_maps', success=True, count=2)
        run('creation_mismatch', ticks=metadata['creation_ticks']+1)
        changed = base.copy(); changed[1] += 1
        run('expected_count_mismatch', values=changed)
        changed = base.copy(); changed[2] += 4
        run('expected_polygon_mismatch', values=changed)
        changed = base.copy(); changed[3] += 4
        run('expected_neighbor_mismatch', values=changed)
        changed = base.copy(); changed[0] = 1
        run('unreadable_tree', values=changed)
        changed = base.copy(); changed[4] = 1
        run('unreadable_cost', values=changed)
        command('bad_count'); run('oversize_count'); command('good_count')
        command('bad_cost'); run('invalid_cost_vector'); command('good_cost')
        command('bad_vertex'); run('invalid_vertex_index'); command('good_vertex')
        run('truncated_spec', raw=b'BF2NAVS1'+struct.pack('<I', 1))
        run('invalid_magic', raw=b'BADNAVS1'+struct.pack('<I', 1)+struct.pack('<5I', *base))
        run('zero_count', raw=b'BF2NAVS1'+struct.pack('<I', 0))
        run('valid_after_errors', success=True)
        (out / 'RESULT.json').write_text(json.dumps(dict(passed=True, cases=cases), indent=2), encoding='utf-8')
        print('PASS', len(cases), 'snapshot fixtures; Results:', out)
    finally:
        if process.poll() is None:
            try:
                process.stdin.write('quit\n'); process.stdin.flush()
                process.wait(timeout=5)
            except (OSError, subprocess.TimeoutExpired):
                process.kill(); process.wait(timeout=5)


if __name__ == '__main__':
    main()
