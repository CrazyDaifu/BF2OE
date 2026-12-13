"""Execute small timing boundaries extracted from the real lane loops."""
import ast
from pathlib import Path
import struct
from types import SimpleNamespace
import unittest

from controller_timing import ControllerTiming

HERE = Path(__file__).resolve().parent


def tree(lane):
    return ast.parse((HERE/(lane+'_runtime.py')).read_text(encoding='utf-8-sig'))


def timing_call(node, method, stage=None):
    if not isinstance(node, ast.Expr) or not isinstance(node.value, ast.Call):
        return False
    call = node.value
    if not isinstance(call.func, ast.Attribute) or call.func.attr != method:
        return False
    if not isinstance(call.func.value, ast.Attribute) or call.func.value.attr != 'controller_timing':
        return False
    return stage is None or bool(call.args and isinstance(call.args[0], ast.Constant) and call.args[0].value == stage)


def poll_loop(lane):
    return next(node for node in ast.walk(tree(lane)) if isinstance(node, ast.While)
        and any(timing_call(child, 'begin_poll') for child in node.body))


def execute(statements, namespace, loop=False):
    if loop:
        container = ast.parse('for _ in range(1):\n pass\n').body[0]
        container.body = statements
        statements = [container]
    code = ast.fix_missing_locations(ast.Module(body=statements, type_ignores=[]))
    exec(compile(code, 'actual-controller-timing-boundary', 'exec'), namespace)


class Clocks:
    def __init__(self, failed=False):
        self.cpu = self.wall = self.calls = 0
        self.failed = failed

    def cpu_time(self):
        self.calls += 1
        if self.failed:
            raise OSError('fixture clock unavailable')
        return self.cpu

    def wall_time(self):
        self.calls += 1
        return self.wall

    def advance(self, cpu, wall):
        self.cpu += cpu
        self.wall += wall


def timer(clocks, lane):
    value = ControllerTiming(lane, clocks.cpu_time, clocks.wall_time)
    for _ in range(63):
        value.begin_poll()
        value.end_poll()
    return value


class ControllerTimingIntegrationTests(unittest.TestCase):
    def test_normal_tail_includes_idle_decision_but_excludes_sleep_even_if_clock_failed(self):
        for lane in ('local', 'cluster'):
            for failed in (False, True):
                with self.subTest(lane=lane, failed=failed):
                    clocks = Clocks(failed)
                    timing = timer(clocks, lane)
                    timing.begin_poll()
                    clocks.advance(5, 10)
                    events = []
                    def has_work(*args, **kwargs):
                        events.append('has_work')
                        clocks.advance(2, 3)
                        return False
                    def delay(**kwargs):
                        events.append('delay')
                        clocks.advance(3, 4)
                        return .004
                    def sleep(value):
                        self.assertFalse(timing.snapshot()['active'])
                        events.append('sleep')
                        clocks.advance(0, 1000)
                    tracker = SimpleNamespace(controller_timing=timing,
                        compact=lambda pending: clocks.advance(7, 11))
                    namespace = dict(tracker=tracker, idle_poll=SimpleNamespace(delay=delay),
                        time=SimpleNamespace(sleep=sleep), has_work=has_work, events=[],
                        received_reply=False, services={}, state={}, pending={},
                        publisher=SimpleNamespace(stopping=False, done=False),
                        stopping=False, abort_reason=None, closed=False)
                    body = poll_loop(lane).body
                    start = next(index for index, node in enumerate(body) if timing_call(node, 'mark', 'monitor'))
                    execute(body[start:], namespace)
                    self.assertEqual(events, ['has_work', 'delay', 'sleep'])
                    snapshot = timing.snapshot()
                    if failed:
                        self.assertFalse(snapshot['enabled'])
                        self.assertEqual(snapshot['stages'], {})
                    else:
                        self.assertEqual(snapshot['completed_sampled_polls'], 1)
                        idle = snapshot['stages']['idle_decision']
                        self.assertEqual((idle['cpu_cycles'], idle['wall_ns']), (5, 7))
                        self.assertEqual(sum(stage['wall_ns'] for stage in snapshot['stages'].values()),
                            17 if lane == 'local' else 28)

    def test_cluster_closed_and_invalid_header_sleep_with_no_active_sample(self):
        body = poll_loop('cluster').body
        first_mark = next(index for index, node in enumerate(body) if timing_call(node, 'mark', 'stop_check'))
        for closed, header in ((True, b''), (False, b''), (False, b'BF2HSP01'+bytes(0xDC-8))):
            with self.subTest(closed=closed, header=bool(header)):
                clocks = Clocks()
                timing = timer(clocks, 'cluster')
                sleeps = []
                def sleep(value):
                    self.assertFalse(timing.snapshot()['active'])
                    sleeps.append(value)
                    clocks.advance(0, 1000)
                namespace = dict(tracker=SimpleNamespace(controller_timing=timing), closed=closed,
                    time=SimpleNamespace(sleep=sleep), reader=SimpleNamespace(read=lambda *args: header),
                    base=0, struct=struct, connection=object())
                execute(body[:first_mark], namespace, loop=True)
                self.assertEqual(sleeps, [.001])
                snapshot = timing.snapshot()
                self.assertTrue(snapshot['enabled'])
                self.assertEqual(sum(stage['wall_ns'] for stage in snapshot['stages'].values()), 0)
                if closed:
                    self.assertEqual(clocks.calls, 0)
                else:
                    self.assertEqual(snapshot['completed_sampled_polls'], 1)

    def test_fatal_handler_ends_sample_before_diagnostics_stop_wait_or_cleanup(self):
        for lane in ('local', 'cluster'):
            with self.subTest(lane=lane):
                handlers = [node for node in ast.walk(tree(lane)) if isinstance(node, ast.ExceptHandler)
                    and node.name == 'exc' and node.body and isinstance(node.body[0], ast.If)
                    and any(timing_call(statement, 'end_poll') for statement in node.body[0].body)]
                self.assertEqual(len(handlers), 1)
                clocks = Clocks()
                timing = timer(clocks, lane)
                timing.begin_poll()
                clocks.advance(11, 22)
                execute([handlers[0].body[0]], dict(tracker=SimpleNamespace(controller_timing=timing)))
                self.assertFalse(timing.snapshot()['active'])
                clocks.advance(100, 5000)  # Error diagnostics, STOP wait and cleanup are outside the sample.
                timing.end_poll()  # Existing finally fallback must be harmless.
                self.assertEqual(timing.snapshot()['stages'],
                    dict(other=dict(sample_count=1, cpu_cycles=11, wall_ns=22, max_cpu_cycles=11)))


if __name__ == '__main__':
    unittest.main(verbosity=2)
