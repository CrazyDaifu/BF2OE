"""Bookend and asynchronous/native association contracts; no process access."""
from pathlib import Path
from types import SimpleNamespace
import struct
import time
import run


def main():
    out=run.HERE/'diagnostic-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    for name in ('before','after'):
        folder=out/name;folder.mkdir()
        run.save(folder/'SNAPSHOT.json',dict(maps=[dict(tree=12,cost_object=34,files=dict(polygons='p.bin',costs='c.bin'))]))
        (folder/'p.bin').write_bytes(struct.pack('<BBHIfff',3,0,1,0,0,1,0))
        (folder/'c.bin').write_bytes(struct.pack('<2f',-1,1))
    same=run.compare_snapshots(out/'before',out/'after')
    assert same['same_at_bookends'] and not same['strict_epoch']
    raw=bytearray((out/'after/p.bin').read_bytes());raw[1]=1;(out/'after/p.bin').write_bytes(raw)
    changed=run.compare_snapshots(out/'before',out/'after')
    assert not changed['same_at_bookends'] and changed['maps'][0]['material_changes']==[dict(polygon=0,old=0,new=1)]
    folder=out/'capture';folder.mkdir()
    raw=struct.pack('<I',1)+bytes(124);(folder/'events.bin').write_bytes(raw)
    run.save(folder/'REQUESTS.json',[dict(epoch=7,inputs_seen=True,input_event=dict(index=0),
        first_advance=dict(tsc=99,aux=2),consume_event=dict(tsc=101),clear_event=dict(tsc=102))])
    tracker=SimpleNamespace(requests={1:dict(request_id=1,reply=dict(status='found',cost=2.0,polygon_path=[3,4]))})
    verified=run.merge_disk_observations(tracker,folder,{1:raw})
    assert verified['overlap_identical']==1 and verified['disk_not_seen_live']==0
    assert tracker.requests[1]['native_epoch']==7 and tracker.requests[1]['first_advance']['tsc']==99
    paths=[dict(sequence=1,epoch=7,truncated=False,has_cycle=False,
        nodes=[dict(polygon=3),dict(polygon=4)],final_f_bits=0x40000000),
        dict(sequence=2,epoch=99,truncated=False,has_cycle=False,nodes=[],final_f_bits=0)]
    run.save(folder/'NATIVE_PATHS.json',paths)
    compare=run.compare_native(tracker,folder,out,changed)
    assert compare['comparable']==1 and compare['exact_polygon_sequence']==1 and compare['native_shape_cost_near']==1
    assert compare['exclusions']==dict(no_live_request=1)
    assert compare['map_same_at_bookends'] is False and compare['strict_map_epoch'] is False
    run.save(out/'RESULT.json',dict(passed=True,checks=['bookend diff is not strict epoch','material byte change',
        'disk stream equality','native epoch enrichment','native reply route/cost comparison','unobserved native exclusion'],comparison=compare))
    print(out)


if __name__=='__main__':main()
