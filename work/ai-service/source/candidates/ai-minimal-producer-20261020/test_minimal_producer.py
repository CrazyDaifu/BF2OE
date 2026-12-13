import struct
import unittest
import importlib.util
from pathlib import Path
from minimal_producer import Layout, read_frame


class Reader:
    def __init__(self):
        self.memory, self.calls, self.mutations = {}, [], {}

    def put(self, address, fmt, *values):
        for i, b in enumerate(struct.pack(fmt, *values)):
            self.memory[address+i] = b

    def read(self, address, size):
        self.calls.append((address, size))
        ordinal = sum(a == address for a, _ in self.calls)
        mutation = self.mutations.get((address, ordinal))
        if mutation:
            mutation(self)
        try:
            return bytes(self.memory[address+i] for i in range(size))
        except KeyError:
            return None


class ProducerTests(unittest.TestCase):
    def setUp(self):
        self.layout = Layout(0x400000, 0xF11000, 0x10000000)
        self.r = Reader()
        self.manager, self.slots = 0x20000000, 0x20001000
        self.holder, self.bot, self.adapter = 0x20002000, 0x20003000, 0x20004000
        self.player, self.controlled, self.owner = 0x20005000, 0x20006000, 0x20007000
        self.vptr = 0x800000
        r, l = self.r, self.layout
        r.put(l.aidll_base+l.manager_global_rva, '<I', self.manager)
        r.put(self.manager, '<I', l.aidll_base+l.manager_vtable_rva)
        r.put(self.manager+0x24, '<II', self.slots, self.slots+4)
        r.put(self.slots, '<I', self.holder)
        r.put(self.holder, '<I', self.bot)
        r.put(self.bot, '<I', l.aidll_base+l.botmain_vtable_rva)
        r.put(self.bot+0xB0, '<I', self.adapter)
        r.put(self.adapter+4, '<I', self.player)
        r.put(self.player, '<I', l.exe_base+l.player_vtable_rva)
        r.put(self.player+0xB8, '<I', 7)
        r.put(self.player+0xD8, '<I', 1)
        r.put(self.player+0x80, '<I', self.controlled)
        r.put(self.controlled+4, '<I', self.owner)
        r.put(self.owner, '<II', self.vptr, 0)
        r.put(self.vptr+0x68, '<I', l.exe_base+l.position_getter_rva)
        r.put(self.owner+0xB8, '<fff', 10, 20, 30)

    def frame(self, **kwargs):
        ticks = iter([100, 200])
        return read_frame(self.r, self.layout, epoch=1, sequence=1,
                          clock=lambda: next(ticks), **kwargs)

    def test_normal_minimal_chain_and_capture_interval(self):
        out = self.frame()
        self.assertEqual(out['entities'][0]['position_xyz'], [10, 20, 30])
        self.assertEqual(out['entities'][0]['team'], 1)
        self.assertEqual((out['capture_start_ns'], out['capture_end_ns']), (100, 200))
        self.assertFalse(out['engine_apply_allowed'])
        self.assertFalse(out['native_lifetime_confirmed'])

    def test_no_plan_order_fire_or_a0_access(self):
        self.frame()
        forbidden = (self.bot+0x78, self.bot+0x80, self.bot+0xA0, self.bot+0x1A8)
        self.assertFalse(any(a <= f < a+n for a, n in self.r.calls for f in forbidden))

    def test_null_manager(self):
        self.r.put(self.layout.aidll_base+self.layout.manager_global_rva, '<I', 0)
        with self.assertRaisesRegex(ValueError, 'manager'):
            self.frame()

    def test_invalid_counts(self):
        for count in (0, 257):
            self.r.put(self.manager+0x24, '<II', self.slots, self.slots+count*4)
            with self.assertRaisesRegex(ValueError, 'count'):
                self.frame()

    def test_slot_content_change_aborts_batch_even_same_bounds(self):
        self.r.mutations[(self.slots, 2)] = lambda r: r.put(self.slots, '<I', 0)
        with self.assertRaisesRegex(ValueError, 'roster changed'):
            self.frame()

    def test_roster_bounds_change_aborts(self):
        self.r.mutations[(self.manager+0x24, 2)] = lambda r: r.put(
            self.manager+0x24, '<II', self.slots, self.slots+8)
        with self.assertRaisesRegex(ValueError, 'roster changed'):
            self.frame()

    def test_team_owner_or_position_change_rejects_row(self):
        cases = ((self.player+0xD8, '<I', (2,)),
                 (self.controlled+4, '<I', (self.owner+100,)),
                 (self.owner+0xB8, '<fff', (11, 20, 30)))
        for address, fmt, values in cases:
            with self.subTest(address=address):
                self.setUp()
                self.r.mutations[(address, 2)] = lambda r, a=address, f=fmt, v=values: r.put(a, f, *v)
                out = self.frame()
                self.assertEqual(out['entities'], [])
                self.assertEqual(out['producer_rejected'], {'identity or position changed': 1})

    def test_cache_flags_getter_and_nonfinite_reject(self):
        for flags in (0x20, 0x80000):
            self.r.put(self.owner, '<II', self.vptr, flags)
            self.assertEqual(self.frame()['entities'], [])
        self.r.put(self.owner, '<II', self.vptr, 0)
        self.r.put(self.vptr+0x68, '<I', 0)
        self.assertEqual(self.frame()['entities'], [])
        self.r.put(self.vptr+0x68, '<I', self.layout.exe_base+self.layout.position_getter_rva)
        self.r.put(self.owner+0xB8, '<fff', float('nan'), 20, 30)
        self.assertEqual(self.frame()['entities'], [])

    def test_runtime_cannot_bypass_upper_layer(self):
        with self.assertRaisesRegex(ValueError, 'upper-layer'):
            self.frame(scope='runtime_external_observation')
        self.assertEqual(self.r.calls, [])

    def test_output_normalizes_with_existing_adapter(self):
        path = Path(__file__).resolve().parents[3] / 'temp/runs/async-ai-capture-20261020/snapshot_adapter.py'
        spec = importlib.util.spec_from_file_location('existing_snapshot_adapter', path)
        adapter = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(adapter)
        out = adapter.normalize(self.frame(), allow_fixture=True)
        self.assertEqual(out['worker_input']['entities'][0]['x'], 10)
        self.assertEqual(out['worker_input']['entities'][0]['z'], 30)
        self.assertFalse(out['host_metadata']['engine_lifetime_confirmed'])


if __name__ == '__main__':
    unittest.main()
