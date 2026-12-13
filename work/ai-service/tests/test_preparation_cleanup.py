"""Fault ordering for preparation cleanup; fake processes/CLI, no game access."""
import ast
from collections import deque
from contextlib import nullcontext
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import traceback
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE = Path(__file__).resolve().parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import bridge_support
from monitor_evidence import Evidence
from session_mode import payload_debug

TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


class Clock:
    def __init__(self): self.now = 0
    def monotonic(self): return self.now
    def sleep(self, seconds): self.now += max(seconds, 1)


class Child:
    def __init__(self, code=None):
        self.returncode = code
        self.joined = False
    def poll(self): return self.returncode
    def communicate(self, timeout=None):
        if self.returncode is None:
            raise subprocess.TimeoutExpired('offline-owner', timeout)
        self.joined = True
        return 'owner stdout', 'owner stderr'


class PreparationCleanupTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.clock = Clock()
        self.child = Child()
        self.calls = []
        self.pid, self.ticks, self.base = 42, 123456, 0x3001000
        self.allocation = dict(pid=self.pid, creation_ticks=self.ticks, allocation_base=self.base)
        self.metadata = dict(pid=self.pid, aidll_base=0x10000000)
        self.reader = SimpleNamespace(creation_ticks=self.ticks)
        self.native = SimpleNamespace(NATIVE=Path('offline-owner.exe'), invoke=self.invoke,
            helper=SimpleNamespace(probe_clock=lambda: {}), analyze=lambda out: None)
        self.payload = SimpleNamespace(SIZE=0x490000, VARIANT=26, ENTRY_RVA=1,
            EXIT_RVA_ARGUMENT='2', ENTRY_ORIGINAL=b'abcde', EXIT_HEX_ARGUMENT='abcde',
            SITES={}, build=lambda allocation, module: b'payload')
        self.primary = ValueError('original SharedView ABI mismatch')
        self.free_error = None
        self.fail_save = set()

    def save(self, path, value):
        if Path(path).name in self.fail_save:
            raise OSError('injected write: '+Path(path).name)
        Path(path).write_text(json.dumps(value), encoding='utf-8')

    def invoke(self, command, *args):
        self.calls.append(command)
        if command == '--allocate': return self.allocation
        if command != '--free': raise AssertionError('unexpected native invoke '+command)
        self.assertIsNotNone(self.child.poll(), 'free must not race a live capture')
        if self.free_error: raise self.free_error
        return dict(freed=True, static_dispatch_inactive=True, mapping_unmapped=True)

    def capture(self):
        self.save(self.root/'CAPTURE.json', dict(pid=self.pid, creation_ticks=self.ticks,
            restored=True, freed=True, static_dispatch_inactive=True,
            mapping_unmapped=True, error='', cleanup_error=''))

    def signal(self, command, **kwargs):
        self.assertGreater(kwargs['timeout'], 0)
        self.assertLessEqual(kwargs['timeout'], 7)
        self.calls.append(command[1])
        ready = self.clock.now >= 1
        if not ready:
            return SimpleNamespace(returncode=1, stdout='', stderr='not this lane shared allocation')
        key = 'stop_requested' if command[1] == '--request-stop' else 'publisher_done'
        if key == 'publisher_done':
            self.capture()
            self.child.returncode = 0
        return SimpleNamespace(returncode=0, stdout=json.dumps({key: True}), stderr='')

    def run_fault(self, *, popen=None, shared_error=None, signal=None):
        with patch.object(bridge_support.subprocess, 'Popen',
                return_value=self.child, side_effect=popen), \
             patch.object(bridge_support.subprocess, 'run', side_effect=signal or self.signal), \
             patch.object(bridge_support, 'shared_reader', side_effect=shared_error or self.primary), \
             patch.object(bridge_support, 'time', self.clock):
            try:
                bridge_support.prepare_local(self.native, self.payload, self.metadata,
                    self.reader, 8, self.root, self.save)
            except BaseException as exc:
                return exc
        self.fail('fault was swallowed')

    def test_early_reader_failure_retries_both_signals_and_joins_capture(self):
        error = self.run_fault()
        self.assertIs(error, self.primary)
        self.assertEqual(self.calls, ['--allocate', '--request-stop', '--publisher-done',
            '--request-stop', '--publisher-done'])
        self.assertTrue(self.child.joined)
        self.assertTrue(error.native_process_returned)
        result = error.preparation_cleanup_result
        self.assertTrue(result['cleanup_confirmed'])
        self.assertEqual(result['signal_attempts'], {'--request-stop': 2, '--publisher-done': 2})
        self.assertEqual((self.root/'native.stderr.txt').read_text(), 'owner stderr')

    def test_exited_owner_without_capture_uses_guarded_free_after_join(self):
        self.child.returncode = 1
        error = self.run_fault()
        self.assertIs(error, self.primary)
        self.assertEqual(self.calls, ['--allocate', '--free'])
        self.assertTrue(self.child.joined)
        self.assertTrue(error.preparation_cleanup_result['cleanup_confirmed'])
        self.assertFalse((self.root/'CAPTURE.json').exists())
        self.assertTrue((self.root/'UNINSTALLED_RESERVATION_RELEASED.json').exists())

    def test_unready_live_owner_is_bounded_and_never_freed(self):
        def unready(command, **kwargs):
            self.calls.append(command[1])
            return SimpleNamespace(returncode=1, stdout='', stderr='header not ready')
        error = self.run_fault(signal=unready)
        self.assertIs(error, self.primary)
        self.assertNotIn('--free', self.calls)
        self.assertEqual(self.clock.now, 30)
        self.assertFalse(error.preparation_cleanup_result['child_returned'])
        self.assertFalse(error.preparation_cleanup_result['cleanup_confirmed'])
        self.assertFalse(hasattr(error, 'native_process_returned'))

    def test_cleanup_signal_timeout_does_not_replace_primary_or_free_live_owner(self):
        def timeout(command, **kwargs):
            self.calls.append(command[1])
            self.clock.now += kwargs['timeout']
            raise subprocess.TimeoutExpired(command, kwargs['timeout'])
        error = self.run_fault(signal=timeout)
        self.assertIs(error, self.primary)
        self.assertNotIn('--free', self.calls)
        self.assertEqual(self.clock.now, 30)

    def test_prelaunch_failure_and_free_failure_preserve_first_error(self):
        self.child.returncode = 1  # Popen will fail; no capture can be live.
        self.free_error = RuntimeError('free failed')
        launch_error = OSError('launch failed')
        error = self.run_fault(popen=launch_error)
        self.assertIs(error, launch_error)
        self.assertEqual(self.calls, ['--allocate', '--free'])
        self.assertIn('free failed', error.preparation_cleanup_result['error'])

    def test_cleanup_record_write_failure_preserves_first_error(self):
        self.fail_save.add('PREPARATION_CLEANUP.json')
        error = self.run_fault()
        self.assertIs(error, self.primary)
        self.assertTrue(error.preparation_cleanup_result['cleanup_confirmed'])
        self.assertIn('PREPARATION_CLEANUP.json', error.diagnostic_write_error)

    def test_allocation_record_write_failure_still_releases_unstarted_reservation(self):
        self.child.returncode = 1
        self.fail_save.add('ALLOCATED.json')
        error = self.run_fault()
        self.assertIsInstance(error, OSError)
        self.assertIn('ALLOCATED.json', str(error))
        self.assertEqual(self.calls, ['--allocate', '--free'])
        self.assertTrue(error.preparation_cleanup_result['cleanup_confirmed'])

    def test_existing_unclean_capture_never_falls_back_to_free(self):
        self.child.returncode = 2
        self.capture()
        capture = json.loads((self.root/'CAPTURE.json').read_text())
        capture.update(freed=False, mapping_unmapped=False, cleanup_error='publisher pin retained')
        self.save(self.root/'CAPTURE.json', capture)
        error = self.run_fault()
        self.assertIs(error, self.primary)
        self.assertEqual(self.calls, ['--allocate'])
        self.assertFalse(error.preparation_cleanup_result['cleanup_confirmed'])

    def function(self, file, name, namespace):
        tree = ast.parse((JOINT/file).read_text(encoding='utf-8-sig'))
        node = next(node for node in tree.body if isinstance(node, ast.FunctionDef) and node.name == name)
        exec(compile(ast.Module(body=[node], type_ignores=[]), str(JOINT/file), 'exec'), namespace)
        return namespace[name]

    def cluster_phase(self):
        def tracker(*args): raise self.primary
        return self.function('cluster_runtime.py', 'phase', dict(
            RESIDENT_CONFIG=None, PUBLISHER_IDENTITY=None, EXECUTION_IDENTITY={}, Evidence=Evidence,
            observe=self.native, payload=self.payload, save=self.save,
            bridge_support=bridge_support, Tracker=tracker, ClusterCounters=lambda: None,
            retention=SimpleNamespace(OUTPUT_WINDOW=4), deque=deque, time=self.clock,
            subprocess=subprocess, struct=SimpleNamespace(), traceback=traceback,
            capture_command=lambda owner, common, *args: [str(owner), '--capture', *common],
            read=lambda path: json.loads(Path(path).read_text(encoding='utf-8'))))

    def test_cluster_tracker_failure_after_launch_retires_preparation_owner(self):
        with patch.object(subprocess, 'Popen', return_value=self.child), \
             patch.object(subprocess, 'run', side_effect=self.signal), \
             patch.object(bridge_support, 'time', self.clock):
            with self.assertRaises(ValueError) as caught:
                self.cluster_phase()(self.metadata, self.reader, 8, self.root)
        self.assertIs(caught.exception, self.primary)
        self.assertTrue(self.child.joined)
        self.assertTrue(self.primary.preparation_cleanup_result['cleanup_confirmed'])
        self.assertNotIn('--free', self.calls)

    def test_cluster_allocated_record_failure_is_inside_cleanup_scope(self):
        self.child.returncode = 1
        self.fail_save.add('ALLOCATED.json')
        with self.assertRaises(OSError) as caught:
            self.cluster_phase()(self.metadata, self.reader, 8, self.root)
        self.assertIn('ALLOCATED.json', str(caught.exception))
        self.assertEqual(self.calls, ['--allocate', '--free'])
        self.assertTrue(caught.exception.preparation_cleanup_result['cleanup_confirmed'])

    def test_formal_cluster_start_failure_does_not_use_observer_only_cleanup(self):
        self.child.returncode = 1
        launch_error = OSError('formal launch failed')
        with patch.object(subprocess, 'Popen', side_effect=launch_error), \
             patch.object(bridge_support, 'cleanup_preparation', side_effect=AssertionError('formal pin')):
            with self.assertRaises(OSError) as caught:
                self.cluster_phase()(self.metadata, self.reader, 8, self.root, maps={}, services={})
        self.assertIs(caught.exception, launch_error)
        self.assertEqual(self.calls, ['--allocate', '--free'])

    def test_local_capture_prelaunch_cleanup_and_diagnostic_failure_keep_original(self):
        self.child.returncode = 1
        self.free_error = RuntimeError('reservation free failed')
        self.fail_save.add('RESERVATION_CLEANUP_ERROR.json')
        self.save(self.root/'SESSION.json', dict(fixture=True, debug=True,
            creation_ticks=self.ticks, identity={}, metadata=dict(local=dict(
                pid=self.pid, module_base=self.metadata['aidll_base']))))
        self.native.helper.ProcessReader = lambda *args: nullcontext(self.reader)
        self.native.save = self.save
        self.native.identity = lambda: {}
        def fail_payload(*args): raise self.primary
        self.payload.build = fail_payload
        main = self.function('local_capture.py', 'main', dict(
            Path=Path, json=json, sys=SimpleNamespace(argv=['local_capture.py', str(self.root)]),
            observe=self.native, payload=self.payload, bridge_support=bridge_support,
            owner_path=lambda lane: Path('offline-owner.exe'),payload_debug=payload_debug,
            require_owner_read_policy=lambda *args: {}))
        with self.assertRaises(ValueError) as caught:
            main()
        self.assertIs(caught.exception, self.primary)
        self.assertEqual(self.calls, ['--allocate', '--free'])
        self.assertIn('RESERVATION_CLEANUP_ERROR.json', self.primary.diagnostic_write_error)


if __name__ == '__main__':
    unittest.main()
