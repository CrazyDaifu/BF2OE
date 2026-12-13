"""Actual subprocess transport failure checks, no native hook or game access."""
import json
from pathlib import Path
import subprocess
import sys
import time
import service
HERE=Path(__file__).resolve().parent
class Clock:
    def sample(self):return dict(tsc=0,aux=0,host_ns=time.perf_counter_ns())
def main():
    results=[];original=subprocess.Popen;timeout=service.Service.READY_TIMEOUT
    service.Service.READY_TIMEOUT=.2
    try:
        for case in ('ready_timeout','ready_mismatch','malformed','stderr_backpressure','finish_exit','popen_failure'):
            children=[]
            def create(command,*args,**kwargs):
                if case=='popen_failure':raise OSError('injected Popen failure')
                p=original([sys.executable,'-X','utf8','-B',str(HERE/'fixture_worker.py'),*command[1:]],*args,**kwargs)
                children.append(p);return p
            subprocess.Popen=create
            error=None;s=None
            try:
                s=service.Service('unused',case,2,1,Clock());s.finish()
            except Exception as exc:error=dict(type=type(exc).__name__,error=str(exc))
            if case=='stderr_backpressure':assert error is None,error
            else:assert error is not None,case
            assert all(p.poll() is not None for p in children),case
            assert s is None or s.closed
            results.append(dict(case=case,passed=True,error=error,children_terminated=all(p.poll() is not None for p in children)))
        out=HERE/'service-error-results'/str(time.time_ns());out.mkdir(parents=True)
        (out/'RESULT.json').write_text(json.dumps(dict(passed=True,cases=results),indent=2),encoding='utf-8')
        print('Results: '+str(out))
    finally:subprocess.Popen=original;service.Service.READY_TIMEOUT=timeout
if __name__=='__main__':main()
