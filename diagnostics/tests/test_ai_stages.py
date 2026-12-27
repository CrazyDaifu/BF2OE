from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analyze_ai_stages import stage_summary, phase


class Stages(unittest.TestCase):
    def test_two_callbacks_and_nested_engine_work(self):
        base = 0x21000000
        tail = [base + 0xe9843, base + 0x5fcdd, base + 0x108b]
        rows = [[0x721000, base + 0xe8a92] + tail, [base + 12, base + 0xe8aac] + tail,
                [0x500000, base + 0xe97a7] + tail, [base + 0xe9843], [], [0x500000]]
        report = stage_summary(rows, base, 0x405000)
        self.assertEqual((report['usable'], report['touched']), (5, 4))
        self.assertEqual(report['phases'], {'sensing': 2, 'decision': 1, 'unattributed': 1})
        self.assertEqual(report['leafInModule'], {'sensing': 1, 'unattributed': 1})
        self.assertEqual(report['sensingCallbacks'], {'first': 1, 'second': 1})

    def test_base_and_leaf(self):
        base = 0x21000000
        self.assertIsNone(phase([1, 0xe97db], base, 0x405000))
        self.assertEqual(phase([base + 0xe97db, base + 0x5fcdd], base, 0x405000), 'botSchedulerOther')

class Timing(unittest.TestCase):
    def capture(self):
        from analyze_ai_stages import CHILDREN
        keys = {'tick', *(k for group in CHILDREN.values() for k in group)}
        def line(i):
            costs = dict(tick=100, scheduler=80, sensing=45, see=30, updateSensing=12)
            values = ' '.join(f'{k}={i},{i*costs.get(k, 1)},{i},1' for k in sorted(keys))
            return f't {i} {i}.00 {i*1000} {i*100} 0 0 {values}'
        return ['init 2 3 100 0 0', line(1), line(2)]

    def test_nested_totals(self):
        from analyze_ai_stages import timing_summary
        result = timing_summary(self.capture(), 1, 2)
        self.assertEqual(result['ownerCycles'], 1000)
        self.assertEqual(result['stages']['tick']['ownerPct'], 10)
        self.assertEqual(result['stages']['sensing']['tickPct'], 45)
        self.assertEqual(result['stages']['see']['ownerPct'], 3)

    def test_invalid_interval(self):
        from analyze_ai_stages import timing_summary
        for old, new in [(' 0 0 ', ' 1 0 '), (' 0 0 ', ' 0 1 '), ('t 2 ', 't 5 '),
                         ('see=2,60', 'see=2,99'), ('tick=2,200', 'tick=2,1')]:
            lines = self.capture()
            lines[2] = lines[2].replace(old, new)
            with self.assertRaises(ValueError):
                timing_summary(lines, 1, 2)


if __name__ == '__main__':
    unittest.main()
