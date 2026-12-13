"""Artificial local controller failures with actual owner/publisher/restore. No BF2 discovery."""
from pathlib import Path
import json
import os
import queue
import subprocess
import sys
import time
import run
import publisher

HERE=Path(__file__).resolve().parent
BASE=HERE.parent/'ai-path-expanded-20261023'
run.native.NATIVE=HERE.parent/'ai-joint-offload-20261023/local/observer_timed.exe'

def one(case,out):
    out.mkdir(parents=True)
    host=subprocess.Popen([str(BASE/'fixture_consumer.exe'),str(out/'host.json'),'5','normal'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    services={};original_connection=publisher.Connection;original_popen=subprocess.Popen
    injected=False
    try:
        m=json.loads(host.stdout.readline());run.save(out/'HOST.json',m)
        with run.native.helper.ProcessReader(m['pid']) as reader:
            specs=[(m['tree'],m.get('polygon_count',2),m['rows'],m['neighbors'],m['costobject'])]
            snap=run.snapshot(m['pid'],reader.creation_ticks,specs,out/'before')
            maps=run.prepare_maps(out/'before',snap);clock=run.Clock()
            for key,g in maps.items():services[key]=run.Service(BASE/'worker.exe',g['graph'],2,g['generation'],clock)
            marker='injected '+case
            if case=='constructor_failure':
                def bad_constructor(*args,**kwargs):
                    nonlocal injected
                    injected=True;raise RuntimeError(marker)
                publisher.Connection=bad_constructor;expected=RuntimeError;expected_text=marker
            elif case in ('response_mismatch','response_timeout'):
                class FaultConnection(original_connection):
                    def call(self,op,*args,**kwargs):
                        nonlocal injected
                        if op==1 and not injected:
                            injected=True;original_get=self.responses.get
                            def wrong_get(*a,**kw):
                                self.responses.get=original_get
                                if case=='response_timeout':raise queue.Empty
                                response=dict(original_get(*a,**kw));response['op']=999
                                return response
                            self.responses.get=wrong_get
                        return super().call(op,*args,**kwargs)
                publisher.Connection=FaultConnection
                expected=ValueError if case=='response_mismatch' else TimeoutError
                expected_text='publisher response operation identity mismatch' if case=='response_mismatch' else 'publisher response timeout; private allocation remains pinned'
            elif case=='publisher_popen_failure':
                def bad_popen(command,*args,**kwargs):
                    nonlocal injected
                    if len(command)>1 and command[1]=='--publisher-service':
                        injected=True;raise OSError(marker)
                    return original_popen(command,*args,**kwargs)
                subprocess.Popen=bad_popen;expected=OSError;expected_text=marker
            else:raise ValueError(case)
            command=[sys.executable,'-X','utf8','-B',str(HERE/'fixture_capture_child.py'),str(out/'capture'),str(out/'HOST.json'),'3']
            began=time.monotonic()
            try:run.live_phase(m['pid'],3,out,maps,services,clock,reader,command)
            except BaseException as exc:
                observed=dict(type=type(exc).__name__,error=str(exc))
                assert type(exc) is expected and str(exc)==expected_text,observed
            else:raise AssertionError('injected error did not escape')
            finally:publisher.Connection=original_connection;subprocess.Popen=original_popen
            assert injected
            elapsed=time.monotonic()-began
            assert host.poll() is None,'artificial process died during cleanup'
            payload=run.load('error_payload',BASE/'payload.py')
            for site in payload.SITES.values():
                assert reader.read(m['module_base']+site['rva'],len(site['original']))==site['original']
            cleanup=run.read(out/'ERROR_CLEANUP.json')
            assert cleanup['restored'] and cleanup['freed'],cleanup
            assert run.read(out/'ERROR_STOP.json')['requested']
            assert cleanup['elapsed_seconds']<2,'error did not request early stop'
            assert run.read(out/'ERROR.json')==observed
            for s in services.values():s.finish()
        stdout,stderr=host.communicate(timeout=8)
        assert host.returncode==0,(host.returncode,stdout,stderr)
        report=run.read(out/'host.json')
        assert all(v==0 for k,v in report.items() if k.startswith('wrong_')),report
        result=dict(passed=True,case=case,error=observed,elapsed_seconds=elapsed,cleanup=cleanup,host=report,host_alive_after_cleanup=True,
            scope='Artificial host only. Actual owned snapshot, worker, native publisher/capture/restore. Injected transport faults; no BF2.')
        run.save(out/'RESULT.json',result);print(json.dumps(dict(case=case,passed=True,out=str(out))),flush=True)
        return result
    finally:
        publisher.Connection=original_connection;subprocess.Popen=original_popen
        for s in services.values():
            if not s.closed:s.finish()
        if host.poll() is None:host.terminate();host.wait(timeout=3)

def main():
    out=HERE/'controller-error-results'/f'{time.time_ns()}-{os.getpid()}'
    results=[one(case,out/case) for case in (sys.argv[1:] or ['constructor_failure','response_mismatch','response_timeout','publisher_popen_failure'])]
    run.save(out/'RESULT.json',dict(passed=True,cases=results));print('Results: '+str(out),flush=True)

if __name__=='__main__':main()
