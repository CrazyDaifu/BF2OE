"""Both current binary worker lanes in one artificial host with 512 cluster rows."""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import time
import run

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('joint_long_actual_coverage',HERE/'coverage.py')
coverage=importlib.util.module_from_spec(spec);spec.loader.exec_module(coverage)


def main():
    p=argparse.ArgumentParser();p.add_argument('mode',choices=('normal','grow'));args=p.parse_args()
    out=HERE/'long-results'/f'{time.time_ns()}-{args.mode}';out.mkdir(parents=True)
    host=None;initial=run.identity()
    try:
        host=subprocess.Popen([str(HERE/'fixture_joint_long.exe'),(out/'host.json').as_posix(),'10',args.mode],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        first=host.stdout.readline()
        if not first:raise RuntimeError('long host initialization: '+host.stderr.read())
        run.save(out/'HOST.json',json.loads(first))
        config=run.preflight(fixture=out/'HOST.json');config.update(seconds=2,identity=initial)
        session=out/'session';summary=run.execute(session,config)
        assert summary['passed'] and summary['both_lanes_adopted'],summary
        assert summary['restore_free']==dict(local=True,cluster=True) and summary['worker_threads']==4,summary
        assert summary['formal_overlap_seconds']>=1.8,summary
        assert host.poll() is None,'artificial target ended before restoration'
        run.preflight(fixture=out/'HOST.json')
        report=coverage.summarize(session,summary);run.save(out/'COVERAGE.json',report)
        local,cluster=report['lanes']['local'],report['lanes']['cluster']
        rare=cluster['rare_coverage']
        assert local['adopted']>0 and cluster['adopted']>=5,report
        assert cluster['maximum_reply_or_publication_nodes']==512,report
        assert rare['long_path_adopted_over_201']==cluster['adopted'],report
        assert rare['maximum_validation_words']>6000 and rare['packets_over_old_6000_word_capacity']>=cluster['adopted'],report
        for lane in report['lanes'].values():
            assert lane['adopted']==lane['output_verified']==lane['released']
            assert lane['publisher_transport']['protocol']=='PWB2'
            assert lane['publisher_transport']['proof_original_bytes']>0
            assert lane['proof_wire_fraction_of_old_hex_payload']<.6
            assert all(code==0 for code in lane['worker_exit_codes']) and not lane['worker_cleanup_errors']
        allocations=[run.read(p) for p in session.glob('**/ALLOCATED.json')]
        assert allocations and all(a['allocation_base']>=0x80000000 for a in allocations)
        stdout,stderr=host.communicate(timeout=15);assert host.returncode==0,(host.returncode,stdout,stderr)
        actual={lane:run.read(out/f'host.json.{lane}.json') for lane in ('local','cluster')}
        assert not any(actual['local'][k] for k in ('wrong_gp','wrong_fp','wrong_pc','wrong_args','wrong_state')),actual
        assert actual['cluster']['node_count']==512 and actual['cluster']['wrong_fp']==0
        assert actual['cluster']['adopted_cycles']==cluster['adopted'],actual
        assert initial==run.identity(),'execution identity changed during native test'
        run.save(out/'RESULT.json',dict(passed=True,mode=args.mode,identity=initial,summary=summary,coverage=report,
            actual=actual,high_address_passed=True,
            scope='Artificial same-process/same-image concurrent local and 512-cluster actual native output/release. No BF2 or performance acceptance.'))
        print(json.dumps(dict(passed=True,out=str(out),local=local['adopted'],cluster=cluster['adopted'],nodes=512),ensure_ascii=False))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)))
        raise
    finally:
        if host is not None and host.poll() is None:
            try:host.communicate(timeout=15)
            except subprocess.TimeoutExpired:host.terminate();host.wait(timeout=3)

if __name__=='__main__':main()
