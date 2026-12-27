import struct
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from analyze_ai_sight import analyze, classify
from replay_sight_shadow import clip_records

BASE = 0x253e0000
SITE = BASE + 0x108ac6
LINE = [0x818b1f, 0x818893, SITE]
SKEL = [0x721f31, 0x7271ca] + LINE
IMAGES = [
    b'ImageId,1,BF2.exe (7),0x400000,0x1022000,0x4a8d6629,"BF2.exe"',
    b'ImageId,1,BF2.exe (7),0x253e0000,0x1a8000,0x4a1bf599,"AIDLL.dll"',
]


def sample(stack, stamp=1, tid=9):
    yield f'SampledProfile,{stamp},BF2.exe (7),{tid},0'.encode()
    for depth, pc in enumerate(stack, 1):
        yield f'Stack,{stamp},{tid},{depth},{pc:x}'.encode()


class Sight(unittest.TestCase):
    def test_partition(self):
        stacks = [[1, 0x7fceab, 0x7f5048, 0xb5ac5b, 0x61f61d, 0x61f7f9, 0x5a6091] + SKEL,
                  [2, 0x5a604c] + SKEL, [3, 0x726fe9] + LINE, [4, 0x726ffd] + LINE,
                  [5, 0x818b76, 0x818893, SITE], [6, 0x818864, SITE], [7] + LINE,
                  [8, 0x721f31, 0x7271ca, 11] + LINE, [9, 0x818893, SITE], []]
        rows = list(IMAGES)
        for i, stack in enumerate(stacks):
            rows.extend(sample(stack, i))
        result = analyze(rows + list(sample([1], tid=2)), 7)
        self.assertEqual((result['tid'], result['lineSamples'], result['missingStacks']), (9, 6, 1))
        self.assertEqual(result['skeletonBreakdown'], {'temporaryMode': 1, 'sample': 1})
        self.assertEqual(result['sampleBreakdown'], {'slerp': 1})
        self.assertEqual(result['phases'], {'line.objectTest': 2, 'line.other': 2, 'dispatch': 1,
                         'sphere': 1, 'precheck': 1, 'line.collectFirst': 1, 'line.collectSecond': 1})

    def test_no_double_count_or_leaf_return(self):
        self.assertEqual(classify([0x7271ca] + LINE + LINE, BASE)[1], 'line.other')
        self.assertEqual(classify(LINE, BASE)[1], 'dispatch')
        self.assertIsNone(classify([SITE], BASE))
        for offset in (0x1094ad, 0x1096be):
            self.assertEqual(classify([1, 0x818864, BASE + offset], BASE)[0], offset)

    def test_skeleton_breakdown_follows_measured_site(self):
        inner = [1, 0x7fceab, 0x7f5048, 0xb5ac5b, 0x61f61d, 0x61f7f9, 0x5a6091]
        unmeasured = inner + SKEL[:-1] + [BASE + 0x1234, 0x5a604c] + SKEL
        measured = inner + SKEL + [0x5a604c] + SKEL
        opaque = inner + SKEL[:-1] + [BASE + 0x1234, 0xb5ac5b, 0x61f61d, 0x61f7f9, 0x5a6091] + SKEL
        rows = IMAGES + list(sample(unmeasured)) + list(sample(measured, stamp=2)) + list(sample(opaque, stamp=3))
        result = analyze(rows, 7)
        self.assertEqual(result['lineSamples'], 3)
        self.assertEqual(result['objectTestBreakdown'], {'collisionSkeleton': 3})
        self.assertEqual(result['skeletonBreakdown'], {'temporaryMode': 1, 'sample': 1, 'poseOther': 1})
        self.assertEqual(result['sampleBreakdown'], {'slerp': 1})

    def test_line_callers(self):
        renderer = b'ImageId,1,BF2.exe (7),0x7200000,0x2d1000,0x4aa4de2d,"RendDX9.dll"'
        images = [IMAGES[0].replace(b'1022000', b'1322000'), IMAGES[1].replace(b'1a8000', b'405000')]
        stacks = [[1, 0x726fe9, 0x73a7071, 0x7271ca] + LINE, [2, 0x726ffd] + LINE,
                  [3, 0x7271ca], [0x726fe9, 0x73a7071], [4, 0x7270c6, 0x818b1f, 0, SITE]]
        rows = [row for i, stack in enumerate(stacks) for row in sample(stack, i)]
        result = analyze(images + [renderer] + rows, 7)
        self.assertEqual(result['linePhasesByCaller'], {
            'renddx9': {'collectFirst': 1}, 'botSight': {'collectSecond': 1},
            'other': {'objectTest': 1, 'expand': 1}})
        for extra in ([], [renderer, renderer.replace(b'7200000', b'7500000')]):
            self.assertNotIn('renddx9', analyze(images + extra + rows, 7)['linePhasesByCaller'])
        with self.assertRaises(ValueError):
            analyze([IMAGES[0], images[1]] + rows, 7)

    def test_missing_or_conflicting_images(self):
        for images in (IMAGES[:1], IMAGES + [IMAGES[1].replace(b'253e', b'243e')],
                       [IMAGES[0], IMAGES[1].replace(b'599', b'598')]):
            with self.assertRaises(ValueError):
                analyze(images + list(sample([1])), 7)

    def test_discontinuous_stack(self):
        for bad in (b'Stack,1,9,3,1234', b'Stack,1,9,1,1234'):
            with self.assertRaises(ValueError):
                analyze(IMAGES + list(sample([1])) + [bad], 7)

    def test_clip_bounds(self):
        header = struct.pack('<IHHIBH', 4, 1, 2, 2, 15, 14)
        channel = struct.pack('<HBBh', 2, 130, 2, -1)
        valid = header + channel * 7
        self.assertEqual(len(b''.join(clip_records(valid))), 12+14+28)
        for broken in (valid[:-1], valid + b'x', valid.replace(b'\x82', b'\x80'),
                       valid.replace(b'\x82', b'\x02'), valid.replace(b'\x82', b'\x81')):
            with self.assertRaises(ValueError):
                list(clip_records(broken))


if __name__ == '__main__':
    unittest.main()
