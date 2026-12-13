"""Real artificial host/snapshot/owner error cleanup. Never discovers BF2."""
from pathlib import Path
import json
import os
import queue
import struct
import subprocess
import sys
import time
import run

HERE=Path(__file__).resolve().parent


def one(case,out):
    out.mkdir(parents=True)
    host=subprocess.Popen([str(HERE/'fixture_cluster.exe'),str(out/'host.json'),'5','normal'],
                          stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    services={};original_connection=run.Connection;original_popen=subprocess.Popen
    injected=False
    try:
        m=json.loads(host.stdout.readline());m['aidll_base']=m['module_base'];run.save(out/'HOST.json',m)
        with run.observe.helper.ProcessReader(m['pid']) as reader:
            spec=(m['tree'],m['graph'],0,m['cluster_count'],m['cluster_ptr'],m['portal_count'],m['portal_ptr'],0)
            snap=run.snapshot(m['pid'],reader.creation_ticks,[spec],out/'before')
            maps=run.prepare_graphs(out/'before',snap);clock=run.Clock()
            for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph_file'],2,g['generation'],clock)
            marker='injected '+case
            if case=='constructor_failure':
                def bad_constructor(*args,**kwargs):
                    nonlocal injected
                    injected=True
                    raise RuntimeError(marker)
                run.Connection=bad_constructor
                expected=RuntimeError;expected_text=marker
            elif case in ('response_mismatch','response_timeout'):
                class FaultConnection(original_connection):
                    def call(self,op,*args,**kwargs):
                        nonlocal injected
                        if op==1 and not injected:
                            injected=True
                            original_get=self.responses.get
                            def wrong_get(*a,**kw):
                                self.responses.get=original_get
                                if case=='response_timeout':raise queue.Empty
                                response=original_get(*a,**kw)
                                response=dict(response);response['op']=999
                                return response
                            self.responses.get=wrong_get
                        return super().call(op,*args,**kwargs)
                run.Connection=FaultConnection
                expected=ValueError if case=='response_mismatch' else TimeoutError
                expected_text='publisher response operation identity mismatch' if case=='response_mismatch' else 'publisher response timeout; private allocation remains pinned'
            elif case=='capture_popen_failure':
                def bad_popen(command,*args,**kwargs):
                    nonlocal injected
                    if len(command)>1 and command[1]=='--capture':
                        injected=True
                        raise OSError(marker)
                    return original_popen(command,*args,**kwargs)
                subprocess.Popen=bad_popen
                expected=OSError;expected_text=marker
            else:raise ValueError(case)
            began=time.monotonic()
            try:run.phase(m,reader,2,out/'capture',maps,services)
            except BaseException as exc:
                observed=dict(type=type(exc).__name__,error=str(exc))
                assert type(exc) is expected and str(exc)==expected_text,observed
            else:raise AssertionError('injected error did not escape')
            finally:
                run.Connection=original_connection;subprocess.Popen=original_popen
            elapsed=time.monotonic()-began
            assert injected
            assert host.poll() is None,'artificial process died during cleanup'
            for site in run.payload.SITES.values():
                assert reader.read(m['module_base']+site['rva'],len(site['original']))==site['original']
            if case=='capture_popen_failure':
                allocation=run.read(out/'capture/ALLOCATED.json')
                try:remaining=reader.read(allocation['allocation_base'],1)
                except OSError:pass
                else:assert remaining is None,'uninstalled allocation was not freed'
                cleanup=dict(restored=True,freed=True,uninstalled=True)
            else:
                cleanup=run.read(out/'capture/ERROR_CLEANUP.json')
                assert cleanup['restored'] and cleanup['freed'],cleanup
                assert run.read(out/'capture/ERROR.json')==observed
                assert run.read(out/'capture/CAPTURE.json')['elapsed_seconds']<2,'early error did not request early stop'
            for s in services.values():s.finish()
        stdout,stderr=host.communicate(timeout=8)
        assert host.returncode==0,(host.returncode,stdout,stderr)
        host_report=run.read(out/'host.json')
        assert all(value==0 for key,value in host_report.items() if key.startswith('wrong_')),host_report
        result=dict(passed=True,case=case,injected=injected,error=observed,elapsed_seconds=elapsed,
                    cleanup=cleanup,host_alive_after_cleanup=True,host=host_report,
                    candidate_identity=run.observe.identity(),scope='Artificial host only; actual snapshot/capture/publisher/restore/free, injected transport errors. No BF2.')
        run.save(out/'RESULT.json',result)
        print(json.dumps(dict(case=case,passed=True,out=str(out)),ensure_ascii=False),flush=True)
        return result
    finally:
        run.Connection=original_connection;subprocess.Popen=original_popen
        for s in services.values():
            if not s.closed:s.finish()
        if host.poll() is None:host.terminate();host.wait(timeout=3)


def main():
    out=HERE/'controller-error-results'/f'{time.time_ns()}-{os.getpid()}'
    out.mkdir(parents=True)
    cases=sys.argv[1:] or ('constructor_failure','response_mismatch','response_timeout','capture_popen_failure')
    results=[one(case,out/case) for case in cases]
    run.save(out/'RESULT.json',dict(passed=True,cases=results,candidate_identity=run.observe.identity()))
    print('Results: '+str(out),flush=True)


if __name__=='__main__':main()
