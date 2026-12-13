"""Owned-array conversion and historical request replay fixture; no BF2 access."""
import copy
from pathlib import Path
import struct
import time
import run


def main():
    out = run.HERE / 'pipeline-fixture-results' / str(time.time_ns())
    out.mkdir(parents=True)
    counts = dict(nodes=1, polygons=4, node_polygons=4, vertices=12, vertex_indices=12, neighbors=12)
    entry = dict(tree=1234, cost_object=5678, polygon_array=777, neighbor_array=888, counts=counts,
                 files={k: k + '.bin' for k in (*run.STRIDES, 'costs')})
    arrays = dict(nodes=bytes(24), node_polygons=struct.pack('<4I', 0, 1, 2, 3),
        polygons=b''.join(struct.pack('<BBHIfff', 3, 1, 19, i*3, 0, 1, 0) for i in range(4)),
        vertices=b''.join(struct.pack('<fff', i*4+x, y, z) for i in range(4) for x,y,z in ((0,0,0),(1,0,0),(0,0,1))),
        vertex_indices=struct.pack('<12I', *range(12)),
        neighbors=struct.pack('<12I', 1, 1, 0xffffffff, 0, 2, 0xffffffff, 1, 3, 0xffffffff, 2, 0xffffffff, 0xffffffff),
        costs=struct.pack('<3f', -1, 1, 1000))
    for k, raw in arrays.items():
        (out / entry['files'][k]).write_bytes(raw)
    g = run.build_graph(out, entry)
    assert g['nodes'][0][:3] != (0, 1, 0), 'normal mistaken for center'
    assert g['adjacency'][0][0] == g['adjacency'][0][1], 'duplicate neighbor order lost'
    assert g['portals'][0][0] == [0.5, 0, 0]
    requests = []
    for epoch in range(1, 9):
        start, goal = epoch % 4, (epoch + 2) % 4
        r = dict(epoch=epoch, resource=epoch % 2, inputs_seen=True, tree=1234, cost_object=5678,
                 start_polygon=start, goal_polygon=goal, position_bits=[0, 0, 0, 0x80000000, 1, 2],
                 selected_geometry=dict(tree=1234, polygon_count=4, polygon_array=777, neighbor_array=888,
                     start_neighbor_offset=start*3, goal_neighbor_offset=goal*3,
                     selected_cost_bits=[0x3f800000, 0x3f800000]),
                 ready_event=dict(w7=3 | 1<<8 | 19<<16, w9=3 | 1<<8 | 19<<16), consume_event={})
        requests.append(r)
    run.save(out / 'REQUESTS.json', requests)
    run.save(out / 'RELEASES.json', [dict(route='navigation_cancel', before=dict(epoch=2))])
    summary = run.replay(out, dict(maps=[entry]), out)
    assert summary['maps'][0]['selected_canceled'] == 1
    assert summary['maps'][0]['statuses'] == dict(found=8)
    assert len(run.make_specs(requests)) == 1
    bad = copy.deepcopy(requests[0]); bad['ready_event']['w7'] ^= 1
    assert not run.matches(bad, g, entry)
    bad = copy.deepcopy(requests[0]); bad['selected_geometry']['selected_cost_bits'][0] = 0
    assert not run.matches(bad, g, entry)
    bad = copy.deepcopy(requests[0]); bad['selected_geometry']['polygon_array'] += 4
    assert not run.matches(bad, g, entry)
    (out / 'neighbors.bin').write_bytes(struct.pack('<12I', 99, *([0xffffffff]*11)))
    try:
        run.build_graph(out, entry)
    except ValueError as e:
        assert 'neighbor ID' in str(e)
    else:
        raise AssertionError('bad graph accepted')
    (out / 'neighbors.bin').write_bytes(arrays['neighbors'])
    (out / 'vertices.bin').write_bytes(struct.pack('<f', float('nan')) + arrays['vertices'][4:])
    try:
        run.build_graph(out, entry)
    except ValueError as e:
        assert 'nonfinite vertex' in str(e)
    else:
        raise AssertionError('NaN graph accepted')
    (out / 'vertices.bin').write_bytes(arrays['vertices'])
    run.save(out / 'RESULT.json', dict(passed=True, checks=['center from vertices', 'duplicate neighbor order',
        'portal midpoints', '1/2/4 exact results', 'real-schema cancellation association', 'stale graph/request fences',
        'endpoint row/cost mismatch rejection', 'invalid neighbor rejection', 'NaN rejection'], summary=summary))
    print(out)


if __name__ == '__main__':
    main()
