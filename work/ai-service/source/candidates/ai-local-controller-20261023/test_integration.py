"""Actual artificial producer -> owned snapshot -> worker -> publisher -> consumer."""
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import run
import publisher

HERE=Path(__file__).resolve().parent
BASE=HERE.parent/'ai-path-expanded-20261023'
run.native.NATIVE=HERE.parent/'ai-joint-offload-20261023/local/observer_timed.exe'


def main():
    out=HERE/'integration-results'/f'{time.time_ns()}-{os.getpid()}';out.mkdir(parents=True)
    host=None;services={}
    force_stop_race='--stop-race' in sys.argv
    mode='native' if '--native' in sys.argv else 'offload'
    host_mode=sys.argv[sys.argv.index('--host-mode')+1] if '--host-mode' in sys.argv else 'normal'
    original_call=publisher.Connection.call
    race=dict(forced=False,publication_calls=0)
    try:
        host=subprocess.Popen([str(BASE/'fixture_consumer.exe'),str(out/'host.json'),'8',host_mode],stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE,text=True,encoding='utf-8')
        metadata=json.loads(host.stdout.readline());run.save(out/'HOST_METADATA.json',metadata)
        with run.native.helper.ProcessReader(metadata['pid']) as reader:
            assert reader.creation_ticks==metadata['creation_ticks']
            specs=[(metadata['tree'],metadata.get('polygon_count',2),metadata['rows'],metadata['neighbors'],metadata['costobject'])]
            snapshot=run.snapshot(metadata['pid'],reader.creation_ticks,specs,out/'before')
            maps=run.prepare_maps(out/'before',snapshot);clock=run.Clock()
            for key,m in (maps.items() if mode=='offload' else []):services[key]=run.Service(BASE/'worker.exe',m['graph'],2,m['generation'],clock)
            command=[sys.executable,'-X','utf8','-B',str(HERE/'fixture_capture_child.py'),str(out/'capture'),
                     str(out/'HOST_METADATA.json'),'3']
            if force_stop_race:
                def delayed_publish(connection,op,*args,**kwargs):
                    if op==1:
                        race['publication_calls']+=1
                        if race['publication_calls']==10:
                            allocation=run.read(out/'capture/ALLOCATED.json')['allocation_base']
                            until=time.monotonic()+5
                            while not int.from_bytes(reader.read(allocation+0x4c,4),'little'):
                                if time.monotonic()>until:raise TimeoutError('artificial stop-race setup')
                                time.sleep(.001)
                            race['forced']=True
                    return original_call(connection,op,*args,**kwargs)
                publisher.Connection.call=delayed_publish
            capture,tracker,summary=run.live_phase(metadata['pid'],3,out,maps,services,clock,reader,command,mode)
            if mode=='offload':
                assert summary['adoption']['adopted']>=(8 if force_stop_race else 20) and summary['adoption']['output_verified']==summary['adoption']['adopted'],summary['adoption']
                assert summary['adoption']['slot_reuses']>=(6 if force_stop_race else 10) and len(summary['adoption']['per_slot_publications'])>=2,summary['adoption']
                assert summary['counters']['dispatched'] and summary['counters']['replies']
            else:
                assert summary['adoption']['adopted']==summary['counters']['dispatched']==summary['counters']['replies']==0
                assert not any(label.startswith('worker_') for label in summary['process_cpu']['processes'])
            assert summary['process_cpu']['mode']==mode
            assert summary['process_cpu']['processes']['bf2']['elapsed_seconds']>2
            assert summary['stream_verification']['overlap_identical']>0
            assert not summary['reader_state']['missed']
            assert summary['reader_state']['final_drained_before_done']
            assert summary['stream_verification']['disk_not_seen_live']==0
            if force_stop_race:
                assert race['forced']
                assert run.read(out/'PUBLISHER.json')['counters']['publication_raced_stop']==1
        stdout,stderr=host.communicate(timeout=12)
        assert host.returncode==0,(stdout,stderr,run.read(out/'host.json'))
        report=run.read(out/'host.json')
        assert report['adopted_cycles']==summary['adoption']['adopted'],report
        assert all(value==0 for name,value in report.items() if name.startswith('wrong_')),report
        run.save(out/'RESULT.json',dict(passed=True,host_mode=host_mode,candidate_identity=run.native.identity(),summary=summary,host=report,stop_race=race,
            capture=run.read(capture/'CAPTURE.json'),
            scope='Artificial host: real owned snapshot, persistent two-thread worker, actual run.live_phase and Publisher, '
                  'continuous reusable slots, original D9740/D96B0 code with bounded vector-helper substitutes. No BF2 or FPS acceptance.'))
        print(json.dumps(dict(passed=True,results=str(out),adoption=summary['adoption']),ensure_ascii=False,indent=2))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)));raise
    finally:
        publisher.Connection.call=original_call
        for service in services.values():
            if not service.closed:service.finish()
        if host is not None and host.poll() is None:host.terminate();host.wait(timeout=3)


if __name__=='__main__':main()
