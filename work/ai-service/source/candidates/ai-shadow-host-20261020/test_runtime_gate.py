"""Fixture process over the actual known files; never reads a running process."""
import struct
import unittest
from runtime_gate import Image, attach, recheck, AI_WINDOWS, GETTER, GETTER_RVA


class FakeReader:
    process_started_utc = 'fixture-process'
    def __init__(self, windows):
        self.windows = dict(windows)
    def alive(self):
        return True
    def read(self, address, size):
        value = self.windows.get(address)
        return value if value is not None and len(value) == size else None


class GateTests(unittest.TestCase):
    def setup_pair(self, private=False, relocated=False):
        from pathlib import Path
        exe = Path('G:/BF2/BF2.exe')
        dll = Path('G:/BF2/BF2OE/bin/AIDLL.dll' if private else 'G:/BF2/AIDLL.dll')
        base = 0x20000000 if relocated else 0x10000000
        image = Image(dll.read_bytes(), base)
        metadata = {'status': 'ready', 'pid': 123, 'process_started_utc': 'fixture-process',
                    'exe_path': str(exe), 'exe_base': 0x400000, 'exe_size': 0xF11000,
                    'aidll_path': str(dll), 'aidll_base': base, 'aidll_size': image.size}
        windows = [(0x400000+GETTER_RVA, GETTER)] + [(base+rva, image.window(rva, size)) for rva, size in AI_WINDOWS]
        return metadata, FakeReader(windows)

    def test_exact_stock_and_private_profiles(self):
        for private, expected in [(False, 'BF2-2907+STOCK-4F56'), (True, 'BF2-2907+V022-E896')]:
            metadata, reader = self.setup_pair(private)
            identity, windows = attach(metadata, reader)
            self.assertEqual(identity['profile_id'], expected)
            self.assertEqual(len(windows), 6)

    def test_relocated_pointer_windows(self):
        from pathlib import Path
        data = Path('G:/BF2/AIDLL.dll').read_bytes()
        original, relocated = Image(data, 0x10000000), Image(data, 0x20000000)
        first = struct.unpack('<I', original.window(0x13EFD0, 4))[0]
        second = struct.unpack('<I', relocated.window(0x13EFD0, 4))[0]
        self.assertEqual(second-first, 0x10000000)
        metadata, reader = self.setup_pair(relocated=True)
        attach(metadata, reader)

    def test_live_patch_rejected(self):
        metadata, reader = self.setup_pair()
        reader.windows[0x400000+GETTER_RVA] = b'\x90'*len(GETTER)
        with self.assertRaisesRegex(ValueError, 'signature mismatch'):
            attach(metadata, reader)

    def test_module_extent_rejected(self):
        metadata, reader = self.setup_pair()
        metadata['aidll_size'] += 4096
        with self.assertRaisesRegex(ValueError, 'extent mismatch'):
            attach(metadata, reader)

    def test_process_replacement_rejected(self):
        metadata, reader = self.setup_pair()
        metadata['process_started_utc'] = 'other-process'
        with self.assertRaisesRegex(ValueError, 'creation identity'):
            attach(metadata, reader)

    def test_recheck_missing_window(self):
        with self.assertRaisesRegex(ValueError, 'signature mismatch'):
            recheck(FakeReader({}), [(0x123400, b'check')])


if __name__ == '__main__':
    unittest.main()
