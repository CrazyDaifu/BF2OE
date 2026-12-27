import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pose_lifetime import analyze, commands


class Lifetime(unittest.TestCase):
    load = 'load 1 ab 10 20 f080002'
    begin = ['begin 1 77 9', 'queued 1 77 0']
    sample = 'sample 1 ab 2 7f5048 1'
    track = 'track 1 ab 2 1 0 1 3f000000 10 20 f080002'
    release = 'release 1 ab'

    def parse(self, *items):
        return analyze(['POSE1 ' + item for item in items])

    def test_scoped_reuse(self):
        context = ['collision 1 88', 'refresh 1 88', *self.begin, self.sample, self.track,
                   'end 1', 'refreshed 1 88', 'returned 1 88']
        result = self.parse(self.load, *context, *context, self.release, self.load, *context, self.release)
        counts = result['counts']
        self.assertEqual(counts['collisionRefreshTracks'], 3)
        self.assertEqual(counts['sameFrameWeight'], 1)
        self.assertEqual(counts['addressReused'], 1)
        self.assertEqual([g['tracks'] for g in result['generations']], [2, 1])

    def test_changed_mid_sample(self):
        result = self.parse(self.load, *self.begin, self.sample, self.release, self.load, self.track)
        self.assertEqual(result['counts']['changedDuringSample'], 1)
        self.assertNotIn('pairedTrack', result['counts'])
        self.assertEqual(result['openMixers'], 1)

    def test_untrusted(self):
        for events, reason in [
            ([], 'unknownResource'),
            ([self.load, self.release], 'afterRelease'),
            ([self.load.replace(' 10 ', ' 11 ')], 'identityChanged'),
        ]:
            result = self.parse(*events, *self.begin, self.sample, self.track)
            self.assertEqual(result['counts'][reason], 1)
            self.assertNotIn('pairedTrack', result['counts'])

    def test_order_and_gaps(self):
        result = self.parse(self.load, *self.begin, self.sample, self.track,
                            'sample 1 ab 1 7f5048 1', 'end 1')
        self.assertEqual(result['counts']['orderMismatch'], 1)
        self.assertEqual(result['counts']['missingTrack'], 1)

    def test_snapshot_window(self):
        capture = self.load.replace('load', 'snapshot')
        out = self.parse(capture, self.load, 'release 2 ab', capture, self.release,
                         capture, self.load.replace(' 10 ', ' 30 '), capture)
        self.assertEqual(out['generations'][0]['snapshot'], 1)
        self.assertIsNone(out['generations'][1]['snapshot'])
        self.assertEqual(out['counts']['snapshotMismatch'], 1)
        self.assertEqual(out['counts']['releaseBeforeLoad'], 1)
        self.assertEqual(out['counts']['crossThreadRelease'], 1)
        self.assertEqual(out['openSnapshots'], 1)

    def test_marker_errors(self):
        with self.assertRaises(ValueError):
            analyze(commands())
        with self.assertRaises(ValueError):
            self.parse('track 1 ab')
        result = self.parse(self.load, *self.begin, self.sample, self.track.replace(' 0 1 ', ' 0 2 '))
        self.assertEqual(result['counts']['rangeMismatch'], 1)


if __name__ == '__main__':
    unittest.main()
