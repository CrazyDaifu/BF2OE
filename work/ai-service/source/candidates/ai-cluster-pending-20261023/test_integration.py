"""Artificial host -> frozen owned snapshot -> worker -> cluster native consumer."""
from pathlib import Path
import json
import os
import struct
import subprocess
import sys
import time
import run

HERE=Path(__file__).resolve().parent
def main():
    out=HERE/'integration-results'/f'{time.time_ns()}-{os.getpid()}';out.mkdir(parents=True)
    host=None;services={}
    case=sys.argv[1] if len(sys.argv)>1 else 'normal'
    original=run.Connection.call
    mutation_count=0;calls=0;forced=False
    def call(connection,op,slot=0,cookie=0,packet=b'',**kw):
        nonlocal mutation_count,calls,forced
        if op==1 and case=='stop_race':
            calls+=1
            if calls==10:
                a=run.read(out/'capture/ALLOCATED.json');until=time.monotonic()+5
                while not struct.unpack('<I',reader.read(a['allocation_base']+0x4C,4))[0]:
                    if time.monotonic()>until:raise TimeoutError('artificial cluster stop race')
                    time.sleep(.001)
                forced=True
        if op==1 and case not in ('normal','native','grow','empty','stop_race'):
            b=bytearray(packet)
            if case=='stale_generation':struct.pack_into('<I',b,16,struct.unpack_from('<I',b,16)[0]+2)
            elif case=='changed_word':struct.pack_into('<I',b,260,struct.unpack_from('<I',b,260)[0]^1)
            elif case=='bad_parent':struct.pack_into('<I',b,run.payload.NODES+28+8,0)
            elif case=='wrong_owner':struct.pack_into('<I',b,20,struct.unpack_from('<I',b,20)[0]^1)
            elif case=='over_limit':struct.pack_into('<I',b,44,202)
            else:raise ValueError('unknown artificial mutation')
            packet=bytes(b);mutation_count+=1
        return original(connection,op,slot,cookie,packet,**kw)
    try:
        run.Connection.call=call
        host=subprocess.Popen([str(HERE/'fixture_cluster.exe'),str(out/'host.json'),'6',case if case in ('grow','empty') else 'normal'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        m=json.loads(host.stdout.readline());m['aidll_base']=m['module_base'];run.save(out/'HOST.json',m)
        with run.observe.helper.ProcessReader(m['pid']) as reader:
            assert reader.creation_ticks==m['creation_ticks']
            spec=(m['tree'],m['graph'],0,m['cluster_count'],m['cluster_ptr'],m['portal_count'],m['portal_ptr'],0)
            snap=run.snapshot(m['pid'],reader.creation_ticks,[spec],out/'before');maps=run.prepare_graphs(out/'before',snap);clock=run.Clock()
            for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph_file'],2,g['generation'],clock)
            tracker,summary=run.phase(m,reader,3,out/'capture',maps if case!='native' else {},services if case!='native' else {})
            if case in ('normal','grow','empty'):assert summary['adopted']>=20 and summary['output_verified']==summary['adopted']==summary['released'],summary
            elif case=='stop_race':assert forced and summary['adopted']>=8 and summary['published']==9,summary
            elif case=='native':assert summary['published']==summary['adopted']==0
            else:assert mutation_count>=20 and summary['adopted']==summary['output_verified']==summary['released']==0,summary
            assert summary['raw_overlap_identical']>0 and not summary['reader_state']['missed']
            if case in ('normal','grow','empty','stop_race'):
                assert not summary['rejection_reasons'],summary
                resources={p['resource'] for p in run.read(out/'capture/PROOFS.json') if p['adopted']};assert len(resources)==2
            elif case!='native':assert sum(summary['rejection_reasons'].values())>=20
        stdout,stderr=host.communicate(timeout=10);assert host.returncode==0,(stdout,stderr)
        report=run.read(out/'host.json');assert report['adopted_cycles']==summary['adopted'],report
        for s in services.values():s.finish()
        run.save(out/'RESULT.json',dict(passed=True,case=case,mutation_count=mutation_count,candidate_identity=run.observe.identity(),adopted=summary['adopted'],summary=summary,host=report,
            scope='Artificial native request/reset/output/release, bounded frontier/vector helpers. No BF2 acceptance.'))
        print(json.dumps(dict(passed=True,out=str(out),summary=summary),ensure_ascii=False,indent=2))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)))
        if host is not None and host.poll() is not None:
            stdout,stderr=host.communicate();run.save(out/'HOST_ERROR.json',dict(exit=host.returncode,stdout=stdout,stderr=stderr))
        raise
    finally:
        run.Connection.call=original
        for s in services.values():
            if not s.closed:s.finish()
        if host is not None and host.poll() is None:host.terminate();host.wait(timeout=3)
if __name__=='__main__':main()
