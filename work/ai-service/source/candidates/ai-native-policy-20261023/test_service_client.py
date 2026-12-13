"""Exercise the real asynchronous service.py client without touching BF2."""
from pathlib import Path
import importlib.util
import json
import time
import test_worker as worker

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('async_service_client',HERE.parent/'ai-async-policy-20261023'/'service.py')
service=importlib.util.module_from_spec(spec);spec.loader.exec_module(service)


def main():
    out=HERE/'service-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    polygons=[(3,0,1,0,0,1,0),(3,0,1,3,0,1,0)]
    vertices=[(0.,0.,0.),(2.,0.,0.),(2.,0.,2.)]*2
    neighbors=[1,0xffffffff,0xffffffff,0,0xffffffff,0xffffffff]
    path=out/'graph.bin';worker.write_input(path,polygons,vertices,list(range(6)),neighbors,[1.],[],29)
    jobs=[worker.job(51,goal_xyz=(2,0,2)),worker.job(52,start=1,goal=1)]
    svc=service.Service(HERE/'worker.exe',path,4,29,service.Clock())
    packets=[]
    try:
        assert svc.ready_value==dict(ready=True,schema=1,actual_threads=4,graph_generation=29)
        assert svc.submit(51,jobs[:1]) and svc.submit(52,jobs[1:])
        deadline=time.monotonic()+10
        while len(packets)<2:
            packets.extend(svc.drain())
            if time.monotonic()>deadline:raise TimeoutError('client did not receive two batches')
            time.sleep(.001)
        for packet,j in zip(packets,jobs):
            result=packet['result'];worker.validate_echo(result,[j],4,29)
            assert result['batch_id']==j['request_id']
            r=result['results'][0]
            if r['finished_aux']==packet['received']['aux']:
                assert r['finished_tsc']<=packet['received']['tsc']
        assert svc.sent==svc.completed==2 and svc.dropped==0
    finally:svc.finish()
    result=dict(passed=True,ready=svc.ready_value,sent=svc.sent,completed=svc.completed,dropped=svc.dropped,packets=packets,
                scope='actual async service client, no BF2 process or native adoption')
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(out)


if __name__=='__main__':main()
