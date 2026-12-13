"""Production lane shutdown keeps exit evidence after its reader closes."""
import ast
import copy
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest

JOINT = Path(__file__).resolve().parents[1]/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
from process_guard import ProcessGuard
import worker_pool

TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


def lane_shutdown():
    # Omit computation, retaining the actual guard admission, reader context,
    # exception handling and complete production worker/watcher/journal cleanup.
    source = ast.parse((JOINT/'lane.py').read_text(encoding='utf-8'))
    main = next(n for n in source.body if isinstance(n, ast.FunctionDef) and n.name == 'main')
    original = next(n for n in main.body if isinstance(n, ast.Try) and n.finalbody)
    initial = [copy.deepcopy(n) for n in main.body[:main.body.index(original)]
               if isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and t.id in
                   {'target_admission_entered', 'cancelled_before_target', 'primary_error', 'target_guard'}
                   for t in n.targets)]
    shutdown = copy.deepcopy(original)
    reader_scope = next(n for n in shutdown.body if isinstance(n, ast.With))
    reader_scope.body = ast.parse('reader_work()').body
    function = ast.FunctionDef(name='shutdown', args=ast.arguments(posonlyargs=[], args=[],
        kwonlyargs=[], kw_defaults=[], defaults=[]), body=initial+[shutdown], decorator_list=[])
    return compile(ast.fix_missing_locations(ast.Module(body=[function], type_ignores=[])),
                   str(JOINT/'lane.py'), 'exec')


class LaneTargetExitTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.order, self.receipts, self.diagnostics = [], [], []
        self.wait_result, self.work_error, self.retire_error = 0x102, None, None
        self.reader = SimpleNamespace(closed=False)
        owner = self

        class Reader:
            def __init__(self, *args): owner.order.append('reader-open')
            def __enter__(self): return owner.reader
            def __exit__(self, *args):
                owner.reader.closed = True
                owner.order.append('reader-close')

        def guard(*args):
            owner.order.append('guard-open')
            result = object.__new__(ProcessGuard)
            result.handle = 123
            def wait(handle, timeout):
                owner.order.append('guard-query')
                owner.assertTrue(owner.reader.closed)
                if owner.wait_result == 0xFFFFFFFF: ctypes.set_last_error(5)
                return owner.wait_result
            result.api = SimpleNamespace(WaitForSingleObject=wait,
                CloseHandle=lambda handle: owner.order.append('guard-close'))
            return result

        def finish(**values):
            self.receipts.append(values)
            self.order.append('journal')
            if self.retire_error: raise self.retire_error

        def work():
            if self.work_error: raise self.work_error

        def diagnostic(save, path, value, primary):
            self.diagnostics.append((path.name, value, primary))

        def reader_alive():
            raise AssertionError('VM reader liveness is not process-exit evidence')

        self.reader.alive = reader_alive
        self.ns = dict(wait=lambda *a, **k: None, ensure_control=lambda: None,
            session=self.root, out=self.root, args=SimpleNamespace(lane='local'),
            config=dict(fixture=True, service_mode=True, creation_ticks=456), pid=42, metadata={},
            target_guard=None, retirement=SimpleNamespace(finish=finish),
            target_admission_entered=False, cancelled_before_target=False, primary_error=None,
            ProcessGuard=guard, native=SimpleNamespace(helper=SimpleNamespace(ProcessReader=Reader)),
            reader_work=work, view=None, services={}, owned_workers=[], worker_pool=worker_pool,
            save=lambda *a: None, save_first_error=lambda *a: None,
            bridge_support=SimpleNamespace(save_diagnostic=diagnostic),
            finished=SimpleNamespace(set=lambda: None),
            watcher=SimpleNamespace(join=lambda **k: None, is_alive=lambda: False),
            telemetry=SimpleNamespace(last_error=None), control=SimpleNamespace(close=lambda: None),
            lane_lease=SimpleNamespace(close=lambda: self.order.append('lease-close')),
            traceback=__import__('traceback'))
        exec(lane_shutdown(), self.ns)

    def test_closed_reader_with_live_target_retires_without_exit_claim(self):
        self.ns['shutdown']()
        self.assertIs(self.receipts[0]['target_exited'], False)
        self.assertEqual(self.order, ['guard-open', 'reader-open', 'reader-close',
                                     'guard-query', 'journal', 'guard-close', 'lease-close'])

    def test_signaled_retained_handle_confirms_exit_after_reader_close(self):
        self.wait_result = 0
        self.ns['shutdown']()
        self.assertIs(self.receipts[0]['target_exited'], True)

    def test_failed_or_unexpected_wait_never_produces_exit_receipt(self):
        for result in (0xFFFFFFFF, 0x80):
            with self.subTest(result=result):
                self.wait_result = result
                self.receipts.clear()
                self.ns['shutdown']()
                self.assertEqual(self.receipts, [])
                self.assertEqual(self.diagnostics[-1][0], 'RETIREMENT_BLOCKED.json')
                self.assertEqual(self.order[-2:], ['guard-close', 'lease-close'])

    def test_retirement_error_closes_guard_and_keeps_primary_error(self):
        self.work_error = RuntimeError('original helper failure')
        self.retire_error = RuntimeError('native resources retained')
        with self.assertRaisesRegex(RuntimeError, 'original helper failure'):
            self.ns['shutdown']()
        self.assertIs(self.diagnostics[-1][2], self.work_error)
        self.assertEqual(self.order[-2:], ['guard-close', 'lease-close'])

    def test_cleanup_callback_error_still_closes_retained_guard(self):
        def close(): raise RuntimeError('cleanup callback failed')
        self.ns['control'] = SimpleNamespace(close=close)
        with self.assertRaisesRegex(RuntimeError, 'cleanup callback failed'):
            self.ns['shutdown']()
        self.assertEqual(self.receipts, [])
        self.assertEqual(self.order[-2:], ['guard-close', 'lease-close'])

    def test_shared_endpoints_finish_and_report_each_physical_worker_once(self):
        workers=[]
        for index in range(2):
            name=f'worker-{index}'
            workers.append(SimpleNamespace(
                finish=lambda name=name:self.order.append(name+'-finish'),
                process=SimpleNamespace(pid=100+index,poll=lambda:0),
                metrics=lambda index=index:dict(physicalSlot=index)))
        pool=SimpleNamespace(workers=workers)
        self.ns['services']={index:SimpleNamespace(pool=pool) for index in range(4)}
        self.ns['shutdown']()
        self.assertEqual([value for value in self.order if value.endswith('-finish')],
                         ['worker-0-finish','worker-1-finish'])
        self.assertLess(self.order.index('worker-1-finish'),self.order.index('guard-query'))
        record=next(value for name,value,_ in self.diagnostics if name=='WORKER_EXIT.json')
        self.assertEqual(record['pids'],[100,101])
        self.assertEqual(record['exit_codes'],[0,0])
        self.assertEqual(record['transport'],[dict(physicalSlot=0),dict(physicalSlot=1)])
        self.assertIs(self.receipts[0]['target_exited'],False)
        self.assertEqual(self.order[-2:],['guard-close','lease-close'])


class RetainedProcessHandleTests(unittest.TestCase):
    def test_closed_guard_is_unknown_instead_of_exited(self):
        guard = object.__new__(ProcessGuard)
        guard.handle = None
        with self.assertRaisesRegex(RuntimeError, 'handle is closed'): guard.alive()

    def test_owned_child_live_then_signaled_and_closed(self):
        process = subprocess.Popen([sys.executable, '-B', '-c', 'import sys; sys.stdin.read()'],
            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        guard = None
        try:
            guard = ProcessGuard(process.pid)
            self.assertTrue(guard.alive())
            process.stdin.close()
            process.wait(timeout=10)
            self.assertFalse(guard.alive())
            guard.close()
            with self.assertRaisesRegex(RuntimeError, 'handle is closed'): guard.alive()
        finally:
            if guard is not None: guard.close()
            if process.poll() is None: process.kill()
            process.wait(timeout=10)
            if process.stdin is not None: process.stdin.close()


if __name__ == '__main__': unittest.main(verbosity=2)
