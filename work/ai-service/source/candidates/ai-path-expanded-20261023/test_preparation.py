"""Replay actual empty warmup failure; no game discovery or attachment."""
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import run

HERE=Path(__file__).resolve().parent


def main():
    source=run.ROOT/'temp/runs/ai-native-path-20261023/1792745730099946400'
    out=HERE/'preparation-results'/str(time.time_ns());out.mkdir(parents=True)
    def copy_capture(name,variant=21):
        folder=out/name;folder.mkdir()
        for f in ('header.bin','events.bin','paths.bin','CLOCK.json','EXPECTATION.json','CAPTURE.json','RESTORE_READBACK.json'):
            shutil.copyfile(source/f,folder/f)
        header=bytearray((folder/'header.bin').read_bytes());struct.pack_into('<I',header,32,variant)
        (folder/'header.bin').write_bytes(header);return folder
    empty=copy_capture('empty')
    command=[sys.executable,'-X','utf8','-B',str(HERE/'warmup.py'),'--analyze',str(empty)]
    result=subprocess.run(command,capture_output=True,text=True,encoding='utf-8')
    assert result.returncode==0,(result.stdout,result.stderr)
    assert run.read(empty/'REQUESTS.json')==[] and run.read(empty/'ANALYSIS.json')['logical_events']==0
    current=copy_capture('empty_current',25)
    assert run.native.analyze(current)['logical_events']==0
    corrupt=copy_capture('corrupt')
    header=bytearray((corrupt/'header.bin').read_bytes());struct.pack_into('<I',header,16,2)
    (corrupt/'header.bin').write_bytes(header)
    bad=subprocess.run(command[:-1]+[str(corrupt)],capture_output=True,text=True,encoding='utf-8')
    assert bad.returncode!=0 and 'inconsistent empty preparation buffers' in bad.stderr
    ready=out/'ready';ready.mkdir()
    for name in ('CAPTURE.json','RESTORE_READBACK.json'):shutil.copyfile(empty/name,ready/name)
    run.save(ready/'REQUESTS.json',[dict(inputs_seen=True,selected_geometry=dict(polygon_count=2))])
    attempts=[]
    def capture(pid,seconds,destination):attempts.append(seconds);return empty if len(attempts)==1 else ready
    assert run.prepare_requests(1,out,capture)==ready and attempts==[8,6]
    exhausted=[]
    def always_empty(pid,seconds,destination):exhausted.append(seconds);return empty
    try:run.prepare_requests(1,out,always_empty)
    except RuntimeError as exc:assert '尚未进入正式采集' in str(exc)
    else:raise AssertionError('empty preparation must stop before active capture')
    assert exhausted==[8,6]
    snap=out/'prepared/before';snap.mkdir(parents=True)
    run.save(snap/'SNAPSHOT.json',dict(pid=1,creation_ticks=2,maps=[dict(tree=3,cost_object=4,
        counts=dict(polygons=5),polygon_array=6,neighbor_array=7)]))
    assert run.specs_from_prepared(snap.parent,1,2)==[(3,5,6,7,4)]
    for pid,ticks in ((2,2),(1,3)):
        try:run.specs_from_prepared(snap.parent,pid,ticks)
        except ValueError:pass
        else:raise AssertionError('different process instance accepted')
    run.save(out/'RESULT.json',dict(passed=True,source=str(source),empty_actual_capture_replayed=True,
        corrupt_counter_rejected=True,empty_then_ready=True,bounded_empty_stop=True,foreign_process_rejected=True,
        scope='Saved buffers and injected preparation results only. No BF2 access.'))
    print('Results: '+str(out))


if __name__=='__main__':main()
