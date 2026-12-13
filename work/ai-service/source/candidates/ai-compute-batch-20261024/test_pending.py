"""Controlled artificial B33E0 pending/revisit contracts, never BF2 acceptance."""
from pathlib import Path
import json
import os
import subprocess
import sys
import time
import run

HERE=Path(__file__).resolve().parent

def main():
    case=sys.argv[1] if len(sys.argv)>1 else 'pending_normal'
    allowed={'pending_normal','pending_grow','pending_empty','native','unknown_caller','unprepared_map','cancel_pending','stop_held','worker_failure','identity_fault'}
    if case not in allowed:raise ValueError(case)
    out=HERE/'pending-results'/f'{time.time_ns()}-{os.getpid()}';out.mkdir(parents=True)
    host=None;services={};stopped=False
    original_call=run.Connection.call
    original_drain=run.Service.drain
    def call(connection,op,*args,**kwargs):
        nonlocal stopped
        reply=original_call(connection,op,*args,**kwargs)
        if case=='stop_held' and op==1 and reply['ok'] and not stopped:
            stopped=True;original_call(connection,4)
        return reply
    def drain(service):
        envelopes=original_drain(service)
        if case=='worker_failure':
            for env in envelopes:
                for answer in env['result']['results']:
                    answer['status']='blocked';answer['nodes']=[]
        return envelopes
    try:
        run.Connection.call=call;run.Service.drain=drain
        vector=case.removeprefix('pending_') if case in {'pending_grow','pending_empty'} else 'normal'
        hostcase=case if case in {'unknown_caller','cancel_pending','identity_fault'} else 'normal'
        host=subprocess.Popen([str(HERE/'fixture_cluster.exe'),str(out/'host.json'),'5',vector,'3','0',hostcase],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        metadata=json.loads(host.stdout.readline());metadata['aidll_base']=metadata['module_base'];run.save(out/'HOST.json',metadata)
        with run.observe.helper.ProcessReader(metadata['pid']) as reader:
            assert reader.creation_ticks==metadata['creation_ticks']
            spec=(metadata['tree'],metadata['graph'],0,metadata['cluster_count'],metadata['cluster_ptr'],metadata['portal_count'],metadata['portal_ptr'],0)
            snap=run.snapshot(metadata['pid'],reader.creation_ticks,[spec],out/'before');maps=run.prepare_graphs(out/'before',snap)
            if case not in {'native','unprepared_map'}:
                for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph_file'],2,g['generation'],run.Clock())
            tracker,summary=run.phase(metadata,reader,2,out/'capture',maps if services else {},services)
            assert summary['restore_free_readback'] and not summary['reader_state']['missed'],summary
            if case in {'pending_normal','pending_grow','pending_empty'}:
                assert summary['passed'] and summary['adopted']>=10,summary
                assert summary['adopted']==summary['output_verified']==summary['released'],summary
                assert summary['hold_advance_skips']>0 and summary['held_requests']>=summary['adopted'],summary
            elif case in {'native','unknown_caller','unprepared_map'}:
                assert summary['passed'] and summary['held_requests']==summary['hold_advance_skips']==summary['adopted']==0,summary
            elif case=='cancel_pending':
                assert summary['passed'] and summary['hold_ready_count']>0 and summary['hold_advance_skips']>0 and summary['adopted']==0,summary
            elif case=='worker_failure':
                assert not summary['passed'] and 'unsupported worker result' in summary['abort_reason'] and summary['adopted']==0,summary
                assert summary['capture']['elapsed_seconds']<2,summary
            elif case=='stop_held':
                assert stopped and summary['capture']['elapsed_seconds']<2 and summary['hold_ready_count']>0,summary
            elif case=='identity_fault':
                assert not summary['passed'] and 'identity' in summary['abort_reason'] and summary['adopted']==0,summary
                assert summary['capture']['elapsed_seconds']<2,summary
        stdout,stderr=host.communicate(timeout=8);assert host.returncode==0,(host.returncode,stdout,stderr)
        report=run.read(out/'host.json');assert report['wrong_fp']==0,report
        if case in {'pending_normal','pending_grow','pending_empty'}:assert report['adopted_cycles']==summary['adopted'],report
        run.save(out/'RESULT.json',dict(passed=True,case=case,candidate_identity=run.observe.identity(),summary=summary,host=report,
            scope='Artificial actual B33E0 dispatch/pending and original output/release. First advance immediate; independent subsequent fixture steps rate limited. Not game timing or path equivalence.'))
        print(json.dumps(dict(passed=True,case=case,out=str(out),adopted=summary['adopted'],held=summary['held_requests']),ensure_ascii=False))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(error=str(exc),type=type(exc).__name__))
        if host is not None and host.poll() is not None:
            stdout,stderr=host.communicate();run.save(out/'HOST_ERROR.json',dict(exit=host.returncode,stdout=stdout,stderr=stderr))
        raise
    finally:
        run.Connection.call=original_call;run.Service.drain=original_drain
        for service in services.values():
            if not service.closed:service.finish()
        if host is not None and host.poll() is None:host.terminate();host.wait(timeout=3)

if __name__=='__main__':main()
