"""Actual x86 fixture process -> suspended read-only snapshot -> graph -> worker."""
import json
import struct
import subprocess
import time
import run


def main():
    out = run.HERE / 'integration-fixture-results' / str(time.time_ns())
    out.mkdir(parents=True)
    host = subprocess.Popen([str(run.HERE / 'snapshot.exe'), '--fixture'], stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        meta = json.loads(host.stdout.readline())
        spec = [meta[k] for k in ('tree', 'expectedpolygoncount', 'expectedpolyptr', 'expectedneighborptr', 'costobj')]
        (out / 'spec.bin').write_bytes(struct.pack('<8sI5I', b'BF2NAVS1', 1, *spec))
        p = subprocess.run([str(run.HERE / 'snapshot.exe'), '--snapshot', str(meta['pid']),
            str(meta['creation_ticks']), str(out / 'spec.bin'), str(out)], capture_output=True, text=True)
        if p.returncode:
            raise AssertionError(p.stderr)
        snapshot = run.read(out / 'SNAPSHOT.json')
        assert snapshot['threads_resumed']
        entry = snapshot['maps'][0]
        graph = run.build_graph(out, entry)
        requests = []
        for epoch in range(1, 17):
            start, goal = epoch % 2, 1 - epoch % 2
            def row(i):
                degree, mat, region, first = graph['rows'][i]
                return degree | mat << 8 | region << 16
            requests.append(dict(epoch=epoch, resource=epoch % 3, inputs_seen=True,
                tree=meta['tree'], cost_object=meta['costobj'], start_polygon=start, goal_polygon=goal,
                position_bits=[0, 0x80000000, 0, 0x3f800000, 0, 0x3f800000],
                selected_geometry=dict(polygon_count=2, polygon_array=meta['expectedpolyptr'],
                    neighbor_array=meta['expectedneighborptr'], start_neighbor_offset=start*3,
                    goal_neighbor_offset=goal*3, selected_cost_bits=[0x3f800000, 0x3f800000]),
                ready_event=dict(w7=row(start), w9=row(goal)), consume_event={}, clear_event={}))
        run.save(out / 'REQUESTS.json', requests)
        run.save(out / 'RELEASES.json', [dict(route='navigation_cancel', before=dict(epoch=3))])
        summary = run.replay(out, snapshot, out)
        m = summary['maps'][0]
        assert m['statuses'] == {'found': 16} and m['selected_canceled'] == 1
        assert m['observed_reused_requests'] == 13 and m['observed_active_at_capture_end'] == 0
        def ping():
            host.stdin.write('ping\n'); host.stdin.flush()
            return json.loads(host.stdout.readline())['heartbeat']
        before = ping()
        time.sleep(0.03)
        assert ping() > before, 'fixture stayed suspended'
        run.save(out / 'RESULT.json', dict(passed=True, native_copy_resumed=True,
            complete_arrays=True, owned_multithread_search=True, cancellation_and_reuse=True, summary=summary))
        print(out)
    finally:
        host.stdin.write('quit\n'); host.stdin.flush()
        host.communicate(timeout=5)


if __name__ == '__main__':
    main()
