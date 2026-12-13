"""Clock-only fixtures: no processes, threads, game, IO or scheduler hooks."""
import unittest
from unittest import mock

import controller_timing as timing_module
from controller_timing import ControllerTiming


class Clock:
    def __init__(self, values=(), *, step=None):
        self.values = iter(values)
        self.step = step
        self.calls = 0

    def __call__(self):
        self.calls += 1
        if self.step is not None:
            return self.calls * self.step
        value = next(self.values)
        if isinstance(value, Exception):
            raise value
        return value


def before_first_sample(timer):
    for _ in range(63):
        timer.begin_poll()
        timer.mark('ring_dispatch')
        timer.end_poll()


class ControllerTimingTests(unittest.TestCase):
    def test_unavailable_windows_cycle_api_disables_without_escaping(self):
        wall = Clock(step=1)
        with mock.patch.object(timing_module, '_cycle_query', None):
            timer = ControllerTiming('local', wall_clock=wall)
            before_first_sample(timer)
            timer.begin_poll()
            timer.mark('replies')
            timer.end_poll()
        self.assertFalse(timer.snapshot()['enabled'])
        self.assertEqual(timer.snapshot()['reason'], 'cpu_clock_exception:OSError')
        self.assertEqual(timer.snapshot()['unit'], 'cycles')
        self.assertEqual(wall.calls, 0)

    def test_unselected_polls_and_snapshots_read_no_clocks(self):
        cpu, wall = Clock(), Clock()
        timer = ControllerTiming('local', cpu, wall)
        before_first_sample(timer)
        for _ in range(3):
            timer.mark('monitor')
            timer.end_poll()
            self.assertEqual(timer.snapshot()['sampled_poll_count'], 0)
        self.assertEqual((cpu.calls, wall.calls), (0, 0))
        self.assertEqual(timer.snapshot()['poll_count'], 63)

    def test_exactly_one_sample_per_sixty_four_polls(self):
        cpu, wall = Clock(step=10), Clock(step=20)
        timer = ControllerTiming('cluster', cpu, wall)
        for _ in range(64 * 5):
            timer.begin_poll()
            timer.mark('stop_check')
            timer.mark('replies')
            timer.end_poll()
        value = timer.snapshot()
        self.assertEqual(value['unit'], 'cycles')
        self.assertEqual((value['poll_count'], value['sampled_poll_count'], value['completed_sampled_polls']), (320, 5, 5))
        self.assertEqual((cpu.calls, wall.calls), (20, 20))
        for stage in ('stop_check', 'replies', 'other'):
            self.assertEqual(value['stages'][stage], dict(sample_count=5, cpu_cycles=50, wall_ns=100, max_cpu_cycles=10))

    def test_boundaries_accumulate_and_other_keeps_tail(self):
        cpu = Clock([100, 110, 125, 130, 500, 507, 510, 519])
        wall = Clock([1000, 1020, 1050, 1060, 2000, 2011, 2015, 2040])
        timer = ControllerTiming('local', cpu, wall)
        for _ in range(2):
            before_first_sample(timer)
            timer.begin_poll()
            timer.mark('ring_dispatch')
            timer.mark('prepare_publish')
            timer.end_poll()
        stages = timer.snapshot()['stages']
        self.assertEqual(stages['ring_dispatch'], dict(sample_count=2, cpu_cycles=17, wall_ns=31, max_cpu_cycles=10))
        self.assertEqual(stages['prepare_publish'], dict(sample_count=2, cpu_cycles=18, wall_ns=34, max_cpu_cycles=15))
        self.assertEqual(stages['other'], dict(sample_count=2, cpu_cycles=14, wall_ns=35, max_cpu_cycles=9))
        self.assertEqual(sum(row['cpu_cycles'] for row in stages.values()), 49)
        self.assertEqual(sum(row['wall_ns'] for row in stages.values()), 100)

    def test_snapshot_copies_state_without_clock_or_counter_side_effects(self):
        cpu, wall = Clock(step=10), Clock(step=20)
        timer = ControllerTiming('local', cpu, wall)
        before_first_sample(timer)
        timer.begin_poll()
        timer.mark('housekeeping')
        calls = cpu.calls, wall.calls
        original = timer.snapshot()
        self.assertEqual(original, timer.snapshot())
        changed = timer.snapshot()
        changed['stages']['housekeeping']['cpu_cycles'] = -1
        changed['stages']['invented'] = {}
        self.assertEqual(original, timer.snapshot())
        self.assertEqual((cpu.calls, wall.calls), calls)
        timer.end_poll()
        self.assertFalse(timer.snapshot()['active'])

    def test_clock_errors_disable_without_escaping_or_further_clock_reads(self):
        cases = [([ValueError('cpu failure')], [1], 'cpu_clock_exception:ValueError'),
            ([1], [RuntimeError('wall failure')], 'wall_clock_exception:RuntimeError'),
            ([10, 9], [20, 21], 'clock_went_backwards'),
            ([10, 11], [20, 19], 'clock_went_backwards'),
            ([1.0], [20], 'invalid_clock_value'),
            ([10], [-1], 'invalid_clock_value')]
        for cpu_values, wall_values, reason in cases:
            with self.subTest(reason=reason):
                cpu, wall = Clock(cpu_values), Clock(wall_values)
                timer = ControllerTiming('local', cpu, wall)
                before_first_sample(timer)
                timer.begin_poll()
                timer.mark('replies')
                timer.end_poll()
                self.assertFalse(timer.snapshot()['enabled'])
                self.assertEqual(timer.snapshot()['reason'], reason)
                self.assertEqual(timer.snapshot()['stages'], {})
                calls = cpu.calls, wall.calls
                for _ in range(128):
                    timer.begin_poll()
                    timer.mark('monitor')
                    timer.end_poll()
                    timer.snapshot()
                self.assertEqual((cpu.calls, wall.calls), calls)

    def test_error_in_other_retains_prior_good_intervals(self):
        cpu, wall = Clock([100, 110, OSError('end failure')]), Clock([200, 220])
        timer = ControllerTiming('local', cpu, wall)
        before_first_sample(timer)
        timer.begin_poll()
        timer.mark('replies')
        timer.end_poll()
        value = timer.snapshot()
        self.assertEqual(value['reason'], 'cpu_clock_exception:OSError')
        self.assertEqual(value['completed_sampled_polls'], 0)
        self.assertEqual(value['stages'], dict(replies=dict(sample_count=1, cpu_cycles=10, wall_ns=20, max_cpu_cycles=10)))

    def test_zero_intervals_are_non_negative_and_not_missing(self):
        cpu, wall = Clock([0, 0, 0]), Clock([0, 0, 0])
        timer = ControllerTiming('local', cpu, wall)
        before_first_sample(timer)
        timer.begin_poll()
        timer.mark('monitor')
        timer.end_poll()
        for stage in timer.snapshot()['stages'].values():
            self.assertEqual(stage, dict(sample_count=1, cpu_cycles=0, wall_ns=0, max_cpu_cycles=0))

    def test_incomplete_poll_disables_instead_of_counting_later_sleep(self):
        cpu, wall = Clock(step=1), Clock(step=1)
        timer = ControllerTiming('cluster', cpu, wall)
        before_first_sample(timer)
        timer.begin_poll()
        calls = cpu.calls, wall.calls
        timer.begin_poll()
        timer.mark('replies')
        timer.end_poll()
        self.assertEqual(timer.snapshot()['reason'], 'poll_begin_before_end')
        self.assertEqual((cpu.calls, wall.calls), calls)


if __name__ == '__main__':
    unittest.main(verbosity=2)
