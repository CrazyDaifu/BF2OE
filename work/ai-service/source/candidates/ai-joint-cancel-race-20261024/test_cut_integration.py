"""Directed checks of terminal accounting and actual telemetry JSON wiring."""
import hashlib
import json
from pathlib import Path
import tempfile
import time
from runtime_telemetry import ClusterCounters
from telemetry_component import LaneTelemetry
from identity_component import create_session_identity,session_nonce
import migration_review

HERE=Path(__file__).resolve().parent
FILES=('test_cut_integration.py','runtime_telemetry.py','telemetry_component.py',
       'telemetry_review.py','migration_review.py','coverage.py','cluster_runtime.py')

def main():
    counts=ClusterCounters()
    base=dict(adopted=1,consumed=0,released=1,terminal_consumed=1,node_count=0,reject_reason=0)
    counts.proof(base|dict(result_kind=0,consumed=1,terminal_consumed=0,node_count=3))
    counts.proof(base|dict(result_kind=1))
    counts.proof(base|dict(result_kind=2))
    counts.proof(base|dict(result_kind=2,adopted=0,reject_reason=20))
    assert counts.counts['successAdopted']==1 and counts.counts['terminalAdopted']==2
    assert counts.counts['cutTerminalAdopted']==counts.counts['disabledGoalAdopted']==1
    assert counts.counts['terminalConsumed']==counts.counts['terminalReleased']==2
    assert counts.rejections['20']==1
    with tempfile.TemporaryDirectory() as temporary:
        cfg=dict(pid=1234,creation_ticks=134372852654504851)
        cfg.update(create_session_identity(cfg['pid'],cfg['creation_ticks']))
        folder=Path(temporary)
        writer=LaneTelemetry(folder,pid=cfg['pid'],creation_ticks=cfg['creation_ticks'],
            nonce=session_nonce(cfg),lane='cluster')
        assert writer.emit_due(lambda:dict(counters=dict(counts.counts),
            workers=dict(liveThreads=2,pendingBatches=0),rejections={},transport={},missedRingEvents=0)).written
        actual=json.loads((folder/'cluster.json').read_text(encoding='utf-8'))
        assert actual['counters']['cutTerminalAdopted']==actual['counters']['disabledGoalAdopted']==1
    r=dict(request_id=1,attempts=[dict(batch=1)],ready_event={},reply=dict(status='unreachable_cut',nodes=[]))
    proof=dict(request_id=1,slot=0,cookie=1,result_kind=2,node_count=0,adopted=1,
        consumed=0,released=1,terminal_consumed=1,state=4,reject_reason=0)
    summary=dict(requests_seen=1,counters=dict(dispatched=1,replies=1),published=1,
        adopted=0,output_verified=0,released=0,terminal_adopted=1,terminal_consumed=1,terminal_released=1)
    report=migration_review._analyze('cluster',[r],[dict(kind=1)],
        [dict(request_id=1,slot=0,cookie=1)],[proof],summary)
    assert report['actual']['terminalAdopted']==1 and report['actual']['successAdopted']==0
    assert report['pathSizes']['adoptedSuccess']['known']==0
    assert report['latestReplyShapeClasses']==dict(supported_finite_terminal_shape=1)
    migration_review._self_test()
    result=dict(passed=True,identity={n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in FILES},
        scope='Actual lane JSON/subtype and migration ledger unit checks, not native/game acceptance.',
        checks=['kind0/1/2 distinct and rejected proof excluded','actual JSON retains new counters',
                'kind2 partitions as zero-node finite failure','existing mixed ledger checks retained'])
    (HERE/'CUT_INTEGRATION_VALIDATION.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(result,ensure_ascii=False))

if __name__=='__main__':main()
