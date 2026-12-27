from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analyze_ai_hops import distances, reverse_edges, study


def row(batch, stamp, path=(0, 1, 2)):
    return dict(start=0, goal=2, alternate_goals=[], batch_id=batch, submitted=dict(host_ns=stamp),
                reply=dict(status='found', polygon_path=path, expansions=4))


class Hops(unittest.TestCase):
    def test_directed_and_bounded(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)/'fixture.bin'
            header = struct.pack('<8s6IQ', b'PASTAR01', 3, 0, 0, 3, 0, 0, 9)
            polygons = b''.join(struct.pack('<B3xI12x', 1, i) for i in range(3))
            p.write_bytes(header + polygons + struct.pack('<3I', 1, 2, 0xffffffff))
            generation, edges = reverse_edges(p)
            self.assertEqual(generation, 9)
            self.assertEqual(distances(edges, 2, 1), {2: 0, 1: 1})
            self.assertEqual(distances(edges, 2, 2)[0], 2)
            self.assertNotIn(2, distances(edges, 0, 2))
            p.write_bytes(header + polygons + struct.pack('<3I', 1, 2, 3))
            with self.assertRaises(ValueError):
                reverse_edges(p)

    def test_no_same_batch_or_expired_reuse(self):
        rows = [row(1, 0), row(2, 1), row(2, 1), row(3, 2), row(4, 2_000_000_000)]
        counts = study([[], [0], [1]], rows, 2)
        self.assertEqual((counts['builds'], counts['hits'], counts['found']), (1, 1, 1))
        self.assertFalse(study([[], [0], [1]], rows, 1)['hits'])
        rows[3] = row(3, 2, (0, 2))
        with self.assertRaises(ValueError):
            study([[], [0], [1]], rows, 2)


if __name__ == '__main__':
    unittest.main()
