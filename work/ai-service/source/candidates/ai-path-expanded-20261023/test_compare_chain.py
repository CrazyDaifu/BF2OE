"""Two real capture/restore phases against one artificial process; no BF2."""
import json
from pathlib import Path
import subprocess
import sys
import time
import run
from compare_modes import compare

HERE=Path(__file__).resolve().parent


def main():
    out=HERE/'comparison-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    host=None;services={}
    try:
        host=subprocess.Popen([str(HERE/'fixture_consumer.exe'),str(out/'host.json'),'12'],
            stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8')
        m=json.loads(host.stdout.readline());run.save(out/'HOST_METADATA.json',m)
        with run.native.helper.ProcessReader(m['pid']) as reader:
            for mode in ('native','offload'):
                phase=out/mode;phase.mkdir()
                specs=([(m['tree'],2,m['rows'],m['neighbors'],m['costobject'])] if mode=='native'
                    else run.specs_from_prepared(out/'native',m['pid'],reader.creation_ticks))
                snapshot=run.snapshot(m['pid'],reader.creation_ticks,specs,phase/'before')
                maps=run.prepare_maps(phase/'before',snapshot);clock=run.Clock();services={}
                if mode=='offload':
                    for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph'],2,g['generation'],clock)
                command=[sys.executable,'-X','utf8','-B',str(HERE/'fixture_capture_child.py'),str(phase/'capture'),
                    str(out/'HOST_METADATA.json'),'3']
                _,_,summary=run.live_phase(m['pid'],3,phase,maps,services,clock,reader,command,mode)
                assert summary['reader_state']['final_drained_before_done']
                assert summary['stream_verification']['disk_not_seen_live']==0
                if mode=='native':assert summary['adoption']['adopted']==0
                else:assert summary['adoption']['adopted']>=20
            result=compare(out/'native',out/'offload',out)
            assert result['same_game_process'] and result['game_core_equivalent_difference'] is not None
        stdout,stderr=host.communicate(timeout=15)
        assert host.returncode==0,(stdout,stderr)
        report=run.read(out/'host.json')
        assert all(v==0 for k,v in report.items() if k.startswith('wrong_'))
        run.save(out/'RESULT.json',dict(passed=True,candidate_identity=run.native.identity(),comparison=result,
            host=report,scope='Same artificial process, native then offload capture/restore and CPU comparison. No game or performance acceptance.'))
        print('Results: '+str(out))
    finally:
        for service in services.values():
            if not service.closed:service.finish()
        if host is not None and host.poll() is None:host.terminate();host.wait(timeout=3)


if __name__=='__main__':main()
