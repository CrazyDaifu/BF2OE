"""Owned cluster worker / persistent client fixtures. No BF2 access."""
from pathlib import Path
import importlib.util
import json
import struct
import subprocess
import time

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('cluster_service',HERE/'service.py')
service=importlib.util.module_from_spec(spec);spec.loader.exec_module(service)
GEN=2**42+17


def bits(x):return struct.unpack('<I',struct.pack('<f',x))[0]


def job(rid,**kwargs):
    value=dict(request_id=rid,generation=2**40+rid,start=0,goal=3,
               xyz_bits=[bits(x) for x in (0.,0.,0.,6.,0.,0.)],selector=0,
               max_iterations=0,max_depth=0xffffffff)
    value.update(kwargs);return value


def write_input(path,clusters,portals,weights,jobs=(),generation=GEN):
    data=bytearray(struct.pack('<8s4IQ',b'CASTAR01',len(clusters),len(portals),len(weights),len(jobs),generation))
    for c in clusters:data+=struct.pack('<IIHHHBB',*c)
    for p in portals:data+=struct.pack('<fffHHI',*p)
    data+=struct.pack('<'+'f'*len(weights),*weights)
    for j in jobs:data+=struct.pack('<QQII6I3I',j['request_id'],j['generation'],j['start'],j['goal'],*j['xyz_bits'],j['selector'],j['max_iterations'],j['max_depth'])
    Path(path).write_bytes(data)


def chain():
    clusters=[];portals=[];weights=[0.,2.,20.,4.,40.]
    for c in range(4):
        degree=1 if c in (0,3) else 2
        clusters.append((0,0,len(portals),degree,1 if c==1 else 3 if c==2 else 0,1,0))
        for selector in range(2):
            if c>0:portals.append((float(2*c-1),0.,0.,c-1,0,100+c-1))
            if c<3:portals.append((float(2*c+1),0.,0.,c+1,0,100+c))
    return clusters,portals,weights


def canonical(result):
    return [{k:v for k,v in row.items() if k not in ('finished_tsc','finished_aux')}
            for row in result['results']]


class Clock:
    def sample(self):return dict(tsc=0,aux=0,host_ns=time.perf_counter_ns())


def submit(worker,batch,jobs):
    assert worker.submit(batch,jobs)
    until=time.monotonic()+10
    while time.monotonic()<until:
        replies=worker.drain()
        if replies:
            result=replies[0]['result'];assert result['batch_id']==batch
            assert not result.get('error'),result
            for j,row in zip(jobs,result['results']):
                for key in j:assert row[key]==j[key],(key,row,j)
                assert row['finished_tsc']>0
                for kind,indices in row['read_indices'].items():
                    assert indices==sorted(set(indices)),(kind,indices)
            return result
        time.sleep(.001)
    raise TimeoutError('worker result')


def main():
    out=HERE/'worker-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    clusters,portals,weights=chain();graph=out/'graph.bin';write_input(graph,clusters,portals,weights)
    jobs=[job(1),job(2,selector=1),job(3,goal=0),job(4,max_iterations=1),
          job(5,max_depth=0),job(6,max_depth=1),job(7,goal=1,max_iterations=1),
          job(8,start=99),job(9,selector=65536)]
    baseline=None;timings={}
    for threads in (1,2,4):
        worker=service.Service(HERE/'worker.exe',graph,threads,GEN,Clock())
        try:
            assert worker.ready_value['actual_threads']==threads
            result=submit(worker,1,jobs);rows=result['results']
            assert rows[0]['cluster_path']==[0,1,2,3]
            assert rows[0]['incoming_portals']==[65535,0,0,0]
            assert rows[0]['nodes'][2]['g']==3 and rows[1]['nodes'][2]['g']==21
            assert rows[0]['nodes'][-1]['g']==rows[0]['nodes'][-1]['f']==0
            assert rows[0]['counter']==2 and rows[0]['expansions']==3
            assert rows[0]['node_words']==[0xffff0000,1,2,3]
            assert rows[0]['read_indices']['weights']==[1,3]
            assert rows[1]['read_indices']['weights']==[2,4]
            assert rows[0]['read_indices']['clusters']==[0,1,2,3]
            assert rows[2]['cluster_path']==[0] and rows[2]['counter']==0
            assert [r['status'] for r in rows[3:]]==['iteration_limit','depth_limit','depth_limit','found','invalid_id','found']
            value=canonical(result)
            if baseline is None:baseline=value
            else:assert value==baseline
            repeated=[job(1000+i,selector=i%2) for i in range(512)]
            batch=submit(worker,2,repeated)
            assert all(r['status']=='found' for r in batch['results'])
            timings[str(threads)]=batch['host_wall_ms']
        finally:worker.finish()
    # Distinct graph failures: disabled candidate, broken reverse identity,
    # negative precomputed pair cost. Failure remains shadow, not adoption.
    for name in ('disabled','reverse','negative'):
        c,p,w=chain()
        if name=='disabled':c[1]=(*c[1][:5],0,0)
        elif name=='reverse':p[2]=(*p[2][:5],999)
        else:w[1]=-1.
        path=out/(name+'.bin');write_input(path,c,p,w,[job(20)])
        process=subprocess.run([str(HERE/'worker.exe'),str(path),'2'],capture_output=True,check=True)
        assert json.loads(process.stdout)['results'][0]['status']=='disconnected',name
    # Duplicate exits choose strict minimum g, first equal minimum retained;
    # reverse portal matches both source polygon identity and location.
    c=[(0,0,0,2,1,1,0),(0,0,2,2,2,1,0)]
    p=[(1.,0.,0.,1,0,10),(1.,0.,0.,1,0,20),
       (1.,0.,0.,0,0,10),(1.,0.,0.,0,0,20)]
    duplicate=out/'duplicate.bin';write_input(duplicate,c,p,[0.,1.,1.],[job(21,goal=1)])
    process=subprocess.run([str(HERE/'worker.exe'),str(duplicate),'1'],capture_output=True,check=True)
    row=json.loads(process.stdout)['results'][0]
    assert row['incoming_portals']==[65535,0]
    # Best exit with missing reverse does not fall back to a higher-cost exit.
    p[0]=(0.5,0.,0.,1,0,99)
    no_reverse=out/'best-no-reverse.bin';write_input(no_reverse,c,p,[0.,1.,1.],[job(22,goal=1)])
    process=subprocess.run([str(HERE/'worker.exe'),str(no_reverse),'1'],capture_output=True,check=True)
    assert json.loads(process.stdout)['results'][0]['status']=='disconnected'
    # Hash state is shared by cluster, and an existing node can improve via
    # another incoming portal. Native cluster threshold is strict f, no +0.5.
    adjacency=[[(1,10),(2,20)],[(0,10),(3,30)],[(0,20),(3,40)],
               [(1,30),(2,40),(4,50)],[(3,50)]]
    c=[];p=[];w=[0.,0.,10.,1.,8.,5.,2.]
    for index,edges in enumerate(adjacency):
        c.append((0,0,len(p),len(edges),(1,2,3,4,0)[index],1,0))
        p.extend((0.,0.,0.,destination,0,poly) for destination,poly in edges)
    update=out/'shared-node-update.bin'
    write_input(update,c,p,w,[job(23,goal=4,xyz_bits=[bits(0.)]*6)])
    process=subprocess.run([str(HERE/'worker.exe'),str(update),'2'],capture_output=True,check=True)
    row=json.loads(process.stdout)['results'][0]
    assert row['cluster_path']==[0,2,3,4] and row['updates']==1
    assert row['nodes'][2]['g']==1 and row['nodes'][2]['incoming']==1
    # Equal incoming/outgoing must read the actual table prefix, not invented
    # zero: a malformed reverse topology can expose this native expression.
    for prefix,expected in ((0.,'disconnected'),(-1.,'found')):
        c,p,w=chain();w[0]=prefix;p[2]=(*p[2][:3],2,*p[2][4:])
        diagonal=out/('diagonal-'+str(prefix)+'.bin')
        write_input(diagonal,c,p,w,[job(24,goal=2)])
        process=subprocess.run([str(HERE/'worker.exe'),str(diagonal),'1'],capture_output=True,check=True)
        row=json.loads(process.stdout)['results'][0]
        assert row['status']==expected and 0 in row['read_indices']['weights']
    # Region source fields are not needed by the core; all raw costs must be finite.
    invalid=out/'nan.bin';write_input(invalid,*chain()[:2],[0.,float('nan'),20.,4.,40.])
    result=subprocess.run([str(HERE/'worker.exe'),str(invalid),'1'],capture_output=True)
    assert result.returncode and b'nonfinite pair cost' in result.stderr
    report=dict(passed=True,scope='Owned cluster model, no BF2; global min/FIFO and double are model boundaries',
        actual_threads=[1,2,4],offline_batch512_host_wall_ms=timings,
        cases=['chain','selector','same_cluster','iteration_equality','depth_equality',
               'goal_before_limit','invalid_id','selector_low16','disabled_cluster',
               'reverse_identity','negative_pair','duplicate_tie','no_reverse_no_fallback',
               'shared_node_update','diagonal_pair_prefix','read_indices','u64_echo',
               'persistent_two_batches','nan_rejection'])
    (out/'RESULT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(out);print(json.dumps(report))


if __name__=='__main__':main()
