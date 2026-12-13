"""Focused offline regression tests for watcher failure and STOP diagnostics."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from product_controller import _activity_snapshot, _write_watch_state
from ail2_command_pipe import LifecycleClient, RELEASE, STOP


class ProductControllerDiagnosticsTests(unittest.TestCase):
    def test_activity_keeps_native_path_outcomes_rejections_and_timing(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);(root/'telemetry').mkdir()
            counters=dict(requestsObserved=4,dispatched=4,replies=4,published=3,
                successAdopted=2,successReleased=2,terminalAdopted=1,
                terminalConsumed=1,terminalReleased=1,nativeSearchBypassed=3,
                nativeFallbackReturned=1,nativeRetiredUnused=0,
                inactiveBeforePublish=1,proofRejected=0,planRejected=1,notAdopted=1)
            timing=dict(hostSubmitToReply=dict(count=4,windowMedianUs=30))
            monitor=dict(state='running',lanes={
                'local':dict(counters=counters,rejections={'owner_rejected':1},timingUs=timing,workers={}),
                'cluster':dict(counters={},rejections={},timingUs={},workers={})})
            (root/'telemetry'/'AI_MONITOR.json').write_text(json.dumps(monitor),encoding='utf-8')

            activity=_activity_snapshot(root)

            self.assertEqual(activity['stage'],'adopted')
            self.assertEqual(activity['lanes']['local']['nativeSearchBypassed'],3)
            self.assertEqual(activity['lanes']['local']['nativeFallbackReturned'],1)
            self.assertEqual(activity['lanes']['local']['notAdopted'],1)
            self.assertEqual(activity['lanes']['local']['rejections'],{'owner_rejected':1})
            self.assertEqual(activity['lanes']['local']['timingUs'],timing)

    def test_first_exception_and_stop_provenance_survive_target_exit(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'WATCHER.json'
            exception = 'RuntimeError: preflight failed\ntraceback'
            provenance = dict(nativeStopObserved=True, nativeStopReason=None,
                              nativeStopReasonAvailable=False,
                              pythonRequest=dict(source='finish_unstarted',
                                                 reason='preflight failed',
                                                 status='acknowledged',
                                                 stopToken=[7, 8]))
            _write_watch_state(path, 1, 624, 12345, 'failed', {}, {},
                               first_stderr=exception, first_exception=exception,
                               stop_provenance=provenance, debt=True)
            _write_watch_state(path, 2, 624, 12345, 'target-exited', {}, {},
                               first_stderr='target exited', debt=False)
            value = json.loads(path.read_text(encoding='utf-8'))
            self.assertEqual(value['state'], 'target-exited')
            self.assertEqual(value['first_exception'], exception)
            self.assertEqual(value['first_stderr'], exception)
            self.assertEqual(value['stop_provenance'], provenance)

    def test_finish_unstarted_records_python_stop_source_and_reason(self):
        client = LifecycleClient('unused', 624, 12345, transport=object())
        client.session = (1, 2, 3, 4)
        client.lease = (5, 6)
        client.acquire_attempted = True
        calls = []

        def fake_call(operation, **_kwargs):
            calls.append(operation)
            if operation == STOP:
                return SimpleNamespace(stopping=True, stop=(7, 8))
            if operation == RELEASE:
                return SimpleNamespace(phase=7, words=[0] * 20)
            raise AssertionError('unexpected lifecycle operation')

        client._call = fake_call
        self.assertTrue(client.finish_unstarted(
            source='product_controller.run_generation.finally',
            reason='ValueError: preflight failed'))
        diagnostics = client.diagnostics()
        self.assertEqual(calls, [STOP, RELEASE])
        self.assertEqual(diagnostics['pythonStopRequest'], dict(
            source='product_controller.run_generation.finally',
            reason='ValueError: preflight failed',
            status='acknowledged',
            stopToken=[7, 8]))
        self.assertFalse(diagnostics['nativeStopObserved'])


if __name__ == '__main__':
    unittest.main()
