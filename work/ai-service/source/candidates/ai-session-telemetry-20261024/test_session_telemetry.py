"""Targeted local tests; no BF2 access, no worker executable, no oracle."""
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

from session_telemetry import LaneTelemetry, SessionTelemetry, sample_workers


class Clock:
    def __init__(self): self.value = 100.0
    def __call__(self): return self.value


class Process:
    pid = 4321
    def __init__(self, code=None): self.code = code
    def poll(self): return self.code


class Service:
    def __init__(self, threads=2, code=None):
        self.process = Process(code)
        self.ready_value = dict(actual_threads=threads)
    def metrics(self):
        return dict(pending_batches=3, sent_batches=8, completed_batches=5,
                    quit_acknowledged=self.process.code == 0)
    def drain(self): raise AssertionError('telemetry must never drain a worker')


class TelemetryTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name)
        self.clock = Clock()
        self.args = dict(pid=1234, creation_ticks=134372619841620743,
                         nonce='one-map-session', clock=self.clock)

    def lane(self, name='local', **extra):
        return LaneTelemetry(self.path, lane=name, **dict(self.args, **extra))

    def session(self): return SessionTelemetry(self.path, **self.args)

    def payload(self, n=1):
        return dict(counters=dict(requestsObserved=n, dispatched=n, replies=n,
            published=n, successAdopted=n, successOutput=n, successReleased=n,
            terminalAdopted=0, terminalConsumed=0, terminalReleased=0,
            successfulNodes=n*4, publishedAwaitingProof=0, slotReuses=max(0, n-1),
            nativeFallbackReturned=2,nativeRetiredUnused=1,nativeSearchBypassed=n,
            inactiveBeforePublish=0,proofRejected=0,planRejected=0,notAdopted=3),
            workers=sample_workers([Service()]), rejections={}, missedRingEvents=0,
            transport=dict(publisherRemoteReadCalls=0, engineRemoteReadCalls=n))

    def read(self): return json.loads((self.path/'AI_TELEMETRY.json').read_bytes())

    def both(self):
        for name in ('local', 'cluster'):
            self.assertTrue(self.lane(name).emit_due(self.payload).written)

    def test_due_gates_factory_and_forced_stage_is_immediate(self):
        lane = self.lane()
        calls = []
        def factory(): calls.append(True); return self.payload()
        self.assertTrue(lane.emit_due(factory).written)
        self.clock.value += .999
        self.assertFalse(lane.emit_due(factory).written)
        self.assertEqual(len(calls), 1)
        self.clock.value += .001
        self.assertTrue(lane.emit_due(factory).written)
        self.assertEqual(len(calls), 2)
        session = self.session()
        session.transition('running', reason='both_actual_joint_start_received')
        self.assertEqual(self.read()['state'], 'running')
        session.transition('stopping', reason='actual_stop_requested')
        self.assertEqual(self.read()['sequence'], 2)

    def test_live_identity_schema_and_worker_snapshot_do_not_drain(self):
        self.both()
        session = self.session()
        session.transition('running', reason='actual_joint_start')
        value = self.read()
        self.assertEqual(value['sourceKind'], 'reference-live')
        self.assertEqual(value['process']['creationTicks'], '134372619841620743')
        self.assertEqual(value['workerThreads'], dict(configured=4, live=4))
        self.assertTrue(value['snapshotComplete'])
        self.assertEqual(value['lanes']['local']['counters']['workerPendingBatches'], 3)
        self.assertEqual(value['transport']['local']['engineRemoteReadCalls'], 1)
        self.assertEqual(value['lanes']['local']['counters']['successReleased'], 1)
        self.assertEqual(value['lanes']['local']['counters']['nativeSearchBypassed'],1)
        self.assertEqual(value['lanes']['local']['counters']['nativeFallbackReturned'],2)
        self.assertEqual(value['lanes']['local']['counters']['notAdopted'],3)

    def test_missing_and_stale_never_invent_zero_or_normal_health(self):
        session = self.session()
        session.transition('preparing', reason='preparing_first_lane')
        value = self.read()
        self.assertFalse(value['snapshotComplete'])
        self.assertIsNone(value['workerThreads']['live'])
        self.assertIsNone(value['lanes']['local']['counters']['successAdopted'])
        self.both()
        self.clock.value += 3
        session.emit_due()
        value = self.read()
        self.assertEqual(value['telemetryHealth'], 'incomplete')
        self.assertEqual(value['lanes']['local']['sampleStatus'], 'stale')
        self.assertIsNone(value['workerThreads']['live'])

    def test_pid_creation_nonce_mismatch_is_rejected(self):
        session = self.session()
        for changed in (dict(pid=1235), dict(creation_ticks=134372619841620744), dict(nonce='next-map')):
            self.lane(**changed).emit_due(self.payload, force=True)
            session.emit_due(force=True)
            value = self.read()
            self.assertEqual(value['lanes']['local']['sampleStatus'], 'identity_mismatch')
            self.assertIsNone(value['lanes']['local']['counters']['published'])

    def test_unknown_counters_stay_null_and_cumulative_cannot_regress(self):
        lane = self.lane()
        lane.emit_due(lambda: dict(counters=dict(successAdopted=2)))
        raw = json.loads(lane.path.read_bytes())
        self.assertIsNone(raw['counters']['successReleased'])
        with self.assertRaisesRegex(ValueError, 'regressed'):
            lane.emit_due(lambda: dict(counters=dict(successAdopted=1)), force=True)
        self.assertEqual(json.loads(lane.path.read_bytes())['counters']['successAdopted'], 2)

    def test_size_limit_and_file_failure_preserve_last_complete_file(self):
        lane = self.lane()
        lane.emit_due(self.payload)
        original = lane.path.read_bytes()
        with self.assertRaisesRegex(ValueError, '64 KiB'):
            lane.emit_due(lambda: dict(rejections={'x'*70000: 1}), force=True)
        self.assertEqual(lane.path.read_bytes(), original)
        with patch('session_telemetry.os.replace', side_effect=PermissionError('reader holds file')):
            result = lane.emit_due(self.payload, force=True)
        self.assertFalse(result.written)
        self.assertIn('PermissionError', result.error)
        self.assertEqual(lane.sequence, 1)
        self.assertEqual(lane.path.read_bytes(), original)

    def test_atomic_replacement_concurrent_reader_sees_complete_json(self):
        lane = self.lane()
        lane.emit_due(self.payload)
        errors = []
        ended = threading.Event()
        def reader():
            while not ended.is_set():
                try:
                    value = json.loads(lane.path.read_bytes())
                    if value['lane'] != 'local' or value['sourceKind'] != 'reference-live':
                        errors.append('mixed identity')
                except PermissionError:
                    # Windows can transiently deny a reader's open during a
                    # rename. The supervisor marks this unknown/unreadable.
                    continue
                except Exception as exc:
                    errors.append(str(exc))
        thread = threading.Thread(target=reader)
        thread.start()
        try:
            for n in range(2, 60):
                result = lane.emit_due(lambda n=n: self.payload(n), force=True)
                # Windows can deny rename while another application holds its
                # open handle; this is explicitly reported, never a torn write.
                if not result.written: self.assertIsNotNone(result.error)
        finally:
            ended.set(); thread.join(timeout=3)
        self.assertFalse(thread.is_alive())
        self.assertEqual(errors, [])

    def test_final_worker_zero_requires_explicit_exit_and_cleanup_receipts(self):
        self.both()
        session = self.session()
        with self.assertRaisesRegex(ValueError, 'finalize'):
            session.transition('stopped', reason='not_proven')
        session.finalize(reason='ended_but_not_confirmed', worker_exit={}, cleanup_confirmed={})
        value = self.read()
        self.assertEqual(value['state'], 'error')
        self.assertIsNone(value['workerThreads']['live'])
        self.assertIn('worker exit unconfirmed', value['error'])
        with self.assertRaisesRegex(ValueError, 'already finalized'):
            session.finalize(reason='again', worker_exit={}, cleanup_confirmed={})

    def test_final_good_receipts_and_error_still_preserve_true_worker_exit(self):
        self.both()
        session = self.session()
        receipts = {lane: dict(pids=[4321], exit_codes=[0], errors=[]) for lane in ('local', 'cluster')}
        session.transition('running', reason='actual_joint_start')
        session.transition('stopping', reason='formal_window_ended')
        self.clock.value += 5
        session.finalize(reason='restored_and_workers_exited', worker_exit=receipts,
                         cleanup_confirmed=dict(local=True, cluster=True))
        value = self.read()
        self.assertEqual(value['state'], 'stopped')
        self.assertEqual(value['workerThreads']['live'], 0)
        self.assertEqual(value['lanes']['local']['workerExitCodes'], [0])
        self.assertTrue(value['lanes']['local']['cleanupConfirmed'])
        with self.assertRaisesRegex(ValueError, 'illegal'):
            session.transition('running', reason='reuse_old_identity')

    def test_lane_and_joint_worker_caps_and_mode_are_real(self):
        with self.assertRaisesRegex(ValueError, 'lane cap'):
            sample_workers([Service(2), Service(1)])
        with self.assertRaisesRegex(ValueError, 'cap is four'):
            SessionTelemetry(self.path, **self.args, configured_threads=5)
        with self.assertRaisesRegex(ValueError, 'unknown validation mode'):
            SessionTelemetry(self.path, **self.args, validation_mode='normal')
        for mode in ('normal-compact','debug-full'):
            self.assertEqual(SessionTelemetry(self.path, **self.args, validation_mode=mode).validation_mode,mode)
        lane = self.lane()
        lane.emit_due(lambda: dict(counters=dict(dispatched=2**53+1)))
        self.assertEqual(json.loads(lane.path.read_bytes())['counters']['dispatched'], str(2**53+1))

    def test_history_is_bounded_and_periodic_samples_do_not_append(self):
        session = self.session()
        session.transition('running', reason='actual_joint_start')
        for n in range(40):
            self.clock.value += 1
            session.transition('running', reason='explicit_stage_' + str(n))
        history = self.read()['stateHistory']
        self.assertEqual(len(history), 32)
        self.assertEqual(history[-1]['reason'], 'explicit_stage_39')
        self.assertEqual(history[0]['reason'], 'explicit_stage_8')
        self.clock.value += 1
        session.emit_due()
        self.assertEqual(self.read()['stateHistory'], history)
        session.transition('stopping', reason='actual_stop')
        with self.assertRaisesRegex(ValueError, 'illegal'):
            session.transition('running', reason='illegal_rearm')
        self.assertEqual(self.read()['stateHistory'][-1]['state'], 'stopping')


if __name__ == '__main__':
    unittest.main(verbosity=2)
