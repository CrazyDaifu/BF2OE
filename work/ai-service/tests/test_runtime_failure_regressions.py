"""Offline runtime regressions; synthetic processes/IPC, no native or game I/O."""
from collections import Counter
import ast
import copy
import importlib.util
import json
import os
import queue
from pathlib import Path
import sys
import tempfile
import threading
import time
import traceback
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE = Path(__file__).resolve().parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import product_controller as controller
from runtime_telemetry import TimingSamples, local_sample
from telemetry_component import LaneTelemetry

TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


class RuntimeFailureRegressions(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)

    def test_rolling_request_compaction_keeps_real_local_sample_monotonic(self):
        held = dict(held_ready=2, held_skip=3, fault_counts=0,
                    actual_held_requests=2, active_held=1)
        tracker = SimpleNamespace(requests={1: {}, 2: {}}, total_requests=2, timing=TimingSamples(),
                                  counters=Counter(), pending_summary=lambda: dict(held))
        publisher = SimpleNamespace(counters=Counter(), slots={}, connection=None, rejections={})
        writer = LaneTelemetry(self.root, pid=42, creation_ticks=123, nonce='offline', lane='local')
        sample = lambda: local_sample(tracker, publisher, SimpleNamespace(metrics={}), {}, {})
        self.assertTrue(writer.emit_due(sample, force=True).written)
        tracker.requests.pop(1)
        tracker.total_requests = 3
        held['active_held'] = 0
        self.assertTrue(writer.emit_due(sample, force=True).written)
        self.assertEqual(read(self.root/'local.json')['counters']['requestsObserved'], 3)
        tracker.total_requests = 1
        with self.assertRaisesRegex(ValueError, 'requestsObserved'):
            writer.emit_due(sample, force=True)

    def test_ordinary_tracker_without_rolling_total_retains_observed_count(self):
        held = dict(held_ready=0, held_skip=0, fault_counts=0,
                    actual_held_requests=0, active_held=0)
        tracker = SimpleNamespace(requests={1: {}}, counters=Counter(), timing=TimingSamples(),
                                  pending_summary=lambda: held)
        publisher = SimpleNamespace(counters=Counter(), slots={}, connection=None, rejections={})
        self.assertEqual(local_sample(tracker, publisher, SimpleNamespace(metrics={}), {}, {})
                         ['counters']['requestsObserved'], 1)

    def test_observed_held_request_total_survives_retirement_and_duplicate_ready(self):
        path = JOINT.parent/'ai-local-pending-host-20261024/controller.py'
        spec = importlib.util.spec_from_file_location('runtime_regression_pending_tracker', path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        tracker = module.Tracker({}, 0x10000, object()).bind(0x10000)
        tracker._pending_snapshot = {}
        request = dict(resource=0x50000, owner=0x60000, manager=0x70000,
                       ready_event=dict(sequence_extended=1, tid=0x80000))
        tracker.requests[1] = request
        with patch.object(module.hold_state, 'match_state', return_value=dict(held=True, status='held')):
            tracker._compatible(request, request['ready_event'], None)
            tracker._compatible(request, request['ready_event'], None)
        self.assertEqual(tracker.pending_summary()['actual_held_requests'], 1)
        tracker.requests.clear()  # the rolling owner archives this retired row
        self.assertEqual(tracker.pending_summary()['actual_held_requests'], 1)
        self.assertEqual(tracker.pending_summary()['held_requests'], 0)

    def test_pipe_flood_cannot_hide_failure_or_let_stale_running_replace_it(self):
        import process_guard
        import native_lifecycle_pipe
        import affinity_component
        import ail2_command_pipe
        states = []
        cleanup_observations = []
        end = time.monotonic() + .75
        ready = dict(type='map_ready', generation=7, module_token=dict(low=1, high=2),
                     session_nonce=dict(low=3, high=4), lease_id=dict(low=5, high=6))
        service_root = self.root/'service'
        binding = service_root/'source/candidates/ai-joint-cancel-race-20261024/live_binding.json'
        binding.parent.mkdir(parents=True)
        binding.write_text('{}')
        (service_root/'PRODUCT_RUNTIME_MANIFEST.json').write_text('{}')
        root = self.root/'watch'

        class Guard:
            def __init__(self, *_): pass
            def alive(self): return time.monotonic() < end
            def close(self): pass

        class Pipe:
            first = True
            def __init__(self, *_args, **_kwargs): pass
            def receive(self):
                if self.first:
                    self.first = False
                    return dict(ready)
                raise OSError('pipe-sentinel-232')
            def close(self): pass

        class Client:
            owners = {}
            released = False
            stop_token = None
            target_exit_confirmed = False
            retired = set()
            transport = SimpleNamespace(close=lambda: None)
            def __init__(self, *_): pass
            def from_ready_event(self, _): pass
            def leased_event(self, event): return event
            def diagnostics(self): return {}
            def finish_unstarted(self, **_kwargs):
                files = list((root/'sessions').glob('*.failure.json'))
                cleanup_observations.extend(read(path) for path in files)
                time.sleep(.15)
                raise RuntimeError('cleanup-sentinel')

        def fail_start(**_kwargs):
            raise ValueError('generation-primary-sentinel')

        original_write = controller._write_watch_state
        def capture(*args, **kwargs):
            value=original_write(*args, **kwargs)
            states.append(value)
            return value

        activity = dict(state='running', lanes={name:dict(dispatched=3, successAdopted=1)
                                               for name in ('local', 'cluster')})
        with patch.object(process_guard, 'ProcessGuard', Guard), \
             patch.object(process_guard, 'current_identity', return_value=dict(pid=43, creation_ticks=124)), \
             patch.object(native_lifecycle_pipe, 'NamedPipeServer', Pipe), \
             patch.object(affinity_component, 'set_controller_affinity', return_value=dict(status='confirmed')), \
             patch.object(ail2_command_pipe, 'LifecycleClient', Client), \
             patch.object(controller, 'start_service', side_effect=fail_start), \
             patch.object(controller, '_activity_snapshot', return_value=activity), \
             patch.object(controller, '_write_watch_state', side_effect=capture):
            controller.watch_service(pid=42, creation_ticks=123, session_root=root,
                                     pipe_name='synthetic-only', service_root=service_root)
        failed = [i for i, row in enumerate(states) if row['state'] == 'failed']
        self.assertTrue(failed, 'pipe errors starved the completed-generation check')
        self.assertTrue(cleanup_observations, 'primary failure was not durable before cleanup')
        self.assertEqual(cleanup_observations[0]['generation'], 7)
        self.assertIn('Traceback', cleanup_observations[0]['exception'])
        self.assertIn('generation-primary-sentinel', cleanup_observations[0]['exception'])
        self.assertFalse(any(row['state'].startswith('running') for row in states[failed[0]:]))
        last = states[-1]
        self.assertIn('generation-primary-sentinel', last['first_exception'])
        self.assertIn('cleanup-sentinel', last['cleanup_error'])
        self.assertIn('Traceback', last['cleanup_error'])
        self.assertIn('pipe-sentinel-232', last['pipe_error'])
        self.assertNotIn('cleanup-sentinel', last['first_exception'])

    def test_failure_record_access_denied_does_not_replace_primary(self):
        with patch.object(Path, 'open', side_effect=PermissionError('denied-sentinel')):
            record = controller._record_generation_error(self.root/'session', 42, 123, 7,
                                                        'ValueError: primary\nTraceback primary')
        self.assertEqual(record['exception'], 'ValueError: primary\nTraceback primary')
        self.assertEqual(record['generation'], 7)
        self.assertIn('PermissionError: denied-sentinel', record['record_write_error'])

    def test_early_admission_failure_is_reported_before_preflight_cleanup(self):
        import process_guard
        import product_live_adapter
        order = []
        event = dict(type='map_ready', abi=2, pid=42, creation_ticks=123, generation=7,
                     module_token=dict(low=1, high=2), session_nonce=dict(low=3, high=4),
                     lease_id=dict(low=5, high=6), native_receipt='offline')
        def end_preflight():
            order.append('cleanup-started')
            raise RuntimeError('preflight-cleanup-sentinel')
        client = SimpleNamespace(session=(1, 2, 3, 4), lease=(5, 6),
                                 begin_preflight=lambda: None, end_preflight=end_preflight)
        host = SimpleNamespace(close=lambda: order.append('host-closed'))
        def primary(exception):
            self.assertIn('early-Control-sentinel', exception)
            self.assertIn('Traceback', exception)
            order.append('primary-persisted')
        def cleanup(exception):
            self.assertIn('preflight-cleanup-sentinel', exception)
            self.assertIn('Traceback', exception)
            order.append('cleanup-recorded')
        with patch.object(process_guard, 'ProcessGuard', return_value=host), \
             patch.object(product_live_adapter, 'ProductAdapter', side_effect=ValueError('early-Control-sentinel')), \
             self.assertRaisesRegex(ValueError, 'early-Control-sentinel'):
            controller.start_service(pid=42, creation_ticks=123, session=self.root/'early',
                native_event=event, host_identity=dict(pid=43, creation_ticks=124),
                native_lifecycle=client, failure_callback=primary, cleanup_callback=cleanup)
        self.assertEqual(order, ['primary-persisted', 'cleanup-started', 'cleanup-recorded', 'host-closed'])

    def test_lane_cleanup_preserves_primary_and_run_propagates_its_trace(self):
        import lane
        import run
        folder = self.root/'local'
        folder.mkdir()
        try:
            raise ValueError('lane-primary-sentinel')
        except ValueError as exc:
            primary = dict(type=type(exc).__name__, error=str(exc), traceback=traceback.format_exc())
        lane.save_first_error(folder, primary)
        lane.save_first_error(folder, dict(type='CleanupError', error='secondary-cleanup'))
        self.assertEqual(read(folder/'ERROR.json'), primary)
        self.assertEqual(run.lane_failure(self.root, 'local'), 'local: '+primary['traceback'])

    def test_lane_error_file_access_denied_still_requests_stop_and_preserves_exception(self):
        import lane
        source=(JOINT/'lane.py').read_text(encoding='utf-8')
        function=next(node for node in ast.parse(source).body
                      if isinstance(node,ast.FunctionDef) and node.name=='main')
        handler=next(node for node in ast.walk(function) if isinstance(node,ast.ExceptHandler)
                     and node.name=='exc' and 'save_first_error' in ast.get_source_segment(source,node))
        body=ast.parse("raise ValueError('lane-primary-sentinel')").body
        block=ast.Try(body=body,handlers=[copy.deepcopy(handler)],orelse=[],finalbody=[])
        wrapper=ast.FunctionDef(name='exercise',args=ast.arguments(posonlyargs=[],args=[],
            kwonlyargs=[],kw_defaults=[],defaults=[]),body=[block],decorator_list=[])
        namespace=dict(config=dict(service_mode=False),target_admission_entered=True,out=self.root,
                       session=self.root,traceback=traceback,save_first_error=lane.save_first_error)
        exec(compile(ast.fix_missing_locations(ast.Module(body=[wrapper],type_ignores=[])),
                     'lane.py','exec'),namespace)
        with patch.object(lane,'save',side_effect=PermissionError('lane-ERROR-write-denied')), \
             self.assertRaisesRegex(ValueError,'lane-primary-sentinel') as raised:
            namespace['exercise']()
        self.assertTrue((self.root/'STOP').is_file())
        self.assertIn('lane-ERROR-write-denied',raised.exception.diagnostic_write_error)

    def test_run_reports_primary_before_cleanup_and_callback_failure_is_separate(self):
        import run
        order = []
        config = dict(service_mode=True, resident=True, seconds=0, pid=42, creation_ticks=123,
                      host_identity=dict(pid=43, creation_ticks=124))
        host = SimpleNamespace(identity=lambda: config['host_identity'], alive=lambda: True)
        adapter = SimpleNamespace(reconcile_previous=lambda _: None,
                                  check_live=lambda *a, **k: dict(debug=False),
                                  confirm_native_retired=lambda *a: None)
        stop_requests=[]
        def request_stop(**kwargs):
            stop_requests.append(kwargs)
            order.append('cleanup-stop')
        client = SimpleNamespace(preflight_open=True, owners={}, target_exit_confirmed=False, session=(1, 2, 3, 4),
                                 lease=(5, 6), stop_token=(7, 8), released=False,
                                 lane_environment=lambda _: {},
                                 end_preflight=lambda: order.append('cleanup-preflight'),
                                 request_stop=request_stop,
                                 release=lambda: order.append('cleanup-release'))
        telemetry = SimpleNamespace(transition=lambda *a, **k: None, emit_due=lambda *a, **k: None,
                                    finalize=lambda *a, **k: None, path='offline', last_error=None,
                                    monitor_path='offline', monitor_error=None, monitor_writes=0,
                                    rate_evidence_path='offline', valid_rate_intervals=0,
                                    rate_evidence_error=None)
        def report(exception):
            order.append('primary-record')
            self.assertIn('spawn-primary-sentinel', exception)
            self.assertIn('Traceback', exception)
            raise PermissionError('callback-write-denied')
        original_save = run.save
        def save_with_denied_error(path, value):
            if Path(path).name == 'ERROR.json':raise PermissionError('ERROR-json-write-denied')
            return original_save(path, value)
        with patch.object(run, 'SessionLease', return_value=SimpleNamespace(close=lambda: None)), \
             patch.object(run, 'SessionTelemetry', return_value=telemetry), \
             patch.object(run, 'current_identity', return_value=config['host_identity']), \
             patch.object(run, 'save', side_effect=save_with_denied_error), \
             patch.object(run.subprocess, 'Popen', side_effect=OSError('spawn-primary-sentinel')):
            summary = run.execute(self.root/'session', config, product_adapter=adapter,
                                  host_guard=host, native_lifecycle=client, failure_callback=report)
        self.assertEqual(order[0], 'primary-record')
        self.assertIn('cleanup-release', order)
        self.assertIn('spawn-primary-sentinel', summary['first_exception'])
        self.assertEqual(summary['first_exception_reason'],'OSError: spawn-primary-sentinel')
        self.assertTrue(summary['first_exception_source'].startswith('run.py:execute:'))
        self.assertEqual(len(stop_requests),1)
        self.assertIn('run.py:execute:',stop_requests[0]['source'])
        self.assertIn('OSError: spawn-primary-sentinel',stop_requests[0]['reason'])
        self.assertIn('callback-write-denied', summary['failure_record_error'])
        self.assertIn('ERROR-json-write-denied', summary['failure_record_error'])
        self.assertFalse(summary['passed'])
        self.assertEqual(run.SERVICE_RECOVERY_DEBT, [])

    def test_native_runtime_error_json_failure_cannot_skip_request_stop(self):
        import bridge_support
        for filename, function_name, target in (('local_runtime.py', 'live_phase', 'native'),
                                                 ('cluster_runtime.py', 'phase', 'observe')):
            with self.subTest(runtime=filename):
                source = (JOINT/filename).read_text(encoding='utf-8')
                function = next(node for node in ast.parse(source).body
                                if isinstance(node, ast.FunctionDef) and node.name == function_name)
                handler = next(node for node in ast.walk(function)
                               if isinstance(node, ast.ExceptHandler) and node.name == 'exc'
                               and 'ERROR.json' in ast.get_source_segment(source, node)
                               and '--request-stop' in ast.get_source_segment(source, node))
                calls = []
                def save(path, value):
                    if Path(path).name == 'ERROR.json':raise PermissionError('native-ERROR-write-denied')
                namespace = dict(out=self.root, save=save, traceback=traceback, bridge_support=bridge_support,
                    allocation=dict(creation_ticks=123, allocation_base=0x10000), pid=42, ticks=123, base=0x10000,
                    pending={}, evidence=SimpleNamespace(record=lambda *args, **kwargs: None),
                    tracker=SimpleNamespace(finish_history=lambda: None, counts={}, total_requests=0,
                                            total_events=0, requests={}, events=[]))
                namespace[target] = SimpleNamespace(invoke=lambda *args: calls.append(args))
                body = ast.parse("raise ValueError('native-primary-sentinel')").body
                block = ast.Try(body=body, handlers=[copy.deepcopy(handler)], orelse=[], finalbody=[])
                wrapper = ast.FunctionDef(name='exercise', args=ast.arguments(posonlyargs=[], args=[],
                    kwonlyargs=[], kw_defaults=[], defaults=[]), body=[block], decorator_list=[])
                compiled = compile(ast.fix_missing_locations(ast.Module(body=[wrapper], type_ignores=[])),
                                   filename, 'exec')
                exec(compiled, namespace)
                with self.assertRaisesRegex(ValueError, 'native-primary-sentinel') as raised:
                    namespace['exercise']()
                self.assertEqual(calls[0][0], '--request-stop')
                self.assertIn('native-ERROR-write-denied', raised.exception.diagnostic_write_error)

    def test_activity_keeps_real_counter_names_worker_batches_and_fallback_readiness(self):
        folder = self.root/'telemetry'
        folder.mkdir()
        counters = dict(requestsObserved=11, dispatched=7, replies=6, published=5,
                        successAdopted=4, nativeRetiredUnused=1)
        worker = dict(pid=100, actualThreads=2, alive=True, sentBatches=7, completedBatches=6,
                      pendingBatches=1, quitAcknowledged=False)
        monitor = dict(state='running', lanes=dict(local=dict(counters=counters,
                       workers=dict(configuredThreads=2, liveThreads=2, pendingBatches=1,
                                    processes=[worker])), cluster=dict(counters={}, workers={})))
        (folder/'AI_MONITOR.json').write_text(json.dumps(monitor))
        (self.root/'local').mkdir()
        (self.root/'local/READY.json').write_text(json.dumps(dict(async_ready=True,
             native_fallback_only=False, async_maps=1, worker_pids=[100], worker_threads=2)))
        result = controller._activity_snapshot(self.root)
        local = result['lanes']['local']
        self.assertEqual({key: local[key] for key in counters}, counters)
        self.assertEqual(local['workerProcesses'], [worker])
        self.assertEqual(local['workerBatches'], dict(sentBatches=7, completedBatches=6))
        self.assertTrue(local['readiness']['async_ready'])
        self.assertIsNone(result['lanes']['cluster']['replies'])
        self.assertNotIn('completed', local)
        self.assertNotIn('submitted', local)
        self.assertEqual(result['stage'],'adopted')

    def test_activity_stage_distinguishes_start_dispatch_and_actual_adoption(self):
        folder=self.root/'telemetry'
        folder.mkdir()
        lanes=dict(local=dict(counters={},workers={}),cluster=dict(counters={},workers={}))
        def snapshot(state):
            (folder/'AI_MONITOR.json').write_text(json.dumps(dict(state=state,lanes=lanes)))
            return controller._activity_snapshot(self.root)
        self.assertEqual(snapshot('preparing')['stage'],'started')
        self.assertEqual(snapshot('running')['stage'],'waiting-for-input')
        lanes['local']['counters']=dict(dispatched=3,successAdopted=0,terminalAdopted=0)
        self.assertEqual(snapshot('running')['stage'],'dispatched')
        lanes['local']['counters']['successAdopted']=1
        self.assertEqual(snapshot('running')['stage'],'adopted')

    def test_new_generation_clears_cleanup_error_even_when_watcher_writes_fail(self):
        import process_guard
        import native_lifecycle_pipe
        import affinity_component
        import ail2_command_pipe
        states = []
        incoming = queue.Queue()
        end = time.monotonic() + .9
        def event(kind, generation):
            return dict(type=kind, generation=generation, module_token=dict(low=1, high=2),
                        session_nonce=dict(low=3, high=generation), lease_id=dict(low=5, high=6),
                        stop_id=dict(low=7, high=8))
        incoming.put(event('map_ready', 1))
        service_root = self.root/'service'
        binding = service_root/'source/candidates/ai-joint-cancel-race-20261024/live_binding.json'
        binding.parent.mkdir(parents=True)
        binding.write_text('{}')
        (service_root/'PRODUCT_RUNTIME_MANIFEST.json').write_text('{}')
        class Guard:
            def __init__(self, *_): pass
            def alive(self): return time.monotonic() < end
            def close(self): pass
        class Pipe:
            def __init__(self, *_args, **_kwargs): pass
            def receive(self):
                try:return incoming.get(timeout=.02)
                except queue.Empty:raise OSError('synthetic-pipe-idle')
            def close(self): pass
        class Client:
            owners = {}
            released = False
            stop_token = None
            target_exit_confirmed = False
            retired = set()
            transport = SimpleNamespace(close=lambda: None)
            def __init__(self, *_): pass
            def from_ready_event(self, e): self.generation = e['generation']
            def leased_event(self, e): return e
            def diagnostics(self): return {}
            def observe_native_stop(self, e): self.stop_token = (7, 8)
            def observe_native_release(self, e): self.released = True
            def finish_unstarted(self, **_kwargs):
                incoming.put(event('stop_requested', 1))
                incoming.put(event('module_lease_released', 1))
                incoming.put(event('map_ready', 2))
                raise RuntimeError('old-generation-cleanup')
        def start(**kwargs):
            if kwargs['native_event']['generation'] == 1:
                raise ValueError('process-first-primary')
            kwargs['native_lifecycle'].released = True
            return dict(passed=True)
        original_write = controller._write_watch_state
        def capture(*args, **kwargs):
            value=original_write(*args, **kwargs)
            states.append(value)
            return value
        original_write_text=Path.write_text
        def deny_watcher(path,*args,**kwargs):
            if path.name=='WATCHER.json.tmp':raise PermissionError('WATCHER-write-denied')
            return original_write_text(path,*args,**kwargs)
        with patch.object(process_guard, 'ProcessGuard', Guard), \
             patch.object(process_guard, 'current_identity', return_value=dict(pid=43, creation_ticks=124)), \
             patch.object(native_lifecycle_pipe, 'NamedPipeServer', Pipe), \
             patch.object(affinity_component, 'set_controller_affinity', return_value=dict(status='confirmed')), \
             patch.object(ail2_command_pipe, 'LifecycleClient', Client), \
             patch.object(controller, 'start_service', side_effect=start), \
             patch.object(Path,'write_text',new=deny_watcher), \
             patch.object(controller, '_write_watch_state', side_effect=capture):
            controller.watch_service(pid=42, creation_ticks=123, session_root=self.root/'watch',
                                     pipe_name='synthetic-only', service_root=service_root)
        new = [row for row in states if row['generation'] == 2]
        self.assertTrue(new)
        self.assertTrue(all(row['cleanup_error'] is None and row['generation_error'] is None for row in new))
        self.assertTrue(all('process-first-primary' in row['first_exception'] for row in new))
        self.assertTrue(all('WATCHER-write-denied' in row['watcher_write_error'] for row in states))
        self.assertFalse((self.root/'watch/WATCHER.json').exists())

    def test_watcher_read_error_keeps_memory_without_weakening_identity_or_json_checks(self):
        path=self.root/'WATCHER.json'
        first=controller._write_watch_state(path,1,42,123,'failed',{}, {},
                                            first_exception='original-primary')
        with patch.object(Path,'read_text',side_effect=PermissionError('WATCHER-read-denied')):
            second=controller._write_watch_state(path,2,42,123,'stopping',{}, {},_previous=first)
        self.assertIn('WATCHER-read-denied',second['watcher_write_error'])
        self.assertEqual(second['first_exception'],'original-primary')
        self.assertEqual(read(path)['sequence'],1)
        foreign=dict(first,pid=999)
        path.write_text(json.dumps(foreign))
        with self.assertRaisesRegex(ValueError,'different PID'):
            controller._write_watch_state(path,3,42,123,'stopping',{}, {},_previous=second)
        path.write_text('{broken')
        with self.assertRaises(json.JSONDecodeError):
            controller._write_watch_state(path,3,42,123,'stopping',{}, {},_previous=second)


if __name__ == '__main__':
    unittest.main(verbosity=2)
