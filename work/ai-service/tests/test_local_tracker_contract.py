"""Selected local tracker and formal-error retirement contracts, without native I/O.

Compile the production local classes/function unchanged from their AST so Linux
never imports WinDLL-backed publisher/observer modules. Actual selected pending,
material, retention and retirement-journal code run against private byte fixtures.
"""
import ast
from collections import deque
import copy
import json
import os
from pathlib import Path
import queue
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback
from types import ModuleType, SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE = Path(__file__).resolve().parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import bridge_support
import runtime_components
import retention
from runtime_telemetry import TimingSamples
from ail2_command_pipe import LaneRetirementJournal, _native_cleanup
from flow_ledger import FlowLedger

TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)
FIXTURE = bridge_support.load('_tracker_contract_fixture',
    JOINT.parent/'ai-local-pending-host-20261024/test_policy.py')


def pure_runtime():
    path = JOINT/'local_runtime.py'
    tree = ast.parse(path.read_text(encoding='utf-8'), filename=str(path))
    names = {'LocalHistory', 'LocalRollingTracker', 'read', 'process_events', 'live_phase'}
    nodes = [node for node in tree.body if
        (isinstance(node, (ast.ClassDef, ast.FunctionDef)) and node.name in names) or
        (isinstance(node, ast.ImportFrom) and node.module in
            ('runtime_telemetry', 'idle_poll', 'worker_pool', 'controller_timing')) or
        (isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'Tracker'
                                            for t in node.targets))]
    module = ModuleType('_pure_local_runtime')
    module.__dict__.update(Path=Path, deque=deque, json=json, queue=queue, struct=struct,
        subprocess=subprocess, sys=sys, threading=threading, time=time, os=os,
        traceback=traceback, bridge_support=bridge_support,
        runtime_components=runtime_components, retention=retention,
        TimingSamples=TimingSamples,
        SESSION_GUARD=object(), TELEMETRY=None, VALIDATION_DEBUG=False)
    exec(compile(ast.Module(body=nodes, type_ignores=[]), str(path), 'exec'), module.__dict__)
    return module


def save(path, value):
    Path(path).write_text(json.dumps(value), encoding='utf-8')


class TrackerContractTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.runtime = pure_runtime()

    def tracker(self):
        reader = FIXTURE.OwnedReader()
        tracker = self.runtime.LocalRollingTracker(FIXTURE.mapping(), FIXTURE.MODULE,
                                                   reader, self.root).bind(FIXTURE.BASE)
        self.addCleanup(tracker.history.close)
        publisher = SimpleNamespace(flow=FlowLedger(), pending=deque(), slots={})
        return tracker, reader, publisher

    def test_selected_controller_is_bound_before_rolling_subclass_definition(self):
        tracker, reader, _ = self.tracker()
        self.assertIs(self.runtime.LocalRollingTracker.__bases__[0], self.runtime.Tracker)
        self.assertEqual(Path(sys.modules['runtime_components'].path('local', 'controller')),
                         JOINT.parent/'ai-local-pending-host-20261024/controller.py')
        self.assertTrue(tracker.pending_summary()['bound'])
        # There must not be a second, ineffective post-definition controller selection.
        lane = ast.parse((JOINT/'lane.py').read_text(encoding='utf-8'))
        self.assertFalse(any(isinstance(n, ast.Assign) and any(isinstance(t, ast.Attribute)
            and t.attr == 'Tracker' for t in n.targets) for n in ast.walk(lane)))
        with self.assertRaisesRegex(ValueError, 'different pending allocation'):
            tracker.bind(FIXTURE.BASE + 0x10000)

    def test_real_held_dispatch_material_echo_and_exact_retirement(self):
        tracker, reader, publisher = self.tracker()
        sent = []
        tracker.process(FIXTURE.events(), lambda *args: sent.append(copy.deepcopy(args)) or True,
                        FIXTURE.PolicyTests.now)
        self.assertEqual(tracker.counters['dispatched'], 1)
        self.assertTrue(tracker.requests[1]['async_held'])
        self.assertEqual(tracker.requests[1]['owner'], 13)
        self.assertIsNone(tracker.pending_failure())
        key, batch, jobs = sent[0]
        self.assertIn('material_overrides', jobs[0])
        retired = dict(FIXTURE.event(7, 5), w10=13)
        tracker.process([retired], lambda *args: False, FIXTURE.PolicyTests.now)
        self.assertEqual(tracker.compact(publisher), 0, 'outstanding worker reply is protected')
        answer = dict(jobs[0], status='found', polygon_path=[0, 1, 2])
        envelope = dict(result=dict(batch_id=batch, graph_generation=1, results=[answer]),
                        received=FIXTURE.PolicyTests.now())
        tracker.receive(key, envelope)
        self.assertEqual(tracker.compact(publisher), 0, 'unoffered reply is protected')
        tracker.take_new_replies()
        publisher.slots[0] = dict(request_id=1)
        publisher.flow.mark(tracker.requests[1], 'published_awaiting_proof')
        self.assertEqual(tracker.compact(publisher), 0, 'unreleased mailbox is protected')
        publisher.slots.clear()
        publisher.flow.mark(tracker.requests[1], 'native_retired_unused')
        self.assertEqual(tracker.compact(publisher), 1)
        self.assertTrue(tracker.tombstones.contains(1))
        self.assertEqual(tracker.pending_summary()['actual_held_requests'], 1)
        with self.assertRaisesRegex(ValueError, 'unknown response batch'):
            tracker.receive(key, envelope)

    def test_mismatched_owner_never_becomes_retirement_proof(self):
        tracker, _, publisher = self.tracker()
        tracker.process([FIXTURE.events()[0], dict(FIXTURE.event(7, 5), w10=99)],
                        lambda *args: False, FIXTURE.PolicyTests.now)
        self.assertNotIn('retirement_evidence', tracker.requests[1])
        self.assertEqual(tracker.compact(publisher), 0)
        self.assertFalse(tracker.tombstones.contains(1))

    def test_every_request_in_one_batch_survives_compaction_until_attempt_drains(self):
        tracker, _, publisher = self.tracker()
        # Both native-retired requests are otherwise archivable. A batch-keyed
        # comprehension would keep only the last request and wrongly delete 1.
        tracker.active.clear()
        tracker.requests.clear()
        for rid in (1, 2):
            request = dict(request_id=rid, resource=100+rid, owner=200+rid,
                generation=3, retired=True, retirement_evidence=dict(
                    kind=7, request_id=rid, resource=100+rid, owner=200+rid,
                    generation=3, sequence=300+rid))
            tracker.requests[rid] = request
            tracker.retired_candidates.append(rid)
            tracker.retired_candidate_ids.add(rid)
            publisher.flow.mark(request, 'native_retired_unused')
        tracker.batches[17] = dict(requests=[1, 2])
        self.assertEqual(tracker.compact(publisher), 0)
        self.assertEqual(set(tracker.requests), {1, 2})
        self.assertFalse(tracker.tombstones.contains(1))
        self.assertFalse(tracker.tombstones.contains(2))
        tracker.batches.clear()
        self.assertEqual(tracker.compact(publisher), 2)
        self.assertTrue(tracker.tombstones.contains(1))
        self.assertTrue(tracker.tombstones.contains(2))

    def test_missing_inflight_request_reports_tombstone_and_keeps_remaining_reply_unmutated(self):
        tracker, _, _ = self.tracker()
        sent = []
        tracker.process(FIXTURE.events(), lambda *args: sent.append(copy.deepcopy(args)) or True,
                        FIXTURE.PolicyTests.now)
        key, batch, jobs = sent[0]
        tracker.batches[batch]['requests'].append(2)
        tracker.tombstones.rows[2] = (123, 456, 7, 8, 9)
        answers = [dict(jobs[0], status='found', polygon_path=[0, 1, 2]),
                   dict(jobs[0], request_id=2, status='found', polygon_path=[0, 1, 2])]
        envelope = dict(result=dict(batch_id=batch, graph_generation=1, results=answers),
                        received=FIXTURE.PolicyTests.now())
        with self.assertRaisesRegex(RuntimeError, r"already removed:.*request_id.*2.*tombstone_generation.*7"):
            tracker.receive(key, envelope)
        self.assertIn(batch, tracker.batches)
        self.assertNotIn('reply', tracker.requests[1])
        self.assertEqual(tracker.take_new_replies(), [])

    def test_pending_fault_and_final_header_are_not_masked_by_rolling_wrapper(self):
        tracker, reader, _ = self.tracker()
        tracker.process(FIXTURE.events(), lambda *args: False, FIXTURE.PolicyTests.now)
        self.assertEqual(tracker.pending_failure()['reason'], 'held_not_dispatched')
        tracker.stop_pending()
        calls = list(reader.calls)
        tracker.observe_final_header(bytes(reader.header))
        self.assertEqual(reader.calls, calls, 'no freed-view read during final-header inspection')
        self.assertTrue(tracker.pending_summary()['final_header_observed'])
        self.assertEqual(tracker.pending_failure(stopping=True)['reason'], 'held_not_dispatched')


class FormalFailureTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.pid, self.ticks = 42, 123
        self.primary = ValueError('after-tracker-bind-sentinel')
        self.calls = []

    def setup_lane(self, lane, clean=True):
        out = self.root/lane
        folder = out/('capture' if lane == 'local' else 'formal')
        folder.mkdir(parents=True)
        save(folder/'ALLOCATED.json', dict(pid=self.pid, creation_ticks=self.ticks,
                                           allocation_base=FIXTURE.BASE))
        save(folder/'EXPECTATION.json', dict(identity=dict(aidll_base=FIXTURE.MODULE)))
        save(folder/'CAPTURE.json', dict(pid=self.pid, creation_ticks=self.ticks,
            restored=True, freed=clean, static_dispatch_inactive=True, mapping_unmapped=clean))
        journal = LaneRetirementJournal(self.root, lane, {}, {})
        return out, folder, journal

    def local_failure(self, *, resident=True, exits=True, clean=True):
        out, folder, journal = self.setup_lane('local', clean)
        runtime = pure_runtime()
        runtime.SESSION_GUARD = object() if resident else None
        class Child:
            stdout = iter(['Results: '+str(folder)+'\n'])
            returncode = None
            pid = 100
            def poll(self): return self.returncode
            def wait(self, timeout=None):
                if not exits: raise subprocess.TimeoutExpired('offline-wrapper', timeout)
                self.returncode = 1
                return self.returncode
        child = Child()
        publisher = SimpleNamespace(done=False, transport_closed=True)
        def finish(): publisher.done = True
        publisher.finish = finish
        runtime.Publisher = lambda *args: publisher
        runtime.native = SimpleNamespace(invoke=lambda *args: self.calls.append(args))
        runtime.plan_module = SimpleNamespace(load_geometry=lambda *args: (_ for _ in ()).throw(self.primary))
        runtime.save = save
        runtime.mailbox = None
        def offline_stop_unpublished_capture(native,pid,ticks,base,child,primary):
            result=dict(pid=pid,creation_ticks=ticks,allocation_base=base,
                stop_requested=True,publisher_done=True,child_returned=exits,
                signal_attempts={},last_signal_errors={})
            if exits:
                child.returncode=1
                result['child_exit_code']=1
            else:
                result['error']='unpublished capture owner has not exited; mapping retained'
            return result
        cleanup_patch=patch.object(runtime.bridge_support,'stop_unpublished_capture',
                                   side_effect=offline_stop_unpublished_capture)
        with patch.object(runtime.subprocess, 'Popen', return_value=child):
            with cleanup_patch:
                with self.assertRaisesRegex(ValueError, 'after-tracker-bind-sentinel') as error:
                    with journal.native_call(folder, formal=True):
                        runtime.live_phase(self.pid, 0, out, FIXTURE.mapping(), {}, None,
                            SimpleNamespace(creation_ticks=self.ticks), command=['offline-wrapper'])
        self.assertIs(error.exception, self.primary)
        self.assertTrue((out/'LIVE_READY.json').exists(), 'selected tracker must complete real bind')
        self.assertEqual(self.calls[0][0], '--request-stop')
        self.assertEqual(journal.attempts[0]['returned'], exits)
        return folder, journal

    def test_resident_failure_after_bind_records_real_child_return(self):
        _, journal = self.local_failure()
        self.assertTrue(self.primary.native_process_returned)
        self.assertEqual(self.primary.native_process_exit_code, 1)
        self.assertTrue(_native_cleanup(journal.root, journal.attempts, self.pid, self.ticks))

    def test_nonresident_uses_same_selected_tracker_contract(self):
        self.local_failure(resident=False)

    def test_live_local_child_stays_unreturned_and_blocks_retirement(self):
        _, journal = self.local_failure(exits=False)
        self.assertFalse(hasattr(self.primary, 'native_process_returned'))
        with self.assertRaisesRegex(RuntimeError, 'has not returned'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

    def test_local_exit_does_not_erase_real_unfreed_allocation(self):
        _, journal = self.local_failure(clean=False)
        with self.assertRaisesRegex(RuntimeError, 'retains resources'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

    def cluster_failure(self, *, exits=True, clean=True):
        out, folder, journal = self.setup_lane('cluster', clean)
        class Child:
            returncode = None
            def poll(self): return self.returncode
            def communicate(self, timeout=None):
                if not exits: raise subprocess.TimeoutExpired('offline-owner', timeout)
                self.returncode = 1
                return '', ''
        child = Child()
        path = JOINT/'cluster_runtime.py'
        function = next(n for n in ast.parse(path.read_text(encoding='utf-8')).body
                        if isinstance(n, ast.FunctionDef) and n.name == 'phase')
        block = next(n for n in function.body if isinstance(n, ast.Try) and n.finalbody)
        # Use the production handler/finally unchanged; only its body is the injected fault.
        block = copy.deepcopy(block)
        block.body = ast.parse('raise primary').body
        wrapper = ast.FunctionDef(name='exercise', args=ast.arguments(posonlyargs=[], args=[],
            kwonlyargs=[], kw_defaults=[], defaults=[]), body=[block], decorator_list=[])
        namespace = dict(primary=self.primary, error=None, tracker=None, connection=None,
            preparation=False, child=child, out=folder, save=save, read=lambda p: json.loads(p.read_text()),
            observe=SimpleNamespace(invoke=lambda *args: self.calls.append(args)),
            pid=self.pid, ticks=self.ticks, base=FIXTURE.BASE, seconds=0,
            RESIDENT_CONFIG=dict(resident=True), bridge_support=bridge_support,
            subprocess=subprocess, traceback=traceback, pending={},
            evidence=SimpleNamespace(record=lambda *args,**kwargs:None,close=lambda:None))
        exec(compile(ast.fix_missing_locations(ast.Module(body=[wrapper], type_ignores=[])),
                     str(path), 'exec'), namespace)
        with self.assertRaisesRegex(ValueError, 'after-tracker-bind-sentinel') as error:
            with journal.native_call(folder, formal=True): namespace['exercise']()
        self.assertIs(error.exception, self.primary)
        self.assertEqual(self.calls[0][0], '--request-stop')
        self.assertEqual(journal.attempts[0]['returned'], exits)
        return journal

    def test_cluster_formal_exception_records_return_but_requires_clean_capture(self):
        journal = self.cluster_failure()
        self.assertTrue(_native_cleanup(journal.root, journal.attempts, self.pid, self.ticks))

    def test_live_cluster_child_stays_unreturned(self):
        journal = self.cluster_failure(exits=False)
        self.assertFalse(hasattr(self.primary, 'native_process_returned'))
        with self.assertRaisesRegex(RuntimeError, 'has not returned'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)

    def test_cluster_exit_does_not_imply_release(self):
        journal = self.cluster_failure(clean=False)
        with self.assertRaisesRegex(RuntimeError, 'retains resources'):
            _native_cleanup(journal.root, journal.attempts, self.pid, self.ticks)


if __name__ == '__main__':
    unittest.main(verbosity=2)
