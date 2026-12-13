"""Real small JSON/receiver evidence tests with a synthetic clock; no game."""
import hashlib
import json
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import patch

import monitoring
from identity_component import create_session_identity,session_nonce
from telemetry_component import LaneTelemetry


class Clock:
    def __init__(self): self.value=100_000_000_000
    def __call__(self): return self.value/1e9
    def ns(self): return self.value
    def step(self): self.value+=1_000_000_000


class RateEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.directory=tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.path=Path(self.directory.name)/'telemetry'
        self.clock=Clock()
        consumer=monitoring.RateConsumer
        self.patch=patch('monitoring.RateConsumer',side_effect=lambda:consumer(clock_ns=self.clock.ns))
        self.patch.start();self.addCleanup(self.patch.stop)
        self.stats,self.lanes=self.producer(10)

    def producer(self,count):
        cfg=dict(pid=1234,creation_ticks=134372754970678666)
        cfg.update(create_session_identity(cfg['pid'],cfg['creation_ticks']))
        args=dict(pid=cfg['pid'],creation_ticks=cfg['creation_ticks'],
                  nonce=session_nonce(cfg),clock=self.clock)
        stats=monitoring.SessionTelemetry(self.path,**args)
        lanes={name:LaneTelemetry(self.path,lane=name,**args) for name in ('local','cluster')}
        self.lane_update(lanes,count)
        stats.transition('running',reason='synthetic_ready')
        self.assertIsNone(stats.monitor_error)
        return stats,lanes

    @staticmethod
    def read(path):return json.loads(path.read_text(encoding='utf-8'))

    @staticmethod
    def lane_update(lanes,count):
        for writer in lanes.values():
            counters={} if count is None else dict(dispatched=count)
            result=writer.emit_due(lambda:dict(counters=counters,transport={},rejections={},
                workers=dict(liveThreads=2,pendingBatches=0),missedRingEvents=0),force=True)
            assert result.written and not result.error,result

    def advance(self,count):
        self.clock.step()
        self.lane_update(self.lanes,count)
        result=self.stats.emit_due()
        self.assertTrue(result.written)
        return self.read(self.stats.monitor_path)

    def test_positive_zero_and_final_null_retain_latest_numeric_sample(self):
        positive=self.advance(13)
        self.assertEqual(positive['receiver']['ratesPerSecond']['local']['dispatched'],3)
        self.assertEqual(positive['rateEvidence']['validRateIntervals'],1)
        self.assertEqual(positive['rateEvidence']['lastValidSample']['ratesPerSecond']['local']['dispatched'],3)
        sample=positive['rateEvidence']['lastValidSample']
        witness=sample['counterWitness']
        self.assertEqual(witness['lanes']['local'],dict(section='lanes',metric='dispatched',previous=10,current=13))
        seconds=(int(sample['monotonicNs'])-int(witness['previousMonotonicNs']))/1e9
        self.assertEqual((13-10)/seconds,sample['ratesPerSecond']['local']['dispatched'])
        zero=self.advance(13)
        self.assertEqual(zero['receiver']['ratesPerSecond']['local']['dispatched'],0)
        self.assertEqual(zero['rateEvidence']['validRateIntervals'],2)
        retained=zero['rateEvidence']['lastValidSample']
        witness=retained['counterWitness']['lanes']['local']
        self.assertEqual(witness['previous'],witness['current'])
        self.stats.transition('stopping',reason='synthetic_stop')
        receipts={lane:dict(pids=[10],exit_codes=[0],errors=[]) for lane in ('local','cluster')}
        self.stats.finalize(reason='synthetic_stopped',worker_exit=receipts,
                            cleanup_confirmed=dict(local=True,cluster=True))
        final=self.read(self.stats.monitor_path)
        evidence=self.read(self.stats.rate_evidence_path)
        self.assertEqual(final['state'],'stopped')
        self.assertEqual(final['receiver']['resetReason'],'same_timestamp')
        self.assertIsNone(final['receiver']['ratesPerSecond']['local']['dispatched'])
        self.assertEqual(final['rateEvidence']['validRateIntervals'],2)
        self.assertEqual(final['rateEvidence']['lastValidSample'],retained)
        self.assertEqual(evidence['lastValidSample'],retained)
        self.assertLess(retained['sequence'],final['sequence'])
        self.assertEqual(retained['sessionId'],final['sessionId'])
        self.assertEqual(retained['process'],final['process'])
        self.assertEqual(int(retained['expiresMonotonicNs'])-int(retained['monotonicNs']),2_500_000_000)
        self.assertLessEqual(len(json.dumps(retained).encode()),monitoring.SAMPLE_LIMIT)
        self.assertLessEqual(self.stats.rate_evidence_path.stat().st_size,monitoring.EVIDENCE_LIMIT)

    def test_null_only_intervals_do_not_count_or_invent_zero(self):
        stats,lanes=self.producer(None)
        self.stats,self.lanes=stats,lanes
        unknown=self.advance(None)
        self.assertIsNotNone(unknown['receiver']['intervalSeconds'])
        self.assertEqual(unknown['rateEvidence']['validRateIntervals'],0)
        self.assertIsNone(unknown['rateEvidence']['lastValidSample'])
        still_unknown=self.advance(7)
        self.assertIsNone(still_unknown['receiver']['ratesPerSecond']['local']['dispatched'])
        self.assertEqual(still_unknown['rateEvidence']['validRateIntervals'],0)
        measured_zero=self.advance(7)
        self.assertEqual(measured_zero['rateEvidence']['validRateIntervals'],1)
        self.assertEqual(measured_zero['rateEvidence']['lastValidSample']['ratesPerSecond']['local']['dispatched'],0)

    def test_evidence_write_failure_is_visible_and_keeps_previous_file(self):
        before=self.stats.rate_evidence_path.read_bytes()
        replace=monitoring.os.replace
        def fail_evidence(source,destination):
            if Path(destination)==self.stats.rate_evidence_path:raise PermissionError('synthetic evidence handle')
            return replace(source,destination)
        with patch('monitoring.os.replace',side_effect=fail_evidence):
            view=self.advance(13)
        self.assertIn('PermissionError',self.stats.monitor_error)
        self.assertIn('synthetic evidence handle',self.stats.rate_evidence_error)
        self.assertEqual(view['rateEvidence']['errorCount'],1)
        self.assertIn('PermissionError',view['rateEvidence']['error'])
        self.assertEqual(self.stats.rate_evidence_path.read_bytes(),before)
        recovered=self.advance(14)
        self.assertIsNone(self.stats.monitor_error)
        self.assertIsNone(recovered['rateEvidence']['error'])
        self.assertEqual(recovered['rateEvidence']['errorCount'],1)
        self.assertEqual(self.read(self.stats.rate_evidence_path)['errorCount'],1)

    def test_monitor_write_failure_remains_visible_and_does_not_erase_evidence(self):
        before=self.stats.monitor_path.read_bytes()
        replace=monitoring.os.replace
        def fail_monitor(source,destination):
            if Path(destination)==self.stats.monitor_path:raise PermissionError('synthetic monitor handle')
            return replace(source,destination)
        with patch('monitoring.os.replace',side_effect=fail_monitor):
            self.advance(13)
        self.assertIn('PermissionError',self.stats.monitor_error)
        self.assertEqual(self.stats.monitor_path.read_bytes(),before)
        self.assertEqual(self.read(self.stats.rate_evidence_path)['validRateIntervals'],1)
        retained=self.stats.last_valid_rate_sample
        self.stats.transition('stopping',reason='same_tick_after_write_failure')
        self.assertIsNone(self.stats.monitor_error)
        self.assertEqual(self.read(self.stats.monitor_path)['rateEvidence']['lastValidSample'],retained)

    def test_restart_new_session_resets_counts_and_evidence_even_in_same_folder(self):
        old=self.advance(13)
        self.assertEqual(old['rateEvidence']['validRateIntervals'],1)
        old_id=old['sessionId']
        newer,lanes=self.producer(0)
        view=self.read(newer.monitor_path)
        evidence=self.read(newer.rate_evidence_path)
        self.assertNotEqual(view['sessionId'],old_id)
        self.assertEqual(view['rateEvidence']['validRateIntervals'],0)
        self.assertIsNone(view['rateEvidence']['lastValidSample'])
        self.assertEqual(evidence['sessionId'],view['sessionId'])
        self.assertEqual(evidence['validRateIntervals'],0)
        self.assertIsNone(evidence['lastValidSample'])

    def test_uint64_decimal_export_and_overflow_do_not_wrap(self):
        self.stats.valid_rate_intervals=2**53
        view=self.advance(13)
        self.assertEqual(view['rateEvidence']['validRateIntervals'],str(2**53+1))
        self.stats.valid_rate_intervals=monitoring.UINT64_MAX
        view=self.advance(14)
        self.assertIn('counter overflow',self.stats.monitor_error)
        self.assertEqual(self.stats.valid_rate_intervals,monitoring.UINT64_MAX)
        self.assertEqual(view['rateEvidence']['validRateIntervals'],str(monitoring.UINT64_MAX))
        self.assertIn('counter overflow',view['rateEvidence']['error'])

    def test_not_due_does_not_increment_or_rewrite_evidence(self):
        self.advance(13)
        before=self.stats.rate_evidence_path.read_bytes()
        writes=self.stats.monitor_writes
        for _ in range(10):self.assertFalse(self.stats.emit_due().written)
        self.assertEqual(self.stats.monitor_writes,writes)
        self.assertEqual(self.stats.valid_rate_intervals,1)
        self.assertEqual(self.stats.rate_evidence_path.read_bytes(),before)

    def test_full_rate_sample_prefers_success_counter_and_stays_bounded(self):
        names=('requestsObserved','dispatched','replies','published','successAdopted',
            'successOutput','successReleased','terminalAdopted','terminalConsumed',
            'terminalReleased','successfulNodes','slotReuses')
        transport=('engineRemoteReadCalls','engineRemoteRequestedBytes','controllerSharedReadCalls',
            'controllerSharedReadBytes','publisherRemoteReadCalls','publisherRemoteWriteCalls',
            'publisherSharedReadBytes','publisherSharedWriteBytes')
        for index in (1,2):
            self.clock.step()
            for writer in self.lanes.values():
                writer.emit_due(lambda:dict(counters={name:2**53+index for name in names},
                    transport={name:2**53+index for name in transport},rejections={},
                    workers=dict(liveThreads=2,pendingBatches=0),missedRingEvents=0),force=True)
            self.stats.emit_due()
        self.assertIsNone(self.stats.monitor_error)
        sample=self.read(self.stats.rate_evidence_path)['lastValidSample']
        witness=sample['counterWitness']['lanes']['local']
        self.assertEqual(witness['metric'],'successAdopted')
        self.assertEqual(witness['previous'],str(2**53+1))
        self.assertEqual(witness['current'],str(2**53+2))
        self.assertEqual(sample['ratesPerSecond']['local']['successAdopted'],1)
        self.assertLessEqual(len(monitoring._encoded(sample,monitoring.SAMPLE_LIMIT)),4096)


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(RateEvidenceTests)
    start=time.perf_counter()
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    here=Path(__file__).resolve().parent
    identity={name:hashlib.sha256((here/name).read_bytes()).hexdigest()
              for name in ('monitoring.py','test_rate_evidence.py')}
    receipt=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,
        failures=len(result.failures),errors=len(result.errors),elapsedSeconds=time.perf_counter()-start,
        identity=identity,scope='Synthetic-clock actual JSON writer/RateConsumer evidence; no game, worker or engine scan.')
    (here/'RATE_EVIDENCE_VALIDATION.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    raise SystemExit(0 if result.wasSuccessful() else 1)
