"""Actual JSON writer plus receiver/UUID wiring, without an engine process."""
import json
from pathlib import Path
import time

from identity_component import create_session_identity,session_nonce,new_run_id
from monitoring import SessionTelemetry
from telemetry_component import LaneTelemetry

HERE=Path(__file__).resolve().parent


def read(path):
    return json.loads(path.read_text(encoding='utf-8'))


def main():
    out=HERE/'monitor-fixture-results'/str(time.time_ns())
    out.mkdir(parents=True)
    run_id=new_run_id()
    ids=[]
    for index in (1,2):
        # Same PID, creation, outer run and display round name must still get
        # distinct identities. Lanes only consume the supervisor's identity.
        cfg=dict(pid=1234,creation_ticks=134372723459501163)
        cfg.update(create_session_identity(cfg['pid'],cfg['creation_ticks'],run_id=run_id))
        ids.append(cfg['session_id'])
        folder=out/f'launch-{index}'/'round-1'/'telemetry'
        supervisor=SessionTelemetry(folder,pid=cfg['pid'],creation_ticks=cfg['creation_ticks'],
            nonce=session_nonce(cfg))
        for lane in ('local','cluster'):
            writer=LaneTelemetry(folder,pid=cfg['pid'],creation_ticks=cfg['creation_ticks'],
                nonce=session_nonce(cfg),lane=lane)
            assert writer.emit_due(lambda: dict(counters={},workers=dict(liveThreads=2,pendingBatches=0),
                rejections={},transport={},missedRingEvents=0)).written
        assert supervisor.transition('running',reason='owned_fixture').written
        assert supervisor.monitor_error is None,supervisor.monitor_error
        view=read(supervisor.monitor_path)
        assert view['receiver']['accepted'] and view['sessionId']==cfg['session_id']
        assert view['ratesAreFrameRate'] is False
        assert int(view['expiresMonotonicNs'])>int(view['monotonicNs'])
        assert supervisor.transition('stopping',reason='owned_fixture_stop').written
        receipt={lane:dict(pids=[100+index],exit_codes=[0],errors=[]) for lane in ('local','cluster')}
        assert supervisor.finalize(reason='fixture_finished',worker_exit=receipt,
            cleanup_confirmed=dict(local=True,cluster=True)).written
        assert supervisor.monitor_error is None,supervisor.monitor_error
        final=read(supervisor.monitor_path)
        assert final['state']=='stopped' and final['workerThreads']['live']==0
        assert final['sequence']==read(supervisor.path)['sequence']
        assert final['receiver']['accepted']
    assert ids[0]!=ids[1]
    (out/'RESULT.json').write_text(json.dumps(dict(passed=True,sessions=ids,
        scope='Real small-file writer/receiver and nonce integration; no engine/worker access.'),indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out))))


if __name__=='__main__':
    main()
