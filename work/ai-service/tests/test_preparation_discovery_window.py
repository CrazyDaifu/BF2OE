"""Discovery windows start with usable requests, using synthetic observer I/O."""
import importlib.util
import os
from pathlib import Path
import struct
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE = Path(__file__).resolve().parents[1]
SOURCE = SERVICE/'source/candidates/ai-joint-cancel-race-20261024/product_preparation.py'
spec = importlib.util.spec_from_file_location('discovery_window_preparation', SOURCE)
preparation = importlib.util.module_from_spec(spec)
spec.loader.exec_module(preparation)
TEMP_ROOT = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)


class DiscoveryWindowTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.clock = SimpleNamespace(now=0)
        self.clock.monotonic = lambda: self.clock.now
        self.events = []
        self.decoder = SimpleNamespace(CAPACITY=32768, drain=self.drain)
        self.header = bytearray(0x54)
        self.header[:8] = b'BF2HSP01'
        struct.pack_into('<I', self.header, 28, 1)
        struct.pack_into('<I', self.header, 0x44, 2)
        self.time_patch = patch.object(preparation, 'time', self.clock)
        self.time_patch.start()
        self.addCleanup(self.time_patch.stop)

    def drain(self, *_):
        result, self.events = self.events, []
        return result

    def discovery(self, lane='local', **kwargs):
        return preparation.Discovery(lane, self.root, self.root/lane,
            dict(pid=7, creation_ticks=8, native_lifecycle={}), {}, self.decoder,
            lambda *_: None, 8, 2, **kwargs)

    def pair(self, lane, index=1):
        request = dict(kind=1, **{f'w{i}': 0 for i in range(16)})
        ready = dict(kind=2, **{f'w{i}': 0 for i in range(16)})
        request.update(w0=index, w3=0x1000+index, w4=0, w5=1,
            w12=0x2000+index, w14=3, sequence_extended=2*index-1)
        ready.update(w0=index, w1=0x1000+index, w2=2, w3=0x3000,
            w4=0x4000, w5=0, w6=1, w13=0x2000+index,
            w10=3, sequence_extended=2*index)
        if lane == 'cluster':
            ready['w5'] = 0x5000
        return [request, ready]

    def observe(self, discovery, at, events=()):
        self.clock.now = at
        self.events.extend(events)
        return discovery.observe(None, 0x10000, self.header)

    def test_late_first_request_keeps_full_window_and_collects_second_map(self):
        for lane in ('local', 'cluster'):
            with self.subTest(lane=lane):
                self.clock.now = 0
                discovery = self.discovery(lane)
                self.assertFalse(self.observe(discovery, 0))
                self.assertFalse(self.observe(discovery, 19))
                self.assertFalse(self.observe(discovery, 20, self.pair(lane)))
                self.assertFalse(self.observe(discovery, 21, self.pair(lane, 2)))
                self.assertFalse(self.observe(discovery, 27.999))
                self.assertTrue(self.observe(discovery, 28))
                self.assertEqual(len(discovery.requests), 2)
                self.assertEqual(discovery.ready_pairs, 2)

    def test_early_first_request_also_keeps_full_window(self):
        discovery = self.discovery()
        self.assertFalse(self.observe(discovery, 0))
        self.assertFalse(self.observe(discovery, 2, self.pair('local')))
        self.assertFalse(self.observe(discovery, 8))
        self.assertTrue(self.observe(discovery, 10))

    def test_unmatched_input_and_ready_do_not_start_window(self):
        discovery = self.discovery()
        self.assertFalse(self.observe(discovery, 0))
        request, ready = self.pair('local')
        self.assertFalse(self.observe(discovery, 20, [request]))
        self.assertFalse(self.observe(discovery, 40))
        self.assertFalse(self.observe(discovery, 41, [ready]))
        self.assertFalse(self.observe(discovery, 48.999))
        self.assertTrue(self.observe(discovery, 49))

    def test_repeated_ready_does_not_extend_fixed_window_or_exceed_map_cap(self):
        discovery = self.discovery()
        self.assertFalse(self.observe(discovery, 0))
        self.assertFalse(self.observe(discovery, 20, self.pair('local')))
        self.assertFalse(self.observe(discovery, 21, self.pair('local', 2)))
        self.assertFalse(self.observe(discovery, 27, self.pair('local', 3)))
        self.assertTrue(self.observe(discovery, 28))
        self.assertEqual(len(discovery.requests), 2)

    def test_empty_wait_has_no_new_deadline_and_stop_remains_immediate(self):
        discovery = self.discovery()
        self.assertFalse(self.observe(discovery, 0))
        self.assertFalse(self.observe(discovery, 10000))
        (self.root/'STOP').touch()
        self.assertTrue(self.observe(discovery, 10001))
        self.assertTrue(discovery.cancelled)
        self.assertEqual(len(discovery.requests), 0)

    def test_stop_during_window_does_not_wait_for_remaining_time(self):
        discovery = self.discovery()
        self.assertFalse(self.observe(discovery, 0))
        self.assertFalse(self.observe(discovery, 20, self.pair('local')))
        (self.root/'STOP').touch()
        self.assertTrue(self.observe(discovery, 21))

    def test_capture_only_still_uses_install_deadline_and_sample_limit(self):
        for lane in ('local', 'cluster'):
            with self.subTest(lane=lane):
                self.clock.now = 0
                discovery = self.discovery(lane, capture_only=True, max_wait_seconds=30)
                self.assertFalse(self.observe(discovery, 0))
                self.assertFalse(self.observe(discovery, 29, self.pair(lane)))
                self.assertTrue(self.observe(discovery, 30))
                self.assertEqual(discovery.stop_reason, 'deadline')
                discovery = self.discovery(lane, capture_only=True, max_wait_seconds=30)
                self.assertFalse(self.observe(discovery, 40))
                self.assertTrue(self.observe(discovery, 41,
                    self.pair(lane)+self.pair(lane, 2)))
                self.assertEqual(discovery.stop_reason, 'sample_limit')


if __name__ == '__main__':
    unittest.main()
