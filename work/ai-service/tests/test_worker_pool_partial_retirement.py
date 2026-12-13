"""Partial owned worker construction uses the real lane shutdown/retirement path."""
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parent
JOINT = HERE.parent/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import worker_pool
from ail2_command_pipe import LaneRetirementJournal
import test_lane_target_exit as lane_fixture

spec = importlib.util.spec_from_file_location('_partial_pool_graphs', JOINT/'test_worker_pool.py')
graphs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(graphs)
TEMP = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP.mkdir(parents=True, exist_ok=True)


def save(path, value):
    Path(path).write_text(json.dumps(value), encoding='utf-8')


class PartialPoolRetirementTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def prepared_lane(self, lane):
        root = self.root/lane
        root.mkdir()
        out = root/lane
        preparation = out/'preparation'
        preparation.mkdir(parents=True)
        config = dict(pid=2772, creation_ticks=134379215231046873,
                      native_lifecycle=dict(session=[3, 0, 3, 0], lease=[3, 0]))
        owner = dict(pid=34544, creation_ticks=134379216557340521)
        journal = LaneRetirementJournal(root, lane, config, owner)
        allocation = dict(pid=config['pid'], creation_ticks=config['creation_ticks'],
                          allocation_base=2135035904, module_base=759431168)
        save(preparation/'ALLOCATED.json', allocation)
        save(preparation/'CAPTURE.json', dict(allocation, restored=True, freed=True,
            static_dispatch_inactive=True, mapping_unmapped=True, error='', cleanup_error=''))
        with journal.native_call(preparation):
            pass
        graph = out/'graph.bin'
        (graphs.local_graph if lane == 'local' else graphs.cluster_graph)(graph, 1)
        maps = {(1, 11): dict(generation=1, graph=graph, graph_file=graph)}
        return out, maps, journal

    def shutdown(self, out, journal, owned, error, *, services=None):
        harness = lane_fixture.LaneTargetExitTests('test_closed_reader_with_live_target_retires_without_exit_claim')
        harness.setUp()
        self.addCleanup(harness.doCleanups)
        harness.work_error = error
        harness.ns.update(out=out, retirement=journal, services=services or {}, owned_workers=owned)
        def diagnostic(_save, path, value, primary):
            harness.diagnostics.append((path.name, value, primary))
            save(path, value)
        harness.ns['bridge_support'].save_diagnostic = diagnostic
        with self.assertRaisesRegex(RuntimeError, str(error)):
            harness.ns['shutdown']()
        return harness

    def test_stop_before_second_worker_records_real_bye_and_retires_both_lanes(self):
        for lane in ('local', 'cluster'):
            with self.subTest(lane=lane):
                out, maps, journal = self.prepared_lane(lane)
                owned = []
                calls = 0
                def before_worker():
                    nonlocal calls
                    calls += 1
                    if calls == 2:
                        raise RuntimeError('STOP before second worker')
                    journal.before_worker()
                with self.assertRaisesRegex(RuntimeError, 'STOP before second worker') as raised:
                    worker_pool.SharedPool(lane, graphs.LOCAL_EXE if lane == 'local' else graphs.CLUSTER_EXE,
                        maps, graphs.pool_module.LOCAL.legacy.Clock(), out, before_worker,
                        owned_workers=owned)
                self.assertEqual(journal.worker_launches, 1)
                self.assertEqual(len(owned), 1)
                self.addCleanup(owned[0].finish)
                self.assertIsNone(owned[0].process.poll())
                self.shutdown(out, journal, owned, raised.exception)
                record = json.loads((out/'WORKER_EXIT.json').read_text())
                self.assertEqual(record['pids'], [owned[0].process.pid])
                self.assertEqual(record['exit_codes'], [0])
                self.assertEqual(record['errors'], [])
                self.assertTrue(record['transport'][0]['quit_acknowledged'])
                self.assertEqual(record['transport'][0]['pending_batches'], 0)
                receipt = owned[0].lifetime_receipt
                self.assertTrue(receipt['process_exited'] and receipt['pipes_closed'])
                self.assertEqual(receipt['live_threads'], [])
                retirement = json.loads((out/'RETIREMENT.json').read_text())
                self.assertEqual(retirement['worker_launches'], 1)
                self.assertEqual(retirement['worker_state'], 'bye-joined')
                self.assertFalse(retirement['formal_started'])

    def test_second_constructor_failure_keeps_first_exit_and_does_not_forge_second_bye(self):
        out, maps, journal = self.prepared_lane('local')
        owned = []
        factory = worker_pool.ManagedPhysicalService
        failed = []
        calls = 0
        def construct(*args):
            nonlocal calls
            calls += 1
            if calls == 2:
                service = factory.__new__(factory)
                failed.append(service)
                def reject_ready(worker):
                    worker.errors.put('second constructor failed')
                    worker.ready.set()
                with mock.patch.object(worker_pool.PhysicalService, '_read', reject_ready):
                    factory.__init__(service, *args)
                raise AssertionError('failed READY unexpectedly constructed')
            return factory(*args)
        with mock.patch.object(worker_pool, 'ManagedPhysicalService', side_effect=construct):
            with self.assertRaisesRegex(RuntimeError, 'second constructor failed') as raised:
                worker_pool.SharedPool('local', graphs.LOCAL_EXE, maps,
                    graphs.pool_module.LOCAL.legacy.Clock(), out, journal.before_worker,
                    owned_workers=owned)
        self.assertEqual(journal.worker_launches, 2)
        self.assertEqual(len(owned), 1)
        self.assertEqual(len(failed), 1)
        self.assertIsNotNone(failed[0].process.poll())
        self.assertTrue(failed[0].lifetime_receipt['process_exited'])
        self.assertTrue(failed[0].lifetime_receipt['pipes_closed'])
        self.assertEqual(failed[0].lifetime_receipt['live_threads'], [])
        self.addCleanup(owned[0].finish)
        self.shutdown(out, journal, owned, raised.exception)
        record = json.loads((out/'WORKER_EXIT.json').read_text())
        self.assertEqual(record['pids'], [owned[0].process.pid])
        self.assertEqual(record['exit_codes'], [0])
        self.assertTrue(record['transport'][0]['quit_acknowledged'])
        self.assertFalse((out/'RETIREMENT.json').exists())
        blocked = json.loads((out/'RETIREMENT_BLOCKED.json').read_text())
        self.assertEqual(blocked['error'], 'worker construction/join receipts incomplete')

    def test_cleanup_failure_is_reported_and_never_authorizes_retirement(self):
        out, maps, journal = self.prepared_lane('local')
        owned = []
        def before_worker():
            if owned:
                raise RuntimeError('STOP during construction')
            journal.before_worker()
        with self.assertRaisesRegex(RuntimeError, 'STOP during construction') as raised:
            worker_pool.SharedPool('local', graphs.LOCAL_EXE, maps,
                graphs.pool_module.LOCAL.legacy.Clock(), out, before_worker, owned_workers=owned)
        worker = owned[0]
        finish = worker.finish
        self.addCleanup(finish)
        with mock.patch.object(worker, 'finish', side_effect=RuntimeError('fixture join failure')):
            self.shutdown(out, journal, owned, raised.exception)
        record = json.loads((out/'WORKER_EXIT.json').read_text())
        self.assertEqual(record['pids'], [worker.process.pid])
        self.assertEqual(record['exit_codes'], [None])
        self.assertEqual(record['errors'], ['fixture join failure'])
        self.assertFalse(record['transport'][0]['quit_acknowledged'])
        self.assertFalse((out/'RETIREMENT.json').exists())
        self.assertTrue((out/'WORKER_CLEANUP_ERROR.json').exists())

    def test_successful_pool_and_owned_ledger_report_each_physical_worker_once(self):
        out, maps, journal = self.prepared_lane('local')
        owned = []
        pool = worker_pool.SharedPool('local', graphs.LOCAL_EXE, maps,
            graphs.pool_module.LOCAL.legacy.Clock(), out, journal.before_worker, owned_workers=owned)
        self.addCleanup(pool.finish)
        self.assertEqual(worker_pool.physical_services(pool.endpoints, owned=owned), owned)
        self.shutdown(out, journal, owned, RuntimeError('fixture work failure'), services=pool.endpoints)
        record = json.loads((out/'WORKER_EXIT.json').read_text())
        self.assertEqual(record['pids'], [worker.process.pid for worker in owned])
        self.assertEqual(record['exit_codes'], [0, 0])
        self.assertTrue((out/'RETIREMENT.json').exists())


if __name__ == '__main__':
    unittest.main(verbosity=2)
