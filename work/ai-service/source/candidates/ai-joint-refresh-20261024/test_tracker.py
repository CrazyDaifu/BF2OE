"""Short host-only tests of the real Tracker, with owned-overlay/worker mocks."""
from collections import deque
import copy
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import sys
import time
import types
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent


def load_tracker():
    dependencies = {}
    for name in ('observe', 'payload', 'realtime_reader', 'mailbox', 'bridge_support'):
        dependencies[name] = types.ModuleType(name)
    dependencies['observe'].save = lambda *args, **kwargs: None
    dependencies['observe'].read = lambda *args, **kwargs: None
    dependencies['connection'] = types.ModuleType('connection')
    dependencies['connection'].Connection = object
    dependencies['service'] = types.ModuleType('service')
    dependencies['service'].Clock = object
    dependencies['service'].Service = object
    spec = importlib.util.spec_from_file_location('refresh_tracker_under_test', HERE/'cluster_runtime.py')
    module = importlib.util.module_from_spec(spec)
    with patch.dict(sys.modules, dependencies):
        spec.loader.exec_module(module)
    return module


RUNTIME = None
RESOURCE, OWNER, MANAGER, GRAPH, TREE = 0x30000, 0x40000, 0x50000, 0x60000, 0x70000
KEY = (GRAPH, 1)
ENTRY = dict(counts=dict(clusters=3, portals=4, weights=2),
             pointers=dict(clusters=0x80000, portals=0x90000, weights=0xA0000))


class Reader:
    def __init__(self):
        self.calls = []

    def read(self, address, size):
        self.calls.append((address, size))
        if (address, size) != (RESOURCE+8, 8):
            raise AssertionError(f'unexpected process read: {address:x}/{size}')
        return struct.pack('<2I', 4000, 256)


class Overlay:
    def __init__(self):
        self.snapshots = deque()
        self.calls = []

    def push(self, revision, vector=(1, 1, 1)):
        self.snapshots.append(dict(input_revision=revision,
            enabled_overlay=list(vector), identity=dict(owner=OWNER, manager=MANAGER, graph=GRAPH)))

    def read(self, reader, allocation, request):
        self.calls.append(dict(request_id=request['request_id'], generation=request['generation'],
            resource=request['resource'], allocation=allocation))
        if not self.snapshots:
            raise AssertionError('Tracker requested an unscripted overlay')
        value = self.snapshots.popleft()
        if isinstance(value, BaseException):
            raise value
        return copy.deepcopy(value)


class Service:
    def __init__(self):
        self.submissions = []
        self.envelopes = []

    def submit(self, batch, requests):
        self.submissions.append((batch, copy.deepcopy(requests)))
        return True

    def reply(self, batch, request_id, revision, marker):
        answer = dict(request_id=request_id, input_revision=revision,
                      status='found', marker=marker)
        self.envelopes.append(dict(received=batch+0.5,
            result=dict(graph_generation=77, batch_id=batch, results=[answer])))

    def drain(self):
        pending, self.envelopes = self.envelopes, []
        return pending


def event(kind, sequence, **words):
    value = dict(kind=kind, sequence_extended=sequence, tid=99,
                 **{f'w{i}': 0 for i in range(16)})
    value.update(words)
    return value


def input_event(sequence=1001):
    return event(1, sequence, w0=RESOURCE, w1=OWNER, w2=MANAGER, w3=GRAPH,
                 w4=0, w5=2, w6=0, w7=0, w8=0,
                 w9=0x3F800000, w10=0, w11=0, w12=TREE, w14=1)


def ready_event(sequence=1003):
    return event(2, sequence, w0=RESOURCE, w1=GRAPH,
        w2=ENTRY['counts']['clusters'], w3=ENTRY['pointers']['clusters'],
        w4=ENTRY['counts']['portals'], w5=ENTRY['pointers']['portals'],
        w8=ENTRY['counts']['weights'], w9=ENTRY['pointers']['weights'],
        w10=1, w11=0xB0000, w12=0xB0020, w13=1)


def rejection(reason=20, cookie=1):
    return dict(reject_reason=reason, cookie=cookie)


class TrackerTests(unittest.TestCase):
    def setUp(self):
        global RUNTIME
        if RUNTIME is None:
            RUNTIME = load_tracker()
        self.reader, self.overlay, self.service = Reader(), Overlay(), Service()
        RUNTIME.overlay = self.overlay
        self.tracker = RUNTIME.Tracker(self.reader,
            {KEY: dict(entry=copy.deepcopy(ENTRY), generation=77)}, {KEY: self.service}, 0x18000000)

    def initial(self, revision=1, vector=(1, 1, 1)):
        self.overlay.push(revision, vector)
        self.tracker.process([input_event(), ready_event()])
        return self.tracker.requests[1001]

    def test_initial_dispatch_binds_owned_input_and_original_request(self):
        request = self.initial(4, (1, 0, 1))
        self.assertEqual((request['request_id'], request['generation'], request['ready_sequence']),
                         (1001, 1001, 1003))
        self.assertEqual((request['resource'], request['owner'], request['manager'], request['tree']),
                         (RESOURCE, OWNER, MANAGER, TREE))
        self.assertEqual((request['max_iterations'], request['max_depth']), (4000, 256))
        self.assertEqual(self.tracker.attempts, {1: (1001, 4)})
        self.assertEqual(self.tracker.counts['dispatched'], 1)
        self.assertEqual(self.service.submissions[0][1][0]['enabled_overlay'], [1, 0, 1])
        self.assertIs(self.tracker.active[RESOURCE], request)

    def refresh_case(self, reason):
        request = self.initial(1, (1, 0, 1))
        identity = tuple(request[key] for key in ('generation', 'ready_sequence', 'resource', 'owner', 'manager'))
        request['reply'], request['handled'] = {'old': True}, True
        self.overlay.push(2, (1, 1, 1))
        self.tracker.refresh(request, rejection(reason))
        self.assertEqual(tuple(request[key] for key in ('generation', 'ready_sequence', 'resource', 'owner', 'manager')), identity)
        self.assertEqual((request['batch'], request['input_revision'], request['retry_count']), (2, 2, 1))
        self.assertNotIn('reply', request)
        self.assertNotIn('handled', request)
        self.assertEqual(self.tracker.attempts, {1: (1001, 1), 2: (1001, 2)})
        self.assertEqual(request['refresh_events'][0]['reason'], reason)
        self.assertEqual(self.tracker.counts['redispatched'], 1)
        self.assertEqual(self.service.submissions[0][1][0]['enabled_overlay'], [1, 0, 1])
        self.assertEqual(self.service.submissions[1][1][0]['enabled_overlay'], [1, 1, 1])

    def test_reason20_refresh(self):
        self.refresh_case(20)

    def test_reason21_refresh(self):
        self.refresh_case(21)

    def test_same_or_lower_revision_is_explicit_error_without_dispatch(self):
        request = self.initial(5)
        for revision in (5, 4):
            with self.subTest(revision=revision):
                self.overlay.push(revision, (1, 0, 1))
                with self.assertRaisesRegex(ValueError, 'newer owner-owned enabled revision'):
                    self.tracker.refresh(request, rejection())
                self.assertEqual((request['batch'], request['input_revision']), (1, 5))
                self.assertEqual(len(self.service.submissions), 1)
                self.assertNotIn('retry_count', request)

    def test_late_old_batch_reply_never_overwrites_new_reply(self):
        request = self.initial(1, (1, 0, 1))
        self.overlay.push(2)
        self.tracker.refresh(request, rejection())
        self.service.reply(2, 1001, 2, 'new')
        self.tracker.drain()
        self.service.reply(1, 1001, 1, 'old')
        self.tracker.drain()
        self.assertEqual(request['reply']['marker'], 'new')
        self.assertEqual((request['reply']['input_revision'], request['received']), (2, 2.5))
        self.assertEqual(self.tracker.counts['stale_reply'], 1)
        self.assertEqual(self.tracker.counts['replies'], 1)

    def test_newer_revision_with_unchanged_bool_vector_is_explicit_error(self):
        request = self.initial(5, (1, 0, 1))
        self.overlay.push(6, (1, 0, 1))
        with self.assertRaisesRegex(ValueError, 'changed enabled truth values'):
            self.tracker.refresh(request, rejection())
        self.assertEqual((request['batch'], request['input_revision']), (1, 5))
        self.assertEqual(len(self.service.submissions), 1)
        self.assertNotIn('retry_count', request)

    def test_old_reply_arriving_before_new_reply_is_not_attached(self):
        request = self.initial(1, (1, 0, 1))
        self.overlay.push(2)
        self.tracker.refresh(request, rejection())
        self.service.reply(1, 1001, 1, 'old')
        self.tracker.drain()
        self.assertNotIn('reply', request)
        self.service.reply(2, 1001, 2, 'new')
        self.tracker.drain()
        self.assertEqual(request['reply']['marker'], 'new')
        self.assertEqual(self.tracker.counts['stale_reply'], 1)

    def test_wrong_revision_in_current_batch_is_not_relabelled(self):
        request = self.initial(1)
        self.service.reply(1, 1001, 2, 'invalid')
        with self.assertRaisesRegex(ValueError, 'attempt/revision identity'):
            self.tracker.drain()
        self.assertNotIn('reply', request)

    def test_cancelled_request_does_not_read_overlay_or_redispatch(self):
        request = self.initial()
        self.tracker.process([event(7, 1005, w0=RESOURCE, w10=OWNER)])
        self.assertTrue(request['retired'])
        self.tracker.refresh(request, rejection())
        self.assertEqual(len(self.overlay.calls), 1)
        self.assertEqual(len(self.service.submissions), 1)
        self.assertEqual(self.tracker.counts['refresh_after_retirement'], 1)

    def test_reused_resource_does_not_redispatch_old_generation(self):
        old = self.initial()
        self.overlay.push(1)
        self.tracker.process([input_event(2001), ready_event(2003)])
        current = self.tracker.requests[2001]
        self.assertIs(self.tracker.active[RESOURCE], current)
        self.tracker.refresh(old, rejection())
        self.assertEqual(len(self.overlay.calls), 2)
        self.assertEqual(len(self.service.submissions), 2)
        self.assertEqual(current['generation'], 2001)
        self.assertEqual(self.tracker.counts['refresh_after_retirement'], 1)

    def test_overlay_owner_guard_error_does_not_dispatch(self):
        request = self.initial()
        self.overlay.snapshots.append(ValueError('native generation was cancelled before event drain'))
        with self.assertRaisesRegex(ValueError, 'native generation was cancelled'):
            self.tracker.refresh(request, rejection())
        self.assertEqual(len(self.service.submissions), 1)
        self.assertEqual((request['batch'], request['input_revision']), (1, 1))

    def test_eight_refreshes_then_explicit_exception_without_ninth_dispatch(self):
        request = self.initial()
        for retry in range(1, 9):
            self.overlay.push(retry+1, (1, (retry+1) % 2, 1))
            self.tracker.refresh(request, rejection(20 if retry % 2 else 21, retry))
        self.assertEqual((request['retry_count'], request['input_revision']), (8, 9))
        with self.assertRaisesRegex(ValueError, 'eight times'):
            self.tracker.refresh(request, rejection())
        self.assertEqual(len(self.overlay.calls), 9)
        self.assertEqual(len(self.service.submissions), 9)
        self.assertEqual((self.tracker.counts['dispatched'], self.tracker.counts['redispatched']), (9, 8))
        self.assertEqual((request['generation'], request['ready_sequence']), (1001, 1003))


def require_validation():
    """Read this short gate's latest receipt; never import/run the component."""
    receipts = sorted((HERE/'fixture-results').glob('tracker-*/RESULT.json'))
    if not receipts:
        raise RuntimeError('Tracker validation is missing; run test_tracker.py')
    path = receipts[-1]
    receipt = json.loads(path.read_text(encoding='utf-8'))
    cases = sorted(name for name in dir(TrackerTests) if name.startswith('test_'))
    if (not receipt.get('passed') or receipt.get('component') != 'Tracker'
            or receipt.get('failures') or receipt.get('errors')
            or receipt.get('tests_run') != len(cases) or sorted(receipt.get('cases', [])) != cases
            or Path(receipt.get('real_component', '')).resolve() != (HERE/'cluster_runtime.py').resolve()):
        raise RuntimeError('Latest Tracker validation did not pass the current case set: '+str(path))
    identities = {name: hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper()
                  for name in ('test_tracker.py', 'cluster_runtime.py')}
    if receipt.get('code_identities') != identities:
        raise RuntimeError('Tracker validation is stale for current code; run test_tracker.py')
    return dict(passed=True, tests_run=receipt['tests_run'], receipt=str(path),
                code_identities=identities)


def main():
    out = HERE/'fixture-results'/f'tracker-{time.time_ns()}'
    out.mkdir(parents=True)
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(TrackerTests)
    names = [test.id().split('.')[-1] for test in suite]
    report = io.StringIO()
    result = unittest.TextTestRunner(stream=report, verbosity=2).run(suite)
    (out/'unittest.txt').write_text(report.getvalue(), encoding='utf-8')
    receipt = dict(passed=result.wasSuccessful(), tests_run=result.testsRun,
        real_component=str(HERE/'cluster_runtime.py'), component='Tracker',
        code_identities={name: hashlib.sha256((HERE/name).read_bytes()).hexdigest().upper()
                         for name in ('test_tracker.py', 'cluster_runtime.py')},
        cases=names, failures=[dict(test=test.id(), traceback=trace) for test, trace in result.failures],
        errors=[dict(test=test.id(), traceback=trace) for test, trace in result.errors],
        scope='Host-only Tracker tests; imports, owned overlay, process reader and Service mocked. No game, native payload, IPC or performance acceptance.')
    (out/'RESULT.json').write_text(json.dumps(receipt, indent=2, ensure_ascii=False), encoding='utf-8')
    print(report.getvalue(), end='')
    print(f'Results: {out}')
    return 0 if result.wasSuccessful() else 1


if __name__ == '__main__':
    raise SystemExit(main())
