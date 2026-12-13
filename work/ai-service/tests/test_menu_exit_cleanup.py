"""Mid-session menu STOP: pre-start capture race and real retirement evidence only."""
import ast
import copy
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('_menu_tracker_fixture', HERE/'test_local_tracker_contract.py')
contract = importlib.util.module_from_spec(spec)
spec.loader.exec_module(contract)
bridge_support = contract.bridge_support
import runtime_telemetry
from ail2_command_pipe import (LaneRetirementJournal, LifecycleClient, PREPARED_NO_WORKERS_PROOFS,
    RELEASE, RETIRE_LANE, RetirementProof, _native_cleanup, verified_phase_retirement)

TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


def save(path, value):
    Path(path).write_text(json.dumps(value), encoding='utf-8')


class Clock:
    def __init__(self): self.now = 0
    def monotonic(self): return self.now
    def sleep(self, seconds): self.now += max(seconds, 1)


class MenuExitCleanupTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.pid, self.ticks, self.base = 26876, 123456789, contract.FIXTURE.BASE
        self.owner = dict(pid=77, creation_ticks=987654321)
        self.config = dict(pid=self.pid, creation_ticks=self.ticks,
                           native_lifecycle=dict(session=[1, 2, 3, 4], lease=[5, 6]))

    def lane(self, lane='local'):
        out = self.root/lane
        folder = out/('capture' if lane == 'local' else 'formal')
        folder.mkdir(parents=True)
        save(folder/'ALLOCATED.json', dict(pid=self.pid, creation_ticks=self.ticks,
            allocation_base=self.base, module_base=contract.FIXTURE.MODULE, mapping_nonce=789))
        save(folder/'EXPECTATION.json', dict(identity=dict(aidll_base=contract.FIXTURE.MODULE)))
        journal = LaneRetirementJournal(self.root, lane, self.config, self.owner)
        return out, folder, journal

    def capture(self, folder, **updates):
        # Execution error from the reported PID26876 cluster capture; successful
        # cleanup is separately evidenced. Target identities here are synthetic.
        value = dict(pid=self.pid, creation_ticks=self.ticks, restored=True, freed=True,
            static_dispatch_inactive=True, mapping_unmapped=True,
            error='joint capture cancelled before start', cleanup_error='')
        value.update(updates)
        save(folder/'CAPTURE.json', value)

    def workers(self, journal):
        journal.before_worker()
        save(journal.root/'WORKER_EXIT.json', dict(pids=[88], exit_codes=[0], errors=[],
            transport=[dict(lane=journal.lane, quit_acknowledged=True, sent_batches=0,
                            completed_batches=0, pending_batches=0)]))

    def returned_attempt(self, journal, folder):
        with self.assertRaisesRegex(RuntimeError, 'capture execution failed'):
            with journal.native_call(folder, formal=True):
                error = RuntimeError('capture execution failed')
                error.native_process_returned = True
                error.native_process_exit_code = 2
                raise error

    def verify(self, journal):
        return verified_phase_retirement(self.root, journal.lane,
            SimpleNamespace(pid=self.owner['pid'], poll=lambda: 1),
            (self.owner['pid'], self.owner['creation_ticks']), self.pid, self.ticks,
            tuple(self.config['native_lifecycle']['session']), tuple(self.config['native_lifecycle']['lease']))

    def test_before_start_cancellation_with_full_cleanup_retires_without_erasing_error(self):
        out, folder, journal = self.lane('cluster')
        self.capture(folder)
        self.returned_attempt(journal, folder)
        self.workers(journal)
        save(out/'ERROR.json', dict(error='capture execution failed', passed=False))
        journal.finish(watcher_joined=True, cleanup_errors=[])
        self.assertEqual(self.verify(journal).flags, 127)
        self.assertEqual(json.loads((folder/'CAPTURE.json').read_text())['error'],
                         'joint capture cancelled before start')
        self.assertFalse(json.loads((out/'ERROR.json').read_text())['passed'])

    def test_actual_cleanup_failure_or_wrong_identity_still_blocks(self):
        _, folder, journal = self.lane()
        self.returned_attempt(journal, folder)
        cases = [{name: False} for name in
                 ('restored', 'freed', 'static_dispatch_inactive', 'mapping_unmapped')]
        cases += [dict(cleanup_error='publisher acknowledgement missing'),
                  dict(pid=self.pid+1), dict(creation_ticks=self.ticks+1)]
        for change in cases:
            with self.subTest(change=change):
                self.capture(folder, **change)
                with self.assertRaisesRegex(RuntimeError, 'different allocation|retains resources'):
                    _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)
        self.assertFalse((journal.root/'RETIREMENT.json').exists())

    def test_process_exit_retires_only_after_helpers_workers_and_watcher_are_done(self):
        out, folder, journal = self.lane()
        with journal.native_call(folder):
            pass
        save(journal.root/'WORKER_EXIT.json', dict(pids=[], exit_codes=[], errors=[], transport=[]))
        with self.assertRaises(FileNotFoundError):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

        journal.finish(watcher_joined=True, cleanup_errors=[], target_exited=True)
        exited = json.loads((out/'TARGET_EXITED.json').read_text())
        self.assertEqual(exited['pid'], self.pid)
        self.assertEqual(exited['creation_ticks'], self.ticks)
        self.assertTrue(exited['target_process_signaled'])
        self.assertEqual(exited['native_attempts'], [{'folder': 'capture', 'returned': True}])
        self.assertEqual(exited['worker_launches'], 0)
        self.assertTrue((out/'RETIREMENT.json').exists())

        proof = verified_phase_retirement(self.root, 'local',
            SimpleNamespace(pid=self.owner['pid'], poll=lambda: 1),
            (self.owner['pid'], self.owner['creation_ticks']), self.pid, self.ticks,
            tuple(self.config['native_lifecycle']['session']), tuple(self.config['native_lifecycle']['lease']),
            target_exited=True)
        self.assertTrue(proof.target_exited)
        self.assertEqual(proof.flags, PREPARED_NO_WORKERS_PROOFS)

        client = object.__new__(LifecycleClient)
        client.stop_token=(7, 8); client.owners={'local': (self.owner['pid'], self.owner['creation_ticks'])}
        client.retired=set(); client.pid=self.pid; client.creation_ticks=self.ticks
        client.session=(1, 2, 3, 4); client.lease=(5, 6)
        calls=[]
        client._call=lambda *args, **kwargs: calls.append((args, kwargs))
        client.transport=SimpleNamespace(target_exited=lambda: False)
        with self.assertRaisesRegex(RuntimeError, 'lacks matching signaled process handle'):
            client.retire_lane('local', proof)
        self.assertFalse(calls)
        client.transport=SimpleNamespace(target_exited=lambda: True)
        client.retire_lane('local', proof)
        self.assertEqual(client.retired, {'local'})
        self.assertFalse(calls, 'target-exited retirement must not send RPC to a dead process')

    def test_process_exit_does_not_write_receipt_for_unknown_helper_or_pending_worker(self):
        _, folder, journal = self.lane()
        with self.assertRaises(TimeoutError):
            with journal.native_call(folder):
                raise TimeoutError('native helper completion unknown')
        save(journal.root/'WORKER_EXIT.json', dict(pids=[], exit_codes=[], errors=[], transport=[]))
        with self.assertRaisesRegex(RuntimeError, 'native helper call has not returned'):
            journal.finish(watcher_joined=True, cleanup_errors=[], target_exited=True)
        self.assertFalse((journal.root/'TARGET_EXITED.json').exists())
        self.assertFalse((journal.root/'RETIREMENT.json').exists())

        out, folder, journal = self.lane('cluster')
        with journal.native_call(folder):
            pass
        journal.before_worker()
        save(journal.root/'WORKER_EXIT.json', dict(pids=[88], exit_codes=[0], errors=[],
            transport=[dict(lane='cluster', quit_acknowledged=True, sent_batches=1,
                            completed_batches=0, pending_batches=1)]))
        with self.assertRaisesRegex(RuntimeError, 'pending proof missing'):
            journal.finish(watcher_joined=True, cleanup_errors=[], target_exited=True)
        self.assertFalse((out/'TARGET_EXITED.json').exists())
        self.assertFalse((out/'RETIREMENT.json').exists())

    def test_clean_capture_cannot_replace_missing_child_return_proof(self):
        _, folder, journal = self.lane()
        self.capture(folder)
        with self.assertRaises(ValueError):
            with journal.native_call(folder, formal=True): raise ValueError('still running')
        with self.assertRaisesRegex(RuntimeError, 'has not returned'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

    def test_unready_header_retries_stop_done_after_transport_close_and_preserves_primary(self):
        out, folder, journal = self.lane()
        runtime = contract.pure_runtime()
        clock, calls = Clock(), []
        primary = AttributeError('injected pre-loop tracker contract failure')
        class Child:
            stdout = iter(['Results: '+str(folder)+'\n'])
            returncode = None
            pid = 101
            def poll(self): return self.returncode
            def wait(self, timeout=None): raise AssertionError('completed handshake must join before wait')
        child = Child()
        publisher = SimpleNamespace(done=False, aborted=False, transport_closed=False)
        def finish():
            self.assertTrue((self.root/'STOP').exists(), 'coordinate STOP before waiting')
            raise RuntimeError('publisher lifetime is not pinned')
        def abort(): publisher.aborted = True; publisher.transport_closed = True
        publisher.finish, publisher.abort_transport = finish, abort
        def invoke(*args):
            calls.append(('initial', args[0]))
            self.assertTrue((self.root/'STOP').exists())
            raise RuntimeError('not this lane shared allocation')
        def signal(command, **kwargs):
            self.assertTrue(publisher.aborted, 'uncertain transport must be closed first')
            calls.append(('retry', command[1]))
            if clock.now == 0:
                return SimpleNamespace(returncode=1, stdout='', stderr='not this lane shared allocation')
            key = 'stop_requested' if command[1] == '--request-stop' else 'publisher_done'
            if key == 'publisher_done':
                self.capture(folder)
                child.returncode = 2
            return SimpleNamespace(returncode=0, stdout=json.dumps({key: True}), stderr='')
        runtime.native = SimpleNamespace(NATIVE=Path('never-executed-owner.exe'), invoke=invoke)
        runtime.Publisher = lambda *args: publisher
        runtime.plan_module = SimpleNamespace(load_geometry=lambda *args: (_ for _ in ()).throw(primary))
        runtime.save, runtime.mailbox = save, None
        with patch.object(subprocess, 'Popen', return_value=child), \
             patch.object(subprocess, 'run', side_effect=signal), \
             patch.object(subprocess, 'CREATE_NO_WINDOW', 0, create=True), \
             patch.object(bridge_support, 'time', clock), \
             patch.object(runtime_telemetry, 'AdvanceTiming',
                          side_effect=ValueError('owned optional timing construction failure')) as timing:
            with self.assertRaises(AttributeError) as caught:
                with journal.native_call(folder, formal=True):
                    runtime.live_phase(self.pid, 0, out, contract.FIXTURE.mapping(), {}, None,
                        SimpleNamespace(creation_ticks=self.ticks), command=['never-executed-wrapper'])
        self.assertIs(caught.exception, primary)
        timing.assert_called_once()
        self.assertEqual(calls, [('initial', '--request-stop'), ('retry', '--request-stop'),
            ('retry', '--publisher-done'), ('retry', '--request-stop'), ('retry', '--publisher-done')])
        self.assertTrue(primary.native_process_returned)
        self.assertEqual(json.loads((out/'ERROR.json').read_text())['error'], str(primary))
        receipt = json.loads((out/'EARLY_CAPTURE_CLEANUP.json').read_text())
        self.assertTrue(receipt['child_returned'])
        self.assertTrue(receipt['publisher_done'])
        self.workers(journal)
        journal.finish(watcher_joined=True, cleanup_errors=[])
        self.assertEqual(self.verify(journal).flags, 127)

    def test_entered_live_loop_never_uses_unpublished_handshake(self):
        out, folder, journal = self.lane()
        runtime = contract.pure_runtime()
        primary = ValueError('live-loop reader failure')
        class Child:
            stdout = iter(['Results: '+str(folder)+'\n'])
            returncode = None
            pid = 102
            def poll(self): return self.returncode
            def wait(inner, timeout=None):
                self.capture(folder)
                inner.returncode = 2
                return 2
        child = Child()
        publisher = SimpleNamespace(done=False, transport_closed=True,
            finish=lambda: (_ for _ in ()).throw(RuntimeError('existing formal cleanup failure')),
            abort_transport=lambda: None)
        reader = SimpleNamespace(creation_ticks=self.ticks,
            read=lambda *args: (_ for _ in ()).throw(primary))
        runtime.native = SimpleNamespace(invoke=lambda *args: {})
        runtime.Publisher = lambda *args: publisher
        runtime.plan_module = SimpleNamespace(load_geometry=lambda *args: {})
        runtime.save, runtime.mailbox = save, None
        with patch.object(subprocess, 'Popen', return_value=child), \
             patch.object(bridge_support, 'stop_unpublished_capture',
                          side_effect=AssertionError('running work must retain formal protocol')) as early:
            with self.assertRaises(ValueError) as caught:
                runtime.live_phase(self.pid, 0, out, contract.FIXTURE.mapping(), {}, None,
                                   reader, command=['never-executed-wrapper'])
        self.assertIs(caught.exception, primary)
        early.assert_not_called()
        self.assertFalse((out/'EARLY_CAPTURE_CLEANUP.json').exists())

    def test_preloop_abort_failure_never_sends_done_or_claims_retirement(self):
        out, folder, journal = self.lane()
        runtime = contract.pure_runtime()
        primary = ValueError('preloop failure with unclosed publisher')
        class Child:
            stdout = iter(['Results: '+str(folder)+'\n'])
            returncode = None
            pid = 103
            def poll(self): return self.returncode
            def wait(self, timeout=None): raise subprocess.TimeoutExpired('still-pinned-owner', timeout)
        child = Child()
        publisher = SimpleNamespace(done=False, transport_closed=False,
            finish=lambda: (_ for _ in ()).throw(RuntimeError('finish failed after connect')),
            abort_transport=lambda: (_ for _ in ()).throw(OSError('abort failed before closing lease')))
        calls = []
        runtime.native = SimpleNamespace(invoke=lambda *args: calls.append(args[0]) or {})
        runtime.Publisher = lambda *args: publisher
        runtime.plan_module = SimpleNamespace(load_geometry=lambda *args: (_ for _ in ()).throw(primary))
        runtime.save, runtime.mailbox = save, None
        with patch.object(subprocess, 'Popen', return_value=child), \
             patch.object(bridge_support, 'stop_unpublished_capture',
                          side_effect=AssertionError('unclosed publisher may not receive standalone DONE')) as early:
            with self.assertRaises(ValueError) as caught:
                with journal.native_call(folder, formal=True):
                    runtime.live_phase(self.pid, 0, out, contract.FIXTURE.mapping(), {}, None,
                        SimpleNamespace(creation_ticks=self.ticks), command=['never-executed-wrapper'])
        self.assertIs(caught.exception, primary)
        early.assert_not_called()
        self.assertEqual(calls, ['--request-stop'])
        self.assertTrue(json.loads((out/'EARLY_CAPTURE_CLEANUP.json').read_text())['blocked'])
        self.assertFalse(journal.attempts[0]['returned'])
        with self.assertRaisesRegex(RuntimeError, 'has not returned'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

    def test_shared_helper_never_marks_still_live_child_returned(self):
        clock, primary = Clock(), RuntimeError('original')
        child = SimpleNamespace(poll=lambda: None)
        def unready(*args, **kwargs):
            return SimpleNamespace(returncode=1, stdout='', stderr='header unavailable')
        with patch.object(subprocess, 'run', side_effect=unready), \
             patch.object(subprocess, 'CREATE_NO_WINDOW', 0, create=True), \
             patch.object(bridge_support, 'time', clock):
            result = bridge_support.stop_unpublished_capture(SimpleNamespace(NATIVE=Path('offline')),
                self.pid, self.ticks, self.base, child, primary)
        self.assertEqual(clock.now, 30)
        self.assertFalse(result['child_returned'])
        self.assertFalse(hasattr(primary, 'native_process_returned'))
        self.assertNotIn('cleanup_confirmed', result)


class ThreeGenerationRetirementTests(unittest.TestCase):
    """Production recovery/journal/client decisions; only native I/O is synthetic."""
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.pid, self.ticks, self.base = 18352, 134376281209087399, 0x3001000
        self.owner = dict(pid=77, creation_ticks=987654321)

    def generation(self, number):
        root = self.root/f'g{number}'
        config = dict(pid=self.pid, creation_ticks=self.ticks, service_mode=True,
            native_lifecycle=dict(session=[1, 2, number, 4], lease=[5, number]))
        journal = LaneRetirementJournal(root, 'local', config, self.owner)
        journal.root.mkdir(parents=True)
        client = LifecycleClient('synthetic-only', self.pid, self.ticks,
            transport=SimpleNamespace(target_exited=lambda: False))
        client.session = tuple(config['native_lifecycle']['session'])
        client.lease = tuple(config['native_lifecycle']['lease'])
        client.stop_token = (number, 0)  # synthetic exact native Stop acknowledgement
        client.owners = dict(local=(self.owner['pid'], self.owner['creation_ticks']))
        calls = []
        def native_rpc(operation, **kwargs):
            calls.append((operation, kwargs))
            if operation == RETIRE_LANE:
                self.assertIn(kwargs['proofs'], (127, PREPARED_NO_WORKERS_PROOFS))
                return SimpleNamespace()
            self.assertEqual(operation, RELEASE)
            self.assertEqual(client.retired, set(client.owners))
            return SimpleNamespace(phase=7, words=[0]*24)
        client._call = native_rpc
        return root, config, journal, client, calls

    def allocation(self, folder):
        folder.mkdir()
        value = dict(pid=self.pid, creation_ticks=self.ticks,
            allocation_base=self.base, module_base=contract.FIXTURE.MODULE)
        save(folder/'ALLOCATED.json', value)
        return value

    def finish(self, root, config, journal, client):
        journal.finish(watcher_joined=True, cleanup_errors=[])
        proof = verified_phase_retirement(root, 'local',
            SimpleNamespace(pid=self.owner['pid'], poll=lambda: 2),
            (self.owner['pid'], self.owner['creation_ticks']), self.pid, self.ticks,
            tuple(config['native_lifecycle']['session']), tuple(config['native_lifecycle']['lease']))
        client.retire_lane('local', proof)
        client.release()
        self.assertTrue(client.released)
        return proof

    def first_two_generations(self):
        for number in (1, 2):
            root, config, journal, client, calls = self.generation(number)
            for phase in ('preparation', 'formal'):
                folder = journal.root/phase
                allocation = self.allocation(folder)
                with journal.native_call(folder, formal=phase == 'formal'):
                    save(folder/'CAPTURE.json', dict(allocation, restored=True, freed=True,
                        static_dispatch_inactive=True, mapping_unmapped=True, cleanup_error=''))
            journal.before_worker()
            save(journal.root/'WORKER_EXIT.json', dict(pids=[88], exit_codes=[0], errors=[],
                transport=[dict(lane='local', quit_acknowledged=True, sent_batches=2,
                                completed_batches=2, pending_batches=0)]))
            self.previous_proof = self.finish(root, config, journal, client)
            self.assertEqual(self.previous_proof.flags, 127)
            self.assertEqual([row[0] for row in calls], [RETIRE_LANE, RELEASE])

    def failed_third_generation(self, *, recover=True, stop_change=None, recovery_change=None,
                                formal_lane=None):
        self.first_two_generations()
        root, config, journal, client, calls = self.generation(3)
        with self.assertRaisesRegex(ValueError, 'another incarnation/lease'):
            client.retire_lane('local', self.previous_proof)
        self.assertFalse(calls, 'g2 receipt must not reach native g3 retirement')
        folder = journal.root/'preparation'
        allocation = self.allocation(folder)
        capture = dict(allocation, restored=False, freed=False, static_dispatch_inactive=False,
            mapping_unmapped=False, cleanup_error='SuspendThread (win32=5)', resident=True,
            publisher_pid=self.owner['pid'], publisher_creation_ticks=self.owner['creation_ticks'],
            capture_mode='RESIDENT_SHARED_BRIDGE_CONSUMER_PINNED', stop_reason='explicit_stop',
            cleanup_status='HOOKS_AND_ALLOCATION_RETAINED', installation_state='installed_cleanup_failed')
        save(folder/'CAPTURE.json', capture)
        stop = dict(allocation, stop_requested=True, any_adopted=False)
        stop.update(stop_change or {})
        save(folder/'STOP_REQUESTED.json', stop)
        discovery = SimpleNamespace(config=config, out=journal.root, session=root,
            publisher=self.owner, stop_requested=True)
        if formal_lane:
            marker=(journal.root if formal_lane=='local' else root/'cluster')/'FORMAL_START'
            marker.parent.mkdir(exist_ok=True)
            marker.touch()
        native_calls = []
        def invoke(command, *args):
            native_calls.append(command)
            self.assertEqual(args[:2], (self.pid, self.ticks))
            if command == '--request-stop': return dict(stop_requested=True)
            if command == '--publisher-done': return dict(publisher_done=True)
            self.assertEqual(command, '--recover')
            self.assertEqual(args[2:4], (allocation['module_base'], self.base))
            if not recover: raise RuntimeError('native recovery still retains allocation')
            receipt = dict(allocation, restored=True, freed=True, static_dispatch_inactive=True,
                mapping_unmapped=True, cleanup_error='')
            receipt.update(recovery_change or {})
            save(folder/'RECOVERY_RESULT.json', receipt)
            return dict(cleanup_status='restored_and_freed', restored=True, freed=True)
        native = SimpleNamespace(NATIVE=Path('never-executed-owner.exe'), invoke=invoke,
            payload=SimpleNamespace(ENTRY_RVA=1, EXIT_RVA_ARGUMENT='2',
                                    ENTRY_ORIGINAL=b'abcde', EXIT_HEX_ARGUMENT='abcde'))
        child = SimpleNamespace(returncode=2, poll=lambda: 2, communicate=lambda **_: ('', ''))
        primary = RuntimeError('g3 preparation helper failed before formal')
        import process_guard
        with self.assertRaises(RuntimeError) as raised:
            with journal.native_call(folder):
                try:
                    raise primary
                except RuntimeError as error:
                    bridge_support.save_diagnostic(save, journal.root/'ERROR.json',
                        dict(type=type(error).__name__, error=str(error)), error)
                    with patch.object(process_guard, 'current_identity', return_value=dict(self.owner)):
                        bridge_support.cleanup_preparation(native, self.pid, self.ticks, self.base,
                            child, folder, save, error, discovery=discovery)
                    raise
        self.assertIs(raised.exception, primary)
        self.assertEqual(json.loads((journal.root/'ERROR.json').read_text())['error'], str(primary))
        self.assertTrue(journal.attempts[0]['returned'])
        self.assertFalse(journal.formal_started)
        self.assertEqual(journal.worker_launches, 0)
        save(journal.root/'WORKER_EXIT.json', dict(pids=[], exit_codes=[], errors=[], transport=[]))
        return root, config, journal, client, calls, native_calls, primary

    def test_three_generations_preformal_helper_failure_recovers_after_two_normal_retires(self):
        root, config, journal, client, calls, native_calls, primary = self.failed_third_generation()
        self.assertTrue(primary.preparation_cleanup_result['cleanup_confirmed'])
        self.assertEqual(native_calls, ['--request-stop', '--publisher-done', '--recover'])
        with self.assertRaisesRegex(RuntimeError, 'outstanding callbacks/errors'):
            journal.finish(watcher_joined=False, cleanup_errors=[])
        self.assertFalse((journal.root/'RETIREMENT.json').exists())
        with self.assertRaisesRegex(RuntimeError, 'lane retirement evidence missing'):
            client.release()
        self.assertFalse(calls, 'no native release while the stop watcher is unjoined')
        proof = self.finish(root, config, journal, client)
        self.assertEqual(proof.flags, PREPARED_NO_WORKERS_PROOFS)
        self.assertFalse(proof.target_exited, 'live target retired by real recovery evidence')
        self.assertEqual(json.loads((journal.root/'ERROR.json').read_text())['error'], str(primary))

    def test_preparation_recovery_allows_peer_formal_but_rejects_own_formal(self):
        _, _, _, _, _, calls, primary=self.failed_third_generation(formal_lane='cluster')
        self.assertTrue(primary.preparation_cleanup_result['cleanup_confirmed'])
        self.assertEqual(calls,['--request-stop','--publisher-done','--recover'])
        self.root=Path(self.temp.name)/'own-formal'
        self.root.mkdir()
        _, _, _, _, _, calls, primary=self.failed_third_generation(formal_lane='local')
        self.assertFalse(primary.preparation_cleanup_result['cleanup_confirmed'])
        self.assertFalse(calls)

    def test_three_generations_failed_recovery_retains_lease_and_primary_error(self):
        _, _, journal, client, calls, native_calls, primary = self.failed_third_generation(recover=False)
        self.assertFalse(primary.preparation_cleanup_result['cleanup_confirmed'])
        self.assertEqual(native_calls, ['--request-stop', '--publisher-done', '--recover'])
        with self.assertRaisesRegex(RuntimeError, 'retains resources'):
            journal.finish(watcher_joined=True, cleanup_errors=[])
        with self.assertRaisesRegex(RuntimeError, 'lane retirement evidence missing'):
            client.release()
        self.assertFalse((journal.root/'RETIREMENT.json').exists())
        self.assertFalse(client.released)
        self.assertFalse(calls)
        self.assertEqual(json.loads((journal.root/'ERROR.json').read_text())['error'], str(primary))

    def test_three_generations_wrong_stop_identity_or_adoption_never_attempts_recovery(self):
        for change in (dict(pid=self.pid+1), dict(allocation_base=self.base+4096), dict(any_adopted=True)):
            with self.subTest(change=change):
                # Each incarnation uses fresh evidence, so stale g1/g2 receipts cannot satisfy g3.
                self.root = Path(self.temp.name)/str(len(list(Path(self.temp.name).iterdir())))
                self.root.mkdir()
                _, _, journal, client, calls, native_calls, primary = self.failed_third_generation(stop_change=change)
                self.assertFalse(primary.preparation_cleanup_result['cleanup_confirmed'])
                self.assertEqual(native_calls, [])
                with self.assertRaisesRegex(RuntimeError, 'retains resources'):
                    journal.finish(watcher_joined=True, cleanup_errors=[])
                self.assertFalse((journal.root/'RETIREMENT.json').exists())
                self.assertFalse(client.released)
                self.assertFalse(calls)

    def test_three_generations_incomplete_recovery_receipt_cannot_clear_barrier(self):
        _, _, journal, client, calls, _, primary = self.failed_third_generation(
            recovery_change=dict(static_dispatch_inactive=False))
        self.assertFalse(primary.preparation_cleanup_result['cleanup_confirmed'])
        with self.assertRaisesRegex(RuntimeError, 'retains resources'):
            journal.finish(watcher_joined=True, cleanup_errors=[])
        self.assertFalse((journal.root/'RETIREMENT.json').exists())
        self.assertFalse(client.released)
        self.assertFalse(calls)


class RecoveryResultLayoutTests(unittest.TestCase):
    """Replay R5 PID37740 identities/layout; native recovery I/O remains synthetic."""
    # Selected fields from the actual 2026-10-28 clean preparation receipt.
    # Unused mapping and remote-I/O counters are omitted from this portable fixture.
    PID, TICKS, MODULE, BASE = 37740, 134376364782317137, 591134720, 2701791232
    OWNER = dict(pid=15792, creation_ticks=134376365985717060)
    PATCH_DESCRIPTOR = json.loads('''{"pid":37740,"creation_ticks":134376364782317137,"module_base":591134720,"allocation_base":2701791232,"entry_address":591429269,"exit_address":591429298,"entry_original_hex":"8b4f108b442414","exit_original_hex":"c70601000000","entry_patch_hex":"e9668114009090","exit_patch_hex":"e98981140090","patches":[{"address":591429269,"original_hex":"8b4f108b442414","patch_hex":"e9668114009090"},{"address":591429298,"original_hex":"c70601000000","patch_hex":"e98981140090"},{"address":591444354,"original_hex":"83ec08dd1c24","patch_hex":"e9f946140090"},{"address":591444365,"original_hex":"8b078b4e20","patch_hex":"e92e471400"},{"address":591430159,"original_hex":"518b4c2430","patch_hex":"e9ec7e1400"},{"address":591429107,"original_hex":"8b501c3b542414","patch_hex":"e9488314009090"},{"address":591429156,"original_hex":"c70600000000","patch_hex":"e95783140090"},{"address":591867600,"original_hex":"515355568bf1","patch_hex":"e9ebd20d0090"},{"address":591430173,"original_hex":"8b55348b4204","patch_hex":"e9de7f140090"}]}''')

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.case = 0

    def seed(self, *, capture_updates=None, write_capture=True, result=None):
        self.case += 1
        root = self.root/str(self.case)
        folder = root/'local/preparation'
        folder.mkdir(parents=True)
        allocation = dict(pid=self.PID, creation_ticks=self.TICKS,
                          module_base=self.MODULE, allocation_base=self.BASE)
        save(folder/'ALLOCATED.json', allocation)
        save(folder/'recovery.json', self.PATCH_DESCRIPTOR)
        descriptor = (folder/'recovery.json').read_bytes()
        capture = dict(allocation, capture_mode='RESIDENT_SHARED_BRIDGE_CONSUMER_PINNED',
            resident=True, stop_reason='explicit_stop', installation_state='retired',
            target_exited_confirmed=False, restored=True, freed=True,
            static_dispatch_inactive=True, mapping_unmapped=True, error='', cleanup_error='')
        capture.update(capture_updates or {})
        if write_capture: save(folder/'CAPTURE.json', capture)
        if result is not None: save(folder/'RECOVERY_RESULT.json', dict(capture, **result))
        config = dict(pid=self.PID, creation_ticks=self.TICKS,
            native_lifecycle=dict(session=[1, 0, 1, 0], lease=[1, 0]))
        journal = LaneRetirementJournal(root, 'local', config, self.OWNER)
        with journal.native_call(folder): pass
        save(journal.root/'WORKER_EXIT.json', dict(pids=[], exit_codes=[], errors=[], transport=[]))
        client = LifecycleClient('synthetic-only', self.PID, self.TICKS,
            transport=SimpleNamespace(target_exited=lambda: False))
        client.session, client.lease, client.stop_token = (1, 0, 1, 0), (1, 0), (1, 0)
        client.owners = dict(local=(self.OWNER['pid'], self.OWNER['creation_ticks']))
        calls = []
        def rpc(operation, **kwargs):
            calls.append(operation)
            if operation == RETIRE_LANE:
                self.assertEqual(kwargs['proofs'], PREPARED_NO_WORKERS_PROOFS)
                return SimpleNamespace()
            self.assertEqual(operation, RELEASE)
            return SimpleNamespace(phase=7, words=[0]*24)
        client._call = rpc
        return folder, journal, client, calls, descriptor

    def retire(self, journal, client):
        journal.finish(watcher_joined=True, cleanup_errors=[])
        proof = verified_phase_retirement(journal.root.parent, 'local',
            SimpleNamespace(pid=self.OWNER['pid'], poll=lambda: 0),
            (self.OWNER['pid'], self.OWNER['creation_ticks']), self.PID, self.TICKS,
            client.session, client.lease)
        client.retire_lane('local', proof)
        client.release()
        self.assertTrue(client.released)
        return proof

    def recovery_native(self, folder, receipt):
        calls = []
        def invoke(command, *args):
            calls.append(command)
            self.assertEqual(args[:2], (self.PID, self.TICKS))
            if command == '--request-stop': return dict(stop_requested=True)
            if command == '--publisher-done': return dict(publisher_done=True)
            self.assertEqual(command, '--recover')
            self.assertEqual(args[2:4], (self.MODULE, self.BASE))
            if receipt is not None: save(folder/'RECOVERY_RESULT.json', receipt)
            return dict(cleanup_status='restored_and_freed', restored=True, freed=True)
        native = SimpleNamespace(invoke=invoke, payload=SimpleNamespace(
            ENTRY_RVA=self.PATCH_DESCRIPTOR['entry_address']-self.MODULE,
            EXIT_RVA_ARGUMENT=str(self.PATCH_DESCRIPTOR['exit_address']-self.MODULE),
            ENTRY_ORIGINAL=bytes.fromhex(self.PATCH_DESCRIPTOR['entry_original_hex']),
            EXIT_HEX_ARGUMENT=self.PATCH_DESCRIPTOR['exit_original_hex']))
        return native, calls

    def test_recorded_clean_capture_with_lowercase_descriptor_retires_without_recovery_result(self):
        folder, journal, client, calls, descriptor = self.seed()
        if os.name == 'nt':
            self.assertTrue(os.path.samefile(folder/'recovery.json', folder/'RECOVERY.json'))
        proof = self.retire(journal, client)
        self.assertEqual(calls, [RETIRE_LANE, RELEASE])
        self.assertIn(str(folder/'CAPTURE.json'), proof.files)
        self.assertFalse((folder/'RECOVERY_RESULT.json').exists())
        self.assertEqual((folder/'recovery.json').read_bytes(), descriptor)

    def test_failed_capture_and_distinct_recovery_result_retire_without_overwriting_descriptor(self):
        folder, journal, client, calls, descriptor = self.seed(capture_updates=dict(
            restored=False, freed=False, static_dispatch_inactive=False, mapping_unmapped=False,
            installation_state='installed_cleanup_failed', error='injected observer failure',
            cleanup_error='injected retained allocation'))
        result = dict(pid=self.PID, creation_ticks=self.TICKS, allocation_base=self.BASE,
            restored=True, freed=True, static_dispatch_inactive=True, mapping_unmapped=True,
            cleanup_error='')
        native, recovery_calls = self.recovery_native(folder, result)
        bridge_support._recover_stopped_preparation(native, self.PID, self.TICKS,
            self.BASE, folder, self.OWNER)
        proof = self.retire(journal, client)
        self.assertEqual(recovery_calls, ['--request-stop', '--publisher-done', '--recover'])
        self.assertEqual(calls, [RETIRE_LANE, RELEASE])
        self.assertIn(str(folder/'RECOVERY_RESULT.json'), proof.files)
        self.assertIn(str(folder/'CAPTURE.json'), proof.files)
        self.assertEqual(json.loads((folder/'CAPTURE.json').read_text())['error'], 'injected observer failure')
        self.assertEqual((folder/'recovery.json').read_bytes(), descriptor)

    def test_residual_or_wrong_identity_result_keeps_retirement_and_release_blocked(self):
        changes = [dict(**{flag: False}) for flag in
            ('restored', 'freed', 'static_dispatch_inactive', 'mapping_unmapped')]
        changes += [dict(pid=self.PID+1), dict(creation_ticks=self.TICKS+1),
                    dict(allocation_base=self.BASE+4096), dict(cleanup_error='allocation still retained')]
        for change in changes:
            with self.subTest(change=change):
                result = dict(restored=True, freed=True, static_dispatch_inactive=True,
                              mapping_unmapped=True, cleanup_error='')
                result.update(change)
                folder, journal, client, calls, descriptor = self.seed(
                    capture_updates=dict(restored=False, freed=False), result=result)
                with self.assertRaisesRegex(RuntimeError, 'retains resources|different allocation'):
                    journal.finish(watcher_joined=True, cleanup_errors=[])
                with self.assertRaisesRegex(RuntimeError, 'lane retirement evidence missing'):
                    client.release()
                self.assertFalse((journal.root/'RETIREMENT.json').exists())
                self.assertFalse(client.released)
                self.assertEqual(calls, [])
                self.assertEqual((folder/'recovery.json').read_bytes(), descriptor)

    def test_descriptor_only_cannot_substitute_for_missing_capture_or_recovery_result(self):
        folder, journal, client, calls, descriptor = self.seed(write_capture=False)
        native, _ = self.recovery_native(folder, None)
        with self.assertRaises(FileNotFoundError):
            bridge_support._recover_stopped_preparation(native, self.PID, self.TICKS,
                self.BASE, folder, self.OWNER)
        with self.assertRaises(FileNotFoundError):
            journal.finish(watcher_joined=True, cleanup_errors=[])
        with self.assertRaisesRegex(RuntimeError, 'lane retirement evidence missing'):
            client.release()
        self.assertFalse((journal.root/'RETIREMENT.json').exists())
        self.assertFalse(client.released)
        self.assertEqual(calls, [])
        self.assertEqual((folder/'recovery.json').read_bytes(), descriptor)


class PublisherCloseProofTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.closed = []
        class Handle:
            def __init__(inner, name, fail=False): inner.name, inner.fail = name, fail
            def close(inner):
                self.closed.append(inner.name)
                if inner.fail: raise OSError(inner.name+' close failed')
        self.Handle = Handle
        shared_path = contract.JOINT.parent/'ai-shared-batch-lock-20261024/publisher_connection.py'
        shared_node = next(n for n in ast.parse(shared_path.read_text()).body
                           if isinstance(n, ast.ClassDef) and n.name == 'Connection')
        self.shared_namespace = dict(Path=Path, json=json, _leases=set(), _lease_lock=threading.Lock())
        exec(compile(ast.Module(body=[shared_node], type_ignores=[]), str(shared_path), 'exec'),
             self.shared_namespace)
        self.Connection = self.shared_namespace['Connection']
        path = contract.JOINT/'publisher.py'
        node = next(n for n in ast.parse(path.read_text()).body
                    if isinstance(n, ast.ClassDef) and n.name == 'Publisher')
        namespace = dict(Connection=lambda allocation,out:self.Connection(allocation,out,variant=26),
                         plan_module=SimpleNamespace(close=lambda _: self.closed.append('geometry')))
        exec(compile(ast.Module(body=[node], type_ignores=[]), str(path), 'exec'), namespace)
        self.Publisher = namespace['Publisher']

    def make(self, fail_close=False):
        connection = self.Connection.__new__(self.Connection)
        connection.closed = connection.broken = False
        connection.process = None
        connection.operation_lock = self.Handle('operation_mutex', fail_close)
        connection.lease, connection.view = self.Handle('publisher_lease'), self.Handle('view')
        connection.lease_key = (42, 123, 456)
        self.shared_namespace['_leases'].add(connection.lease_key)
        connection.metrics, connection._shadows = dict(shadow_invalidations=0), {}
        connection.out = self.root
        publisher = self.Publisher.__new__(self.Publisher)
        publisher.connection, publisher.out = connection, self.root
        self.log_error = PermissionError('PACK_FAILURES write denied')
        publisher.save = lambda *args: (_ for _ in ()).throw(self.log_error)
        publisher.pack_failures = SimpleNamespace(snapshot=lambda: {})
        publisher.mailbox = SimpleNamespace(close=lambda _: self.closed.append('mailbox'))
        publisher.reader = None
        publisher.packet_file, publisher.proof_file = self.Handle('packet'), self.Handle('proof')
        publisher.receipt_file = self.Handle('receipt')
        publisher._close_history = lambda: self.closed.append('history')
        publisher.geometries = {}
        return publisher, connection

    def test_log_failure_keeps_first_error_but_real_closed_transport_allows_done(self):
        publisher, connection = self.make()
        with self.assertRaises(PermissionError) as caught: publisher.abort_transport()
        self.assertIs(caught.exception, self.log_error)
        self.assertTrue(connection.transport_closed)
        self.assertTrue(publisher.transport_closed)
        self.assertEqual(self.closed, ['mailbox', 'operation_mutex', 'publisher_lease', 'view',
                                       'packet', 'proof', 'receipt', 'history', 'geometry'])
        self.assertEqual(self.log_error.publisher_cleanup_errors[0]['operation'], 'pack_failure_log')
        # A failing constructor retains its actual instance for Publisher cleanup,
        # without a global owner registry or replacing the original exception.
        original = ValueError('constructor failed after view creation')
        self.shared_namespace['shared'] = SimpleNamespace(
            SharedView=lambda *a, **k: self.Handle('partial_view'),
            slot_size=lambda *a: (_ for _ in ()).throw(original))
        partial = self.Publisher.__new__(self.Publisher)
        partial.connection, partial.allocation, partial.out = None, {}, self.root
        with self.assertRaises(ValueError) as caught: partial.connect()
        self.assertIs(caught.exception, original)
        self.assertIs(partial.connection, original.publisher_connection)
        self.assertTrue(partial.transport_closed)
        self.assertFalse(self.shared_namespace['_leases'])

    def test_log_and_handle_close_failure_keep_all_errors_and_forbid_done(self):
        publisher, connection = self.make(fail_close=True)
        connection._save = lambda: (_ for _ in ()).throw(PermissionError('transport diagnostic denied'))
        with self.assertRaises(PermissionError) as caught: publisher.abort_transport()
        self.assertIs(caught.exception, self.log_error)
        self.assertTrue(connection.closed, 'legacy flag alone is not actual transport closure')
        self.assertIsNotNone(connection.operation_lock)
        self.assertFalse(connection.transport_closed)
        self.assertFalse(publisher.transport_closed)
        self.assertEqual([row['operation'] for row in self.log_error.publisher_cleanup_errors],
                         ['pack_failure_log', 'publisher_transport'])
        self.assertIn('operation_mutex close failed', self.log_error.publisher_cleanup_errors[1]['error'])
        self.assertEqual(self.log_error.publisher_cleanup_errors[1]['diagnostic_error'], 'transport diagnostic denied')
        self.assertEqual(self.closed[-4:], ['proof', 'receipt', 'history', 'geometry'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
