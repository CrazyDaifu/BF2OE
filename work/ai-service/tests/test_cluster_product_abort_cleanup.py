"""Regression for product-mode abort after a partial cluster publish plan.

Execute the real phase() abort-cleanup branch, leaving native/worker IPC out of
this filesystem-only fixture. Product mode never creates the debug packets.
"""
import ast
import copy
import os
from pathlib import Path
import tempfile
import unittest


JOINT = Path(__file__).resolve().parents[1]/'source/candidates/ai-joint-cancel-race-20261024'
TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


def abort_cleanup_branch():
    path = JOINT/'cluster_runtime.py'
    tree = ast.parse(path.read_text(encoding='utf-8-sig'))
    phase = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'phase')
    candidates = [n for n in ast.walk(phase)
                  if isinstance(n, ast.If) and isinstance(n.test, ast.Name)
                  and n.test.id == 'planned'
                  and any(isinstance(c, ast.Call) and isinstance(c.func, ast.Attribute)
                          and c.func.attr == 'unlink' for c in ast.walk(n))]
    if len(candidates) != 1:
        raise AssertionError('cluster partial-plan abort cleanup branch changed; review fixture scope')
    module = ast.Module(body=[copy.deepcopy(candidates[0])], type_ignores=[])
    return compile(ast.fix_missing_locations(module), str(path), 'exec')


class ClusterProductAbortCleanupTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.code = abort_cleanup_branch()

    def execute(self, debug, planned):
        # The real planning loop appends these successful earlier entries,
        # then encounters a semantic/packing error before submitting the batch.
        original_abort = 'held request 93: unsupported worker result fixture'
        ns = dict(VALIDATION_DEBUG=debug, planned=planned, out=self.root,
                  abort_reason=original_abort)
        exec(self.code, ns)
        self.assertEqual(ns['abort_reason'], original_abort)

    def test_product_abort_keeps_original_reason_without_debug_packet_files(self):
        self.execute(False, [dict(cookie=1), dict(cookie=2)])
        self.assertEqual(list(self.root.iterdir()), [])

    def test_product_abort_does_not_delete_unrelated_debug_named_file(self):
        packet = self.root/'packet-1.bin'
        packet.write_bytes(b'not-created-by-this-product-batch')
        self.execute(False, [dict(cookie=1)])
        self.assertEqual(packet.read_bytes(), b'not-created-by-this-product-batch')

    def test_debug_abort_removes_packets_already_created_for_partial_plan(self):
        for cookie in (1, 2):
            (self.root/f'packet-{cookie}.bin').write_bytes(b'debug packet')
        self.execute(True, [dict(cookie=1), dict(cookie=2)])
        self.assertEqual(list(self.root.iterdir()), [])

    def test_empty_plan_does_not_remove_files_in_either_mode(self):
        sentinel = self.root/'packet-1.bin'
        sentinel.write_bytes(b'sentinel')
        for debug in (False, True):
            with self.subTest(debug=debug):
                self.execute(debug, [])
                self.assertEqual(sentinel.read_bytes(), b'sentinel')

    def test_debug_missing_expected_packet_remains_visible(self):
        with self.assertRaises(FileNotFoundError):
            self.execute(True, [dict(cookie=1)])


if __name__ == '__main__':
    unittest.main()
