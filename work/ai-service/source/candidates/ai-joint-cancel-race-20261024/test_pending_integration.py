"""Real lane JSON and timing categories for the selected pending integration."""
from collections import Counter
import hashlib
import json
from pathlib import Path
from types import SimpleNamespace
import tempfile
from identity_component import create_session_identity,session_nonce
from telemetry_component import LaneTelemetry
from runtime_telemetry import local_sample
from local_review import advance_group

HERE=Path(__file__).resolve().parent
FILES=('test_pending_integration.py','local_review.py','runtime_telemetry.py',
       'telemetry_component.py','telemetry_review.py','local_capture.py','local_runtime.py','lane.py')

def main():
    raw1=dict(w1=1,w2=0)
    assert advance_group(raw1,raw1,dict(async_held=True),True)=='pending'
    assert advance_group(raw1,raw1,dict(async_held=False),False)=='native'
    assert advance_group(raw1,dict(w1=2,w2=0),dict(async_held=True),True)=='adopted'
    assert advance_group(raw1,dict(w1=3,w2=0),dict(async_held=True),True)=='adopted'
    assert advance_group(dict(w1=1,w2=0),dict(w1=1,w2=1),dict(async_held=True),False)=='native'
    held=dict(held_ready=3,held_skip=7,fault_counts=0,actual_held_requests=2,active_held=1)
    tracker=SimpleNamespace(requests={1:{}},counters=Counter(dispatched=1,replies=1),pending_summary=lambda:dict(held))
    publisher=SimpleNamespace(counters=Counter(),slots={},connection=None,rejections={})
    sample=local_sample(tracker,publisher,SimpleNamespace(metrics={}),{},dict(logical_missed=0))
    assert sample['counters']['localHeldReady']==3 and sample['counters']['localHeldSkips']==7
    with tempfile.TemporaryDirectory() as temporary:
        folder=Path(temporary);cfg=dict(pid=1234,creation_ticks=134372875169385782)
        cfg.update(create_session_identity(cfg['pid'],cfg['creation_ticks']))
        writer=LaneTelemetry(folder,pid=cfg['pid'],creation_ticks=cfg['creation_ticks'],nonce=session_nonce(cfg),lane='local')
        assert writer.emit_due(lambda:sample,force=True).written
        value=json.loads((folder/'local.json').read_text(encoding='utf-8'))['counters']
        assert value['localHeldRequests']==2 and value['localActiveHeld']==1 and value['localHeldFaults']==0
        held['active_held']=0
        assert writer.emit_due(lambda:local_sample(tracker,publisher,SimpleNamespace(metrics={}),{},{}),force=True).written
        held['held_skip']=6
        try:writer.emit_due(lambda:local_sample(tracker,publisher,SimpleNamespace(metrics={}),{},{}),force=True)
        except ValueError:pass
        else:raise AssertionError('pending cumulative regression was accepted')
    result=dict(passed=True,identity={n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in FILES},
        checks=['bound raw1 waiting separated from final adoption and native intervals',
                'actual local JSON retains ready/skips/fault/host-held/gauge counters',
                'active gauge may drop, cumulative skip regression rejected'],
        scope='Pure host/actual JSON integration; native and game execution require their separate receipts.')
    (HERE/'PENDING_INTEGRATION_VALIDATION.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,checks=result['checks'])))

if __name__=='__main__':main()
