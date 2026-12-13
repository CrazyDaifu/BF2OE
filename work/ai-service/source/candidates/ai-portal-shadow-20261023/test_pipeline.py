"""Synthetic owned geometry, native-node oracle and portal worker integration."""
from pathlib import Path
import struct
import tempfile
import time
import run


def bits(x):return struct.unpack('<I',struct.pack('<f',x))[0]


def main():
    out=run.HERE/'pipeline-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    raw=dict(nodes=bytes(24),node_polygons=struct.pack('<2I',0,1),
        polygons=b''.join(struct.pack('<BBHIfff',3,1,0,i*3,0,1,0) for i in range(2)),
        vertices=b''.join(struct.pack('<fff',*v) for v in ((0,0,0),(1,0,0),(0,0,1),(1,0,1))),
        vertex_indices=struct.pack('<6I',0,1,2,1,3,2),
        neighbors=struct.pack('<6I',0xffffffff,1,0xffffffff,0xffffffff,0xffffffff,0),
        costs=struct.pack('<2f',-1,1))
    entry=dict(tree=123,cost_object=456,polygon_array=777,neighbor_array=888,
        counts=dict(nodes=1,node_polygons=2,polygons=2,vertices=4,vertex_indices=6,neighbors=6),
        files={k:k+'.bin' for k in raw})
    for k,v in raw.items():(out/entry['files'][k]).write_bytes(v)
    requests=[];paths=[]
    start,goal=(0,0,0),(1,0,1)
    midpoint=(.5,0,.5)
    length=2**.5/2
    for epoch in range(1,9):
        requests.append(dict(epoch=epoch,resource=1000+epoch%2,inputs_seen=True,tree=123,cost_object=456,
            start_polygon=0,goal_polygon=1,start_position=list(start),goal_position=list(goal),same_polygon=False,
            position_bits=[bits(x) for x in (*start,*goal)],config_raw=[0,0,0],
            selected_geometry=dict(polygon_count=2,polygon_array=777,neighbor_array=888,
                start_neighbor_offset=0,goal_neighbor_offset=3,selected_cost_bits=[bits(1),bits(1)]),
            ready_event=dict(w7=3|1<<8,w9=3|1<<8)))
        paths.append(dict(sequence=epoch,epoch=epoch,tree=123,truncated=False,has_cycle=False,
            nodes=[dict(polygon=0,xyz_bits=[bits(x) for x in start],g_bits=bits(0),f_bits=bits(length*2)),
                   dict(polygon=1,xyz_bits=[bits(x) for x in midpoint],g_bits=bits(length),f_bits=bits(length*2))],final_f_bits=bits(length*2)))
    run.save(out/'REQUESTS.json',requests)
    run.save(out/'RELEASES.json',[dict(route='navigation_cancel',before=dict(epoch=3))])
    run.save(out/'NATIVE_PATHS.json',paths)
    summary=run.replay(out,dict(maps=[entry]),out)
    c=summary['native_comparison']
    assert c['comparable']==8 and c['exact_polygon_sequence']==8 and c['native_chain_cost_near_model']==8
    assert not c['topology_midpoint_mismatches']
    assert summary['maps'][0]['selected_canceled']==1
    assert summary['maps'][0]['statuses']==dict(found=8)
    reports=run.read(out/'NATIVE_COMPARISON.json')
    native=paths[0];native['truncated']=True
    report=run.compare.compare_path(native,requests[0],dict(status='found'),[(3,1,0,0,0,1,0)]*2,[],[],[],[1,1])
    assert not report['comparable']
    native['truncated']=False
    requests[0]['config_raw'][0]=123
    report=run.compare.compare_path(native,requests[0],dict(status='unsupported_config'),[],[],[],[],[])
    assert not report['comparable'] and report['excluded']=='unsupported_config'
    run.save(out/'RESULT.json',dict(passed=True,summary=summary,checks=['raw protocol','1/2/4 full portal paths',
        'independent topology/cost checks','native ordered poly comparison','native chain g/f scoring',
        'cancellation and epoch fences','bounded native chain exclusion']))
    print(out)


if __name__=='__main__':main()
