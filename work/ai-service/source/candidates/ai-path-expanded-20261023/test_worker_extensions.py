"""Owned sets / negative-start model fixtures, no game process access.

JOB2: original 24-byte JOBS header; each 64-byte job immediately followed by
u32 alternate_count, region_count, alternate u32[], region u32[]. Regions must
fit uint16. Nonzero config30 with an empty owned whitelist rejects candidates.
The native two-tier frontier and x87 precision remain model boundaries.
"""
from pathlib import Path
import importlib.util
import json
import struct
import subprocess
import time

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('previous_policy',HERE.parent/'ai-native-policy-20261023/test_worker.py')
helper=importlib.util.module_from_spec(spec);spec.loader.exec_module(helper)
spec=importlib.util.spec_from_file_location('expanded_service',HERE/'service.py')
service=importlib.util.module_from_spec(spec);spec.loader.exec_module(service)


class FixtureClock:
    def sample(self):
        return dict(tsc=0,aux=0,host_ns=time.perf_counter_ns())


def job(rid,**changes):
    value=helper.job(rid,start=0,goal=2,start_xyz=(0,0,0),goal_xyz=(21,0,0))
    value.update(config2c=0,config30=0,flag34=0,slope_mode=1,
                 alternate_goals=[],allowed_regions=[])
    value.update(changes)
    value['generation']=2**40+rid
    return value


def run_batch(graph,jobs,threads):
    worker=service.Service(HERE/'worker.exe',graph,threads,2**42+7,FixtureClock())
    try:
        assert worker.ready_value['actual_threads']==threads
        assert worker.submit(71,jobs)
        deadline=time.monotonic()+10
        while time.monotonic()<deadline:
            replies=worker.drain()
            if replies:
                result=replies[0]['result']
                assert result['batch_id']==71 and result['graph_generation']==2**42+7
                for original,answer in zip(jobs,result['results']):
                    for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30',
                                'flag34','slope_mode','alternate_goals','allowed_regions'):
                        assert answer[key]==original[key],(key,answer,original)
                return result
            time.sleep(.001)
        raise TimeoutError('fixture response')
    finally:
        worker.finish()


def graph_file(out,name,materials,costs,*,regions=(1,2,3),zero_portals=False):
    polygons=[(3,material,region,i*3,0,1,0)
              for i,(material,region) in enumerate(zip(materials,regions))]
    vertices=[]
    for i in range(3):
        x=0 if zero_portals else i*10
        vertices.extend([(x,0,0),(x+2,0,0),(x+1,0,2)])
    neighbors=[1,0xffffffff,0xffffffff,2,0xffffffff,0xffffffff]+[0xffffffff]*3
    path=out/(name+'.bin')
    helper.write_input(path,polygons,vertices,list(range(9)),neighbors,costs,[],2**42+7)
    return path


def main():
    out=HERE/'worker-extension-results'/str(time.time_ns());out.mkdir(parents=True)
    negative_start=graph_file(out,'negative-start',[0,1,1],[-1.,2.])
    jobs=[job(1),job(2,config2c=0x1234,alternate_goals=[1]),
          job(3,config30=0x5678,allowed_regions=[2,3]),
          job(4,config30=0x5678,allowed_regions=[2]),
          job(5,config30=0x5678,allowed_regions=[]),
          job(6,config2c=0x1234,alternate_goals=[1],config30=0x5678,allowed_regions=[3]),
          job(7,alternate_goals=[1]),job(8,start=0,goal=0)]
    baseline=None;timings={}
    for threads in (1,2,4):
        result=run_batch(negative_start,jobs,threads);rows=result['results']
        assert rows[0]['status']=='found' and rows[0]['cost']==39 and rows[0]['polygon_path']==[0,1,2]
        assert rows[0]['terminal_polygon']==2 and rows[0]['terminal_reason']=='goal'
        assert rows[1]['cost']==-2 and rows[1]['polygon_path']==[0,1]
        assert rows[1]['terminal_reason']=='alternate_goal' and rows[1]['terminal_polygon']==1
        assert rows[2]['status']=='found'
        assert all(rows[i]['status']=='disconnected' for i in (3,4,5))
        assert rows[6]['status']=='invalid_owned_config'
        assert rows[7]['status']=='found' and rows[7]['cost']==0 and rows[7]['terminal_reason']=='same_polygon'
        canonical=helper.canonical(result)
        if baseline is None:baseline=canonical
        else:assert canonical==baseline
        timings[str(threads)]=result['host_wall_ms']
    negative_goal=graph_file(out,'negative-goal',[1,1,0],[-1.,2.])
    rows=run_batch(negative_goal,[job(9),job(10,config2c=1,alternate_goals=[1]),
                                job(11,config2c=1,alternate_goals=[2])],2)['results']
    assert rows[0]['status']=='blocked'
    assert rows[1]['status']=='found' and rows[1]['cost']==42 and rows[1]['terminal_polygon']==1
    assert rows[2]['status']=='disconnected','negative alternate candidate must still be filtered'
    zero=graph_file(out,'zero-edge',[0,0,0],[2.],zero_portals=True)
    z=job(12);z['xyz_bits'][3:]=[helper.portal.bits(x) for x in (1.,0.,0.)]
    answer=run_batch(zero,[z],1)['results'][0]
    assert answer['status']=='found' and answer['cost']==0,'zero edge must reset cumulative g'
    # Legacy JOBS still parses, and retains rejection of unowned nonzero pointers.
    process=subprocess.Popen([str(HERE/'worker.exe'),'--serve',str(negative_start),'1'],
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    try:
        assert json.loads(process.stdout.readline())['ready']
        process.stdin.write(helper.frame(81,2**42+7,[job(13,config2c=1),job(14)]));process.stdin.flush()
        legacy=json.loads(process.stdout.readline())['results']
        assert legacy[0]['status']=='unsupported_config' and legacy[1]['status']=='found'
        process.stdin.write(helper.frame(82,2**42+8,[job(15)]));process.stdin.flush()
        assert json.loads(process.stdout.readline())['error']=='graph_generation_mismatch'
        process.stdin.write(struct.pack('<I4s',4,b'QUIT'));process.stdin.flush();process.stdin.close()
        assert process.wait(timeout=10)==0,process.stderr.read()
    finally:
        if process.poll() is None:process.terminate();process.wait()
    # Parser rejects an out-of-width region even from a raw bypassing client.
    bad=helper.frame(83,2**42+7,[job(16,config30=1)])
    body=b'JOB2'+bad[8:]+struct.pack('<III',0,1,65536)
    completed=subprocess.run([str(HERE/'worker.exe'),'--serve',str(zero),'1'],
        input=struct.pack('<I',len(body))+body,capture_output=True)
    assert completed.returncode and b'allowed region is not uint16' in completed.stderr
    report=dict(passed=True,scope='Offline owned model and real Service client; no BF2',
        thread_counts=[1,2,4],offline_host_wall_ms=timings,
        cases=['negative_start_escape','negative_terminal_cost','negative_goal_alternate',
               'negative_candidate_filtered','whitelist','empty_whitelist','filter_before_alternate',
               'same_polygon','zero_edge','u64_generation','legacy_JOBS','generation_mismatch',
               'uint16_region_validation','deterministic_threads'])
    (out/'RESULT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(out);print(json.dumps(report))


if __name__=='__main__':main()
