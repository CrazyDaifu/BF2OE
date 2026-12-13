"""Optional controller-stage passthrough only; no workers or game access."""
from pathlib import Path
import json
import sys
import tempfile
import unittest

SERVICE=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(SERVICE/'source/candidates/ai-session-telemetry-20261024'))
from session_telemetry import LaneTelemetry,SessionTelemetry
TEMP=SERVICE.parents[1]/'temp/ai-controller-telemetry-r27-20261031'


class ControllerStageTelemetryTests(unittest.TestCase):
    def setUp(self):
        TEMP.mkdir(parents=True,exist_ok=True)
        self.directory=tempfile.TemporaryDirectory(dir=TEMP)
        self.addCleanup(self.directory.cleanup)
        self.clock=[100.0]
        kw=dict(pid=42,creation_ticks=123456789,nonce='stage-test',source_kind='product-live',clock=lambda:self.clock[0])
        self.lanes={name:LaneTelemetry(self.directory.name,lane=name,**kw) for name in ('local','cluster')}
        self.session=SessionTelemetry(self.directory.name,**kw)
        self.stage=dict(schema='controller-thread-stage-sample-v1',unit='cycles',lane='local',enabled=True,reason=None,
            active=False,poll_count=128,sampled_poll_count=2,completed_sampled_polls=2,
            sampling='one poll per 64; no extrapolation',
            stages={'publish':dict(sample_count=2,cpu_cycles=123,wall_ns=456,max_cpu_cycles=100)},scope='calling controller thread only')

    def emit(self,stages=True):
        for name,writer in self.lanes.items():
            sample=dict(counters=dict(dispatched=3))
            if stages:sample['controllerStages']=dict(self.stage,lane=name)
            self.assertTrue(writer.emit_due(lambda:sample,force=True).written)
        self.assertTrue(self.session.emit_due(force=True).written)
        return json.loads(self.session.path.read_text())

    def test_stage_snapshot_survives_producer_and_merger(self):
        value=self.emit()
        self.assertTrue(value['snapshotComplete'])
        for name in self.lanes:
            self.assertEqual(value['lanes'][name]['controllerStages'],dict(self.stage,lane=name))
            self.assertEqual(value['lanes'][name]['counters']['dispatched'],3)

    def test_old_lane_without_optional_stages_stays_complete(self):
        value=self.emit(stages=False)
        self.assertTrue(value['snapshotComplete'])
        self.assertIsNone(value['lanes']['local']['controllerStages'])
        self.assertEqual(value['lanes']['local']['sampleStatus'],'ok')

    def test_stale_or_foreign_lane_never_supplies_valid_stage_detail(self):
        self.emit()
        path=self.lanes['local'].path;original=json.loads(path.read_text())
        foreign=dict(original,sessionId='foreign-session')
        path.write_text(json.dumps(foreign));self.session.emit_due(force=True)
        value=json.loads(self.session.path.read_text())
        self.assertEqual(value['lanes']['local']['sampleStatus'],'identity_mismatch')
        self.assertIsNone(value['lanes']['local']['controllerStages'])
        path.write_text(json.dumps(original));self.clock[0]+=3
        self.session.emit_due(force=True);value=json.loads(self.session.path.read_text())
        self.assertFalse(value['snapshotComplete'])
        self.assertEqual(value['lanes']['local']['sampleStatus'],'stale')
        self.assertIsNone(value['lanes']['local']['controllerStages'])

    def test_optional_timer_disabled_does_not_change_counter_eligibility(self):
        self.stage.update(enabled=False,reason='thread CPU clock unavailable')
        value=self.emit()
        self.assertTrue(value['snapshotComplete'])
        self.assertEqual(value['lanes']['local']['sampleStatus'],'ok')
        self.assertFalse(value['lanes']['local']['controllerStages']['enabled'])
        self.assertEqual(value['lanes']['local']['controllerStages']['reason'],'thread CPU clock unavailable')


if __name__=='__main__':unittest.main(verbosity=2)
