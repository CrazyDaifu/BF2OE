from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from trajectory_order import analyze, commands
from survey_trajectory import blocks


class Order(unittest.TestCase):
    def test_routes_and_failure_write(self):
        result = analyze(['AIM1 ' + x for x in (
            'prepared 1 ab', 'solve 1 ab 11 22 0', 'integral 1 ab', 'integral 1 ab',
            'prepared 2 cd', 'static 2 cd', 'returned 2 cd 11 22 1', 'consume 2 cd',
            'returned 1 ab 33 22 0', 'consume 1 ab')])
        self.assertEqual(result['counts']['failedAngleOrStepChanged'], 1)
        self.assertEqual(result['counts']['completeStatic'], 1)
        self.assertEqual(result['integrationsPerSolve'], {2: 1})
        self.assertEqual(result['openCalls'], 0)

    def test_mixed_and_truncated(self):
        result = analyze(['AIM1 ' + x for x in (
            'prepared 1 ab', 'prepared 1 ab', 'solve 1 cd 0 0 1',
            'consume 1 ab', 'prepared 2 ef')])
        for key in ('interleavedOrTruncated', 'overlappingState', 'unpaired', 'outOfOrder'):
            self.assertEqual(result['counts'][key], 1)
        self.assertEqual(result['openCalls'], 1)
        self.assertNotIn('completeIterative', result['counts'])

    def test_vertical_branches(self):
        events = ['prepared 1 ab', 'solve 1 ab 0 0 0']
        for args in ('0 1 0', '123 0 0', '123 1 0', '123 1 1'):
            events.extend(['integral 1 ab', 'path 1 ab ' + args])
        result = analyze(['AIM1 ' + x for x in events + ['returned 1 ab 1 1 1', 'consume 1 ab']])
        for branch in ('zeroDrag', 'linear', 'quadratic', 'otherInput'):
            self.assertEqual(result['counts'][branch], 1)
        self.assertEqual(result['integrationsPerSolve'], {4: 1})

        self.assertEqual(result['completePathSamples'], 4)
        self.assertEqual(result['pathPercent']['linear'], 25)

    def test_incomplete_and_missing_paths(self):
        result = analyze(['AIM1 ' + x for x in (
            'prepared 1 ab', 'solve 1 ab 0 0 0', 'integral 1 ab',
            'returned 1 ab 1 1 1', 'consume 1 ab',
            'prepared 1 ab', 'solve 1 ab 0 0 0', 'integral 1 ab', 'path 1 ab 0 1 0')])
        self.assertEqual(result['counts']['integralsWithoutPath'], 1)
        self.assertIsNone(result['pathPercent'])
        self.assertEqual(result['openCalls'], 1)

    def test_mod_fields(self):
        data = b"""ObjectTemplate.create GenericProjectile A
ObjectTemplate.drag 750
beginrem
ObjectTemplate.drag 5000
endrem
ObjectTemplate.gravityModifier -10
ObjectTemplate.activeSafe GenericFireArm B
ObjectTemplate.velocity 1940
ObjectTemplate.projectileTemplate A
ObjectTemplate.active C
ObjectTemplate.velocity 9000
"""
        a, b = list(blocks(data))
        self.assertEqual((a['drag'], a['gravitymodifier']), (750, -10))
        self.assertEqual((b['velocity'], b['projectiletemplate']), (1940, 'A'))

    def test_invalid(self):
        with self.assertRaises(ValueError):
            analyze(commands())
        with self.assertRaises(ValueError):
            analyze(['AIM1 prepared 1'])


if __name__ == '__main__':
    unittest.main()
