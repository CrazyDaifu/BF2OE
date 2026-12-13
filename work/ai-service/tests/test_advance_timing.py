"""Owned native-event fixtures through production runtime seams; no game I/O."""
import argparse
from collections import Counter
import copy
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE = Path(__file__).resolve().parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
FIXTURES = SERVICE/'tests/fixtures/advance_timing'
TEMP = SERVICE.parents[1]/'temp/ai-perf-r13-20261028/host-timing/tests'
TEMP.mkdir(parents=True, exist_ok=True)
for path in (JOINT, JOINT.parent/'ai-path-expanded-20261023',
             JOINT.parent/'ai-local-controller-20261023'):
    sys.path.insert(0, str(path))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


local = load('_advance_local_runtime', JOINT/'local_runtime.py')
sys.path.insert(0, str(JOINT.parent/'ai-cluster-pending-20261023'))
cluster = load('_advance_cluster_runtime', JOINT/'cluster_runtime.py')
cluster.realtime_reader = load('_advance_cluster_reader',
    JOINT.parent/'ai-cluster-goal-terminal-20261024/realtime_reader.py')
timing = load('_advance_host_measurement',
    JOINT.parent/'ai-native-timing-20261028/advance_timing.py')
import runtime_telemetry
from runtime_telemetry import (local_sample, ClusterCounters, TimingSamples, initialize_advance_timing,
                              close_advance_timing, advance_sample)
from telemetry_component import LaneTelemetry, SessionTelemetry

ALLOCATION = dict(pid=42, creation_ticks=123456, module_base=0x10000000,
                  allocation_base=0x30000000, mapping_nonce=789)


class NoEngineReads:
    metrics = {}

    def read(self, *_):
        raise AssertionError('timing/tracker fixture must not read game memory')


class RecordingTracker:
    def __init__(self, identity):
        self.advance_timing = timing.AdvanceTiming(identity)
        self.received = []
        self.calls = 0

    def process(self, events, *_):
        self.calls += 1
        self.received.extend(events)


def event(seq, kind, *, tid=7, resource=100, stack=200, tsc=1000, aux=3, path=1):
    e = dict(sequence=seq, sequence_extended=seq, kind=kind, tid=tid,
             tsc=tsc, aux=aux, rva=0, raw=b'')
    e.update((f'w{i}', 0) for i in range(16))
    e.update(w0=resource, w12=stack, w13=timing.TAG | path, w14=1200, w15=0)
    return e


class AdvanceTimingTests(unittest.TestCase):
    def identity(self, lane):
        return timing.allocation_identity(ALLOCATION, lane)

    def feed(self, lane, tracker, events, identity=None):
        identity = self.identity(lane) if identity is None else identity
        if lane == 'local':
            local.process_events(tracker, events,
                lambda *_: self.fail('unexpected worker dispatch'), lambda: {}, identity)
        else:
            cluster.process_events(tracker, events, identity)

    def pair(self, path=1):
        return [event(1, 3, path=path), event(3, 4, tsc=1500)]

    def recording(self, lane='local'):
        return RecordingTracker(self.identity(lane))

    def decoded(self, lane, name):
        raw = (FIXTURES/name).read_bytes()
        class Owned:
            def read(self, address, size):
                offset = address-ALLOCATION['allocation_base']
                if offset < 64:
                    return raw[offset:offset+size]
                offset = 64+offset-0x10000
                return raw[offset:offset+size]
        reader = local.realtime_reader if lane == 'local' else cluster.realtime_reader
        return reader.drain(Owned(), ALLOCATION['allocation_base'], {})

    def real_tracker(self, lane):
        if lane == 'local':
            tracker = local.Tracker({}, ALLOCATION['module_base'], NoEngineReads()).bind(ALLOCATION)
            tracker.timing = TimingSamples()
        else:
            tracker = cluster.Tracker(NoEngineReads(), {}, {}, ALLOCATION['allocation_base'])
        tracker.advance_timing = timing.AdvanceTiming(self.identity(lane))
        return tracker

    def test_owned_x86_fixtures_via_real_readers_and_runtime_trackers(self):
        rows = [('local', 'actual-native-timed.bin', 'native'),
                ('local', 'actual-pending-timed.bin', 'pending'),
                ('local', 'actual-adopt-seam.bin', 'adopt'),
                ('local', 'actual-actual-return-timed.bin', 'native'),
                ('cluster', 'cluster-actual-native-timed.bin', 'native'),
                ('cluster', 'cluster-actual-pending-timed.bin', 'pending'),
                ('cluster', 'cluster-actual-adopt-seam.bin', 'adopt')]
        for lane, filename, name in rows:
            with self.subTest(lane=lane, filename=filename):
                events = self.decoded(lane, filename)
                self.assertEqual(len(events), 2)
                saved = copy.deepcopy(events)
                tracker, baseline = self.real_tracker(lane), self.real_tracker(lane)
                # Exercise the real local first_advance writer too, rather
                # than comparing only the no-active-request event path.
                for current in (tracker, baseline):
                    row = dict(request_id=1, resource=events[0]['w0'], owner=1)
                    current.requests[1] = row
                    current.active[row['resource']] = row
                if lane == 'local':
                    baseline.process(events, lambda *_: self.fail('dispatch'), lambda: {})
                else:
                    baseline.process(events)
                # Feed across separate polls, including the final end drain.
                self.feed(lane, tracker, events[:1])
                self.assertEqual(tracker.advance_timing.snapshot()['pending'], 1)
                self.feed(lane, tracker, events[1:])
                result = tracker.advance_timing.snapshot()
                self.assertEqual(result['counts'][name], 1)
                self.assertGreater(result['totalTicks'][name+'_envelope'], 0)
                self.assertEqual(events, saved)
                for field in ('requests', 'active', 'events'):
                    self.assertEqual(getattr(tracker, field), getattr(baseline, field))
                if lane == 'local':
                    self.assertIn('first_advance', tracker.requests[1])
                counters = 'counters' if lane == 'local' else 'counts'
                self.assertEqual(getattr(tracker, counters), getattr(baseline, counters))

    def test_marker_comes_only_from_begin_and_three_paths_accumulate(self):
        for lane in ('local', 'cluster'):
            tracker = self.recording(lane)
            for index, name in enumerate(('native', 'pending', 'adopt')):
                pair = self.pair(index+1)
                for e in pair:e['sequence_extended'] += index*4
                pair[1].update(w13=0xFFFFFFFF, w14=0xFFFFFFFF, w15=0xFFFFFFFF)
                self.feed(lane, tracker, pair)
                s = tracker.advance_timing.snapshot()
                self.assertEqual(s['counts'][name], 1)
                self.assertEqual(s['totalTicks'][name+'_begin'], 200)
                self.assertEqual(s['totalTicks'][name+'_continuation'], 300)

    def test_schema_migration_and_backwards_exclude_only_the_span(self):
        mutations = [('w13', 0, 0, 'schema'), ('w13', timing.TAG|4, 0, 'schema'),
                     ('w13', timing.TAG|0x81, 0, 'migration'),
                     ('aux', 4, 1, 'migration'), ('tsc', 0, 0, 'tsc'),
                     ('w14', 999, 0, 'tsc'), ('w14', 1501, 0, 'tsc'),
                     ('tsc', 900, 1, 'tsc')]
        for field, value, index, reason in mutations:
            tracker = self.recording()
            pair = self.pair();pair[index][field] = value
            self.feed('local', tracker, pair)
            self.assertEqual(tracker.advance_timing.counts['rejected_'+reason], 1)
            self.assertEqual(tracker.advance_timing.counts['native'], 0)
            self.assertEqual(tracker.received, pair)

    def test_reentry_excludes_both_spans_across_polls(self):
        tracker = self.recording()
        rows = [event(1, 3), event(3, 3, resource=101, stack=201),
                event(5, 4, resource=101, stack=201, tsc=1400), event(7, 4, tsc=1500)]
        for e in rows:self.feed('local', tracker, [e])
        self.assertEqual(tracker.advance_timing.counts['rejected_reentry'], 2)
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        self.assertEqual(tracker.received, rows)

    def test_two_threads_interleave_without_reentry(self):
        tracker = self.recording()
        self.feed('local', tracker, [event(1, 3), event(3, 3, tid=8),
            event(5, 4, tid=8, tsc=1400), event(7, 4, tsc=1500)])
        self.assertEqual(tracker.advance_timing.counts['native'], 2)

    def test_resource_generation_cancel_release_exclude_unfinished_span(self):
        for kind in (1, 2, 6, 7, 8):
            tracker = self.recording()
            self.feed('local', tracker, [event(1, 3)])
            self.feed('local', tracker, [event(3, kind), event(5, 4, tsc=1500)])
            self.assertEqual(tracker.advance_timing.counts['rejected_resource_changed'], 1)
            self.assertEqual(tracker.advance_timing.counts['native'], 0)

    def test_gap_does_not_resume_inside_a_lost_outer_call(self):
        tracker = self.recording()
        rows = [event(1, 3), event(5, 3, stack=201),
                event(7, 4, stack=201, tsc=1400), event(9, 4, tsc=1500)]
        self.feed('local', tracker, rows)
        self.assertEqual(tracker.advance_timing.invalidated, 'gap')
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        self.feed('local', tracker, [event(11, 3), event(13, 4, tsc=1500)])
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        self.assertEqual(len(tracker.received), 6)

    def test_depth_capacity_does_not_resume_in_nested_call(self):
        tracker = self.recording()
        rows = [event(2*i+1, 3, stack=200+i) for i in range(18)]
        rows.append(event(37, 4, stack=217, tsc=1500))
        self.feed('local', tracker, rows)
        self.assertEqual(tracker.advance_timing.invalidated, 'reentry_capacity')
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        self.assertEqual(tracker.advance_timing.snapshot()['pending'], 0)
        self.assertEqual(tracker.received, rows)

    def test_thread_capacity_does_not_resume_an_untracked_thread(self):
        tracker = self.recording()
        rows = [event(2*i+1, 3, tid=i) for i in range(129)]
        rows += [event(259, 4, tid=0, tsc=1500), event(261, 3, tid=128, stack=201),
                 event(263, 4, tid=128, stack=201, tsc=1500)]
        self.feed('local', tracker, rows)
        self.assertEqual(tracker.advance_timing.invalidated, 'thread_capacity')
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        self.assertEqual(tracker.advance_timing.snapshot()['pending'], 0)
        self.assertEqual(tracker.received, rows)

    def test_foreign_session_and_identity_mismatch_never_change_tracker_feed(self):
        for lane in ('local', 'cluster'):
            tracker = self.recording(lane)
            self.feed(lane, tracker, [event(1, 3)])
            self.feed(lane, tracker, [event(3, 4, tsc=1500)], ('foreign',))
            self.assertEqual(tracker.advance_timing.invalidated, 'session')
            self.assertEqual(len(tracker.received), 2)
            for field in ('w0', 'w12'):
                tracker = self.recording(lane);pair = self.pair();pair[1][field] += 1
                self.feed(lane, tracker, pair)
                self.assertEqual(tracker.advance_timing.invalidated, 'identity')
                self.assertEqual(tracker.advance_timing.counts['native'], 0)

    def test_missing_pairs_close_and_new_allocation_cannot_resume_old_one(self):
        tracker = self.recording()
        self.feed('local', tracker, [event(1, 3)])
        tracker.advance_timing.close();tracker.advance_timing.close()
        self.feed('local', tracker, [event(3, 4, tsc=1500)])
        self.assertEqual(tracker.advance_timing.counts['rejected_missing_end'], 1)
        self.assertEqual(tracker.advance_timing.counts['native'], 0)
        fresh = self.recording();self.feed('local', fresh, self.pair())
        self.assertEqual(fresh.advance_timing.counts['native'], 1)
        orphan = self.recording();self.feed('local', orphan, [event(1, 4)])
        self.assertEqual(orphan.advance_timing.invalidated, 'unpaired_end')

    def test_already_completed_totals_survive_later_gap(self):
        tracker = self.recording();self.feed('local', tracker, self.pair())
        self.feed('local', tracker, [event(7, 3)])
        s = tracker.advance_timing.snapshot()
        self.assertEqual(s['counts']['native'], 1)
        self.assertEqual(s['totalTicks']['native_envelope'], 500)
        self.assertEqual(s['invalidated'], 'gap')

    def test_process_exception_and_malformed_timing_still_feed_both_trackers(self):
        class Broken:
            calls = 0
            def process(self, *_):
                self.calls += 1
                raise RuntimeError('owned observer failure')
        for lane in ('local', 'cluster'):
            tracker = self.recording(lane); observer = Broken()
            tracker.advance_timing = observer
            pair = self.pair();self.feed(lane, tracker, pair)
            self.assertEqual(tracker.received, pair)
            self.assertEqual(tracker.calls, 1)
            self.assertEqual(advance_sample(tracker)['operation'], 'process')
            self.assertIsNone(tracker.advance_timing)
            self.feed(lane, tracker, pair)
            self.assertEqual(tracker.received, pair+pair)
            self.assertEqual(tracker.calls, 2)
            self.assertEqual(observer.calls, 1)
            for field, value in (('w14', None), ('w14', 'bad'), ('w13', None), (None, None)):
                tracker = self.recording(lane);pair = self.pair()
                if field is None:del pair[0]['w14']
                else:pair[0][field] = value
                self.feed(lane, tracker, pair)
                self.assertEqual(tracker.received, pair)
                self.assertEqual(tracker.calls, 1)
                self.assertEqual(advance_sample(tracker)['invalidated'], 'observer_exception')

    def test_production_initialization_binds_both_lane_seams(self):
        for lane in ('local', 'cluster'):
            tracker = self.recording(lane)
            identity = initialize_advance_timing(tracker, ALLOCATION, lane)
            self.assertEqual(identity, self.identity(lane))
            self.feed(lane, tracker, self.pair(), identity)
            self.assertEqual(advance_sample(tracker)['counts']['native'], 1)
            self.assertEqual(tracker.calls, 1)

    def test_identity_and_constructor_failure_leave_core_tracker_running(self):
        for lane in ('local', 'cluster'):
            missing_identity = dict(ALLOCATION);missing_identity.pop('module_base')
            tracker = self.recording(lane)
            self.assertIsNone(initialize_advance_timing(tracker, missing_identity, lane))
            self.assertEqual(advance_sample(tracker)['errorType'], 'KeyError')
            self.assertEqual(advance_sample(tracker)['operation'], 'initialize')
            self.feed(lane, tracker, self.pair())
            self.assertEqual(tracker.received, self.pair())
            self.assertEqual(tracker.calls, 1)
            for name in ('allocation_identity', 'AdvanceTiming'):
                tracker = self.recording(lane)
                with patch.object(runtime_telemetry, name, side_effect=ValueError('owned init failure')):
                    self.assertIsNone(initialize_advance_timing(tracker, ALLOCATION, lane))
                self.assertIsNone(tracker.advance_timing)
                self.assertEqual(advance_sample(tracker)['operation'], 'initialize')
                self.feed(lane, tracker, self.pair())
                self.assertEqual(tracker.received, self.pair())
                self.assertEqual(tracker.calls, 1)

    def test_close_and_snapshot_exceptions_are_isolated_in_real_sample_paths(self):
        class Broken:
            def close(self):raise RuntimeError('owned close failure')
            def snapshot(self):raise RuntimeError('owned snapshot failure')
        for lane in ('local', 'cluster'):
            for operation in ('close', 'snapshot'):
                tracker = self.real_tracker(lane)
                self.feed(lane, tracker, self.pair())
                state = copy.deepcopy((tracker.requests, tracker.active, tracker.events))
                tracker.advance_timing = Broken()
                if operation == 'close':close_advance_timing(tracker)
                if lane == 'local':
                    publisher = SimpleNamespace(counters=Counter(), slots={},
                        connection=None, rejections={})
                    value = local_sample(tracker, publisher, NoEngineReads(), {}, {})
                else:
                    value = ClusterCounters().sample(tracker, NoEngineReads(), None, {}, {}, {})
                self.assertEqual(value['advanceTiming']['operation'], operation)
                self.assertEqual(value['advanceTiming']['errorType'], 'RuntimeError')
                self.assertEqual(value['advanceTiming']['invalidated'], 'observer_exception')
                self.assertIsNone(tracker.advance_timing)
                self.assertEqual((tracker.requests, tracker.active, tracker.events), state)
                # Final SUMMARY uses the same protected accessor.
                self.assertEqual(advance_sample(tracker), value['advanceTiming'])

    def test_low_frequency_local_cluster_and_supervisor_keep_elapsed_ticks(self):
        with tempfile.TemporaryDirectory(dir=TEMP) as directory:
            for lane in ('local', 'cluster'):
                tracker = self.real_tracker(lane)
                self.feed(lane, tracker, self.pair())
                tracker.advance_timing.close()
                if lane == 'local':
                    publisher = SimpleNamespace(counters=Counter(), slots={},
                        connection=None, rejections={})
                    sample = lambda: local_sample(tracker, publisher, NoEngineReads(), {}, {})
                else:
                    online = ClusterCounters()
                    sample = lambda: online.sample(tracker, NoEngineReads(), None, {}, {}, {})
                writer = LaneTelemetry(directory, pid=42, creation_ticks=123456,
                    nonce='owned-timing', lane=lane, source_kind='product-live')
                self.assertTrue(writer.emit_due(sample, force=True).written)
                lane_value = json.loads((Path(directory)/(lane+'.json')).read_bytes())
                self.assertEqual(lane_value['advanceTiming']['totalTicks']['native_envelope'], 500)
                self.assertTrue(lane_value['advanceTiming']['closed'])
                self.assertIn('not thread CPU', lane_value['advanceTiming']['observation'])
            session = SessionTelemetry(directory, pid=42, creation_ticks=123456,
                nonce='owned-timing', source_kind='product-live', validation_mode='normal-compact')
            session.emit_due(force=True)
            value = json.loads((Path(directory)/'AI_TELEMETRY.json').read_bytes())
            for lane in ('local', 'cluster'):
                self.assertEqual(value['lanes'][lane]['advanceTiming']['counts']['native'], 1)

    def test_runtime_source_wires_seam_and_final_summary(self):
        # The functions called above must remain on the actual live paths.
        for lane in ('local', 'cluster'):
            source = (JOINT/(lane+'_runtime.py')).read_text(encoding='utf-8')
            self.assertIn('process_events(tracker,events,', source)
            self.assertIn('initialize_advance_timing(tracker,', source)
            self.assertIn('close_advance_timing(tracker)', source)
            self.assertIn('observe_advance_events(tracker,events,timing_identity)', source)
            self.assertNotIn('tracker.advance_timing.snapshot()', source)
            self.assertNotIn('tracker.advance_timing.close()', source)
            self.assertIn('advanceTiming', source)
        import runtime_components
        for name in ('advance_timing.py', 'timing_codegen.py'):
            self.assertIn('ai-native-timing-20261028/'+name, runtime_components.EXTRA_FILES)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--result-json', type=Path)
    args = parser.parse_args()
    result = unittest.TextTestRunner(verbosity=2).run(
        unittest.defaultTestLoader.loadTestsFromTestCase(AdvanceTimingTests))
    if args.result_json:
        args.result_json.parent.mkdir(parents=True, exist_ok=True)
        args.result_json.write_text(json.dumps(dict(passed=result.wasSuccessful(),
            testsRun=result.testsRun, failures=len(result.failures), errors=len(result.errors),
            scope='owned x86 events via production readers and runtime tracker seams; no game or thread CPU measurement'), indent=2), encoding='utf-8')
    raise SystemExit(not result.wasSuccessful())
