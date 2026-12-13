"""Artificial mapped-V022 512-node adoption and compact-validation boundary gates."""
from pathlib import Path
import argparse
import json
import subprocess
import struct
import time
import run

HERE=Path(__file__).resolve().parent


def main():
    p=argparse.ArgumentParser();p.add_argument('--nodes',type=int,default=512)
    p.add_argument('--case',default='normal');p.add_argument('--mode',default='normal')
    p.add_argument('--precision',default='3');p.add_argument('--extra',default='1')
    a=p.parse_args();out=HERE/'compute-results'/f'{time.time_ns()}-{a.case}-{a.nodes}-{a.mode}';out.mkdir(parents=True)
    host=None;services={};mutations=0;original=run.Connection.call
    def call(connection,op,slot=0,cookie=0,packet=b'',**kw):
        nonlocal mutations
        if op==1:
            b=bytearray(packet)
            if a.case=='over_nodes':struct.pack_into('<I',b,44,513)
            elif a.case=='changed_word':struct.pack_into('<I',b,264,struct.unpack_from('<I',b,264)[0]^1)
            elif a.case=='bad_parent':struct.pack_into('<I',b,run.payload.NODES+28+8,0)
            elif a.case=='zero_block':struct.pack_into('<I',b,260,0)
            elif a.case=='range_overflow':struct.pack_into('<2I',b,256,0xFFFFFFFC,2)
            elif a.case=='bytes_overflow':struct.pack_into('<I',b,88,run.payload.CHECK_BYTES+4)
            elif a.case=='word_overflow':struct.pack_into('<I',b,56,run.payload.MAX_CHECKS+1)
            elif a.case=='word_mismatch':struct.pack_into('<I',b,56,struct.unpack_from('<I',b,56)[0]+1)
            elif a.case=='truncated_stream':struct.pack_into('<I',b,88,struct.unpack_from('<I',b,88)[0]-4)
            elif a.case!='normal':raise ValueError(a.case)
            if a.case!='normal':mutations+=1
            packet=bytes(b)
        return original(connection,op,slot,cookie,packet,**kw)
    try:
        run.Connection.call=call
        host=subprocess.Popen([str(HERE/'fixture_cluster.exe'),str(out/'host.json'),'5',a.mode,a.precision,a.extra,'normal',str(a.nodes)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        first=host.stdout.readline()
        if not first:raise RuntimeError('fixture start failed: '+host.stderr.read())
        m=json.loads(first);m['aidll_base']=m['module_base'];run.save(out/'HOST.json',m)
        with run.observe.helper.ProcessReader(m['pid']) as reader:
            assert reader.creation_ticks==m['creation_ticks']
            spec=(m['tree'],m['graph'],0,m['cluster_count'],m['cluster_ptr'],m['portal_count'],m['portal_ptr'],0)
            snap=run.snapshot(m['pid'],reader.creation_ticks,[spec],out/'before');maps=run.prepare_graphs(out/'before',snap)
            for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph_file'],2,g['generation'],run.Clock())
            tracker,s=run.phase(m,reader,2,out/'capture',maps,services)
            assert s['restore_free_readback'] and not s['reader_state']['missed'],s
            allocations=run.read(out/'capture/ALLOCATED.json');assert allocations['allocation_base']>=0x80000000,allocations
            checks=[]
            for proof in (out/'capture').glob('proof-*.bin'):
                raw=proof.read_bytes();d=run.mailbox.decode(raw)
                if a.case=='normal':
                    decoded=run.mailbox.decode_checks(raw);assert len(decoded)==d['check_count']
                checks.append(dict(words=d['check_count'],encoded_bytes=d['check_bytes'],old_pair_bytes=d['check_count']*8))
            if a.case=='normal':
                assert s['passed'] and s['adopted']>=5,s
                assert s['adopted']==s['output_verified']==s['released'],s
                assert s['adopted_nodes']==s['adopted']*a.nodes,s
                assert all(run.mailbox.decode(p.read_bytes())['output_count']==a.nodes for p in (out/'capture').glob('proof-*.bin'))
                if a.nodes>=512:assert max(c['words'] for c in checks)>6000
            else:
                assert not s['passed'] and s['adopted']==0 and mutations>0,s
            assert checks
        stdout,stderr=host.communicate(timeout=8);assert host.returncode==0,(host.returncode,stdout,stderr)
        h=run.read(out/'host.json');assert h['wrong_fp']==0 and h['adopted_cycles']==s['adopted'],h
        for service in services.values():service.finish()
        run.save(out/'RESULT.json',dict(passed=True,case=a.case,nodes=a.nodes,mode=a.mode,precision=a.precision,extra=a.extra,candidate_identity=run.observe.identity(),summary=s,checks=checks,host=h,
            scope='Artificial native V022 B33E0/DA550 output/release; helpers bounded, no game or native frontier equivalence.'))
        print(json.dumps(dict(passed=True,out=str(out),nodes=a.nodes,adopted=s['adopted'],max_checks=max(c['words'] for c in checks))))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(error=str(exc),type=type(exc).__name__))
        raise
    finally:
        run.Connection.call=original
        for service in services.values():
            if not service.closed:service.finish()
        if host is not None and host.poll() is None:host.terminate();host.wait(timeout=3)

if __name__=='__main__':main()
