"""Native-shape policy and persistent framed-worker verification. No BF2 access.

Input graph/file batch remains PASTAR01. Serve graph requires zero jobs.
Frames: u32 payload bytes, JOBS+u64 batch_id+u64 graph_generation+u32 count
+count*(QQII6I4I). QUIT payload is four bytes. JSON lines are responses.
finished_tsc/aux stamp solve completion; published_tsc/aux precede JSON encoding,
neither timestamp claims native adoption or pipe delivery.
"""
from pathlib import Path
import argparse
import importlib.util
import json
import math
import struct
import subprocess
import time

HERE=Path(__file__).resolve().parent
PORTAL=HERE.parent/'ai-portal-shadow-20261023'
spec=importlib.util.spec_from_file_location('portal_test_helpers',PORTAL/'test_worker.py')
portal=importlib.util.module_from_spec(spec);spec.loader.exec_module(portal)
write_raw_input=portal.write_raw_input
write_input=portal.write_input
job=portal.job
select_publishable=portal.select_publishable
ALG='native-shape-polygon-fifo-double'


def run_input(path,threads):
    p=subprocess.run([str(HERE/'worker.exe'),str(path),str(threads)],capture_output=True,text=True,check=True)
    return json.loads(p.stdout)


def frame(batch_id,generation,jobs):
    body=struct.pack('<4sQQI',b'JOBS',batch_id,generation,len(jobs))
    for j in jobs:
        body+=struct.pack('<QQII6I4I',j['request_id'],j['generation'],j['start'],j['goal'],*j['xyz_bits'],
                          j.get('config2c',0),j.get('config30',0),j.get('flag34',0),j.get('slope_mode',1))
    return struct.pack('<I',len(body))+body


def canonical(result):
    return [{k:v for k,v in r.items() if k not in ('finished_tsc','finished_aux')} for r in result['results']]


def validate_echo(result,jobs,threads,generation):
    assert result['algorithm']==ALG and result['actual_threads']==threads and result['graph_generation']==generation
    assert result['published_tsc']>0 and isinstance(result['published_aux'],int)
    assert len(result['results'])==len(jobs)
    for j,r in zip(jobs,result['results']):
        for k in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
            assert r[k]==j.get(k,1 if k=='slope_mode' else 0),(k,r,j)
        assert r['finished_tsc']>0 and isinstance(r['finished_aux'],int)


def main_fixture(out):
    polys=[(3,0,1,0,0,1,0),(3,1,1,3,0,1,0),(3,0,1,6,0,1,0)]
    vertices=[(-10.,0.,0.),(10.,0.,0.),(10.,0.,0.),(9.,0.,0.),(11.,0.,0.),(10.,0.,2.),(40.,0.,0.),(42.,0.,0.),(41.,0.,2.)]
    indices=list(range(9));neighbors=[1,1,0xffffffff]+[0xffffffff]*6;costs=[.125,10.]
    jobs=[job(1),job(2,start=1,goal=1,start_xyz=(9,0,0)),job(3,goal=2),job(4,goal=99)]
    j=job(5);j['config2c']=1;jobs.append(j)
    path=out/'small.bin';write_input(path,polys,vertices,indices,neighbors,costs,jobs,17)
    baseline=None;metrics={}
    for threads in (1,2,4):
        r=run_input(path,threads);validate_echo(r,jobs,threads,17)
        assert r['results'][0]['portal_steps']==[dict(polygon=0,ordinal=0,destination=1)],'must stop at first discovered goal'
        assert r['results'][0]['cost']==1.25,'terminal must use parent current material, not goal material'
        assert r['results'][1]['cost']==0 and r['results'][1]['polygon_path']==[1]
        assert r['results'][2]['status']=='disconnected'
        assert r['results'][3]['status']=='invalid_id' and r['results'][4]['status']=='unsupported_config'
        if baseline is None:baseline=canonical(r)
        else:assert baseline==canonical(r)
        metrics[str(threads)]=r['host_wall_ms']
    # Native same-poly shortcut precedes material edge computation.
    neg=out/'negative-same-poly.bin';write_input(neg,polys,vertices,indices,neighbors,[-1.,10.],[job(9,start=0,goal=0)],1)
    neg_result=run_input(neg,1)['results'][0]
    assert neg_result['status']=='found' and neg_result['cost']==0 and neg_result['polygon_path']==[0]
    # D8E40 zero edge returns zero rather than carrying the parent's g.
    v=[(0.,0.,0.),(2.,0.,0.),(2.,0.,0.)]*3
    p=[(3,0,1,i*3,0,1,0) for i in range(3)]
    nei=[1,0xffffffff,0xffffffff,2,0xffffffff,0xffffffff]+[0xffffffff]*3
    zero=out/'zero-edge.bin';j=job(10,goal=2,goal_xyz=(1,0,0))
    write_input(zero,p,v,indices,nei,[2.],[j],1)
    r=run_input(zero,1)['results'][0];assert r['cost']==0 and r['polygon_path']==[0,1,2]
    # Same process loads one graph and reuses its thread pool across batches.
    graph=out/'serve.bin';write_input(graph,polys,vertices,indices,neighbors,costs,[],17)
    process=subprocess.Popen([str(HERE/'worker.exe'),'--serve',str(graph),'4'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    try:
        ready=json.loads(process.stdout.readline());assert ready==dict(ready=True,schema=1,actual_threads=4,graph_generation=17)
        process.stdin.write(frame(41,17,jobs));process.stdin.flush();first=json.loads(process.stdout.readline());validate_echo(first,jobs,4,17)
        process.stdin.write(frame(42,18,jobs));process.stdin.flush();bad=json.loads(process.stdout.readline());assert bad['batch_id']==42 and bad['error']=='graph_generation_mismatch' and not bad['results']
        process.stdin.write(frame(43,17,jobs[::-1]));process.stdin.flush();second=json.loads(process.stdout.readline());validate_echo(second,jobs[::-1],4,17)
        assert canonical(first)==list(reversed(canonical(second)))
        process.stdin.write(struct.pack('<I4s',4,b'QUIT'));process.stdin.flush();process.stdin.close()
        assert process.wait(timeout=10)==0,process.stderr.read()
        (out/'persistent-results.json').write_text(json.dumps(dict(ready=ready,first=first,rejected=bad,second=second),indent=2),encoding='utf-8')
    finally:
        if process.poll() is None:process.kill();process.wait()
    return dict(passed=True,host_wall_ms=metrics,persistent_batches=2,generation_rejected=True,quit_clean=True,
                first_goal_discovery=True,same_poly_zero=True,terminal_parent_material=True,zero_edge_resets_g=True)


def compare_capture(folder,out):
    folder=Path(folder);summary=json.loads((folder/'SUMMARY.json').read_text(encoding='utf-8-sig'))
    capture=Path(summary['capture']);native=json.loads((capture/'NATIVE_PATHS.json').read_text(encoding='utf-8-sig'))
    requests=json.loads((folder/'map-0-replay-requests.json').read_text(encoding='utf-8-sig'))
    jobs=[dict(request_id=r['epoch'],generation=r['epoch'],start=r['start_polygon'],goal=r['goal_polygon'],xyz_bits=r['position_bits'],
               config2c=r['config_raw'][0],config30=r['config_raw'][1],flag34=r['config_raw'][2],slope_mode=1) for r in requests]
    snapshot=json.loads((folder/'SNAPSHOT.json').read_text(encoding='utf-8-sig'));entry=snapshot['maps'][0]
    raw={k:(folder/entry['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
    path=out/'actual-owned.bin';write_raw_input(path,raw['polygons'],raw['vertices'],raw['vertex_indices'],raw['neighbors'],raw['costs'],jobs,1)
    baseline=None;times={}
    for threads in (1,2,4):
        r=run_input(path,threads);validate_echo(r,jobs,threads,1)
        if baseline is None:baseline=canonical(r)
        else:assert baseline==canonical(r)
        times[str(threads)]=r['host_wall_ms'];(out/f'actual-{threads}.json').write_text(json.dumps(r,indent=2),encoding='utf-8')
    byid={r['request_id']:r for r in baseline};old=json.loads((folder/'map-0-portal-1.json').read_text(encoding='utf-8-sig'));oldbyid={r['request_id']:r for r in old['results']}
    details=[]
    for n in native:
        if n['truncated'] or n['has_cycle'] or n['epoch'] not in byid:continue
        ids=[v['polygon'] for v in n['nodes']];r=byid[n['epoch']];prior=oldbyid[n['epoch']]
        f=portal.floatbits(n['final_f_bits']);same=r['status']=='found' and r['polygon_path']==ids
        details.append(dict(epoch=n['epoch'],native_polygons=ids,policy_polygons=r['polygon_path'],policy_status=r['status'],
                            prior_portal_equal=prior['polygon_path']==ids,policy_equal=same,native_cost=f,policy_cost=r['cost'],cost_delta=abs(f-r['cost']),
                            policy_updates=r['updates'],policy_reopens=r['reopens'],expansions=r['expansions']))
    report=dict(observed=len(details),prior_portal_equal=sum(d['prior_portal_equal'] for d in details),
                native_shape_equal=sum(d['policy_equal'] for d in details),
                improved=sum(not d['prior_portal_equal'] and d['policy_equal'] for d in details),
                regressed=sum(d['prior_portal_equal'] and not d['policy_equal'] for d in details),
                remaining_differences=sum(not d['policy_equal'] for d in details),
                costs_near=sum(math.isclose(d['native_cost'],d['policy_cost'],rel_tol=1e-4,abs_tol=1e-3) for d in details),
                maximum_cost_delta=max((d['cost_delta'] for d in details),default=0),host_wall_ms=times,
                limitations=['Global min-f/FIFO substitutes for native two-tier frontier; native tie/reshaping not replicated.',
                             'Binary64 math, shared nodes and threshold are a policy model, not x87 equivalence.',
                             'Postcapture map epoch; no native path commit or FPS claim.'])
    (out/'native-differences.json').write_text(json.dumps(details,indent=2),encoding='utf-8')
    return report


def main():
    p=argparse.ArgumentParser();p.add_argument('--capture',type=Path);args=p.parse_args()
    out=HERE/'worker-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=dict(passed=True,fixture=main_fixture(out))
    if args.capture:result['real_capture']=compare_capture(args.capture,out)
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(out);print(json.dumps(result,indent=2))


if __name__=='__main__':main()
