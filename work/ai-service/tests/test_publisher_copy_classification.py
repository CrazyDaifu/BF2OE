"""Call the production publisher DLL on owned memory; no target process needed."""
import argparse
import ctypes as C
import hashlib
from pathlib import Path
import struct
import sys
import unittest

SERVICE = Path(__file__).resolve().parents[1]
DLL_PATH = SERVICE/'source/candidates/ai-shared-batch-lock-20261024/shared_access.dll'
MAPPING_SIZE, PREFIX, SLOTS = 0xA71000, 0x1000, 0x410000
PID, TICKS, NONCE, BASE = 12345, 134376642676388565, 0x123456789ABCDEF, 0x90000000
SLOT_SIZES, FORMAL_SIZES = {26:0x10000, 30:0xCC000}, {26:0x490000, 30:0xA70000}
_dll = _operation = None


class NativeResult(C.Structure):
    _fields_ = [('ok',C.c_uint32), ('before',C.c_uint32), ('after',C.c_uint32),
        ('reserved',C.c_uint32), *[(name,C.c_uint64) for name in
        ('read_calls','read_bytes','write_calls','write_bytes')], ('error',C.c_char*192),
        *[(name,C.c_uint64) for name in ('compared_pages','copied_pages','packet_copy_bytes',
          'packet_requested_bytes','proof_copy_bytes','proof_requested_bytes','full_publish',
          'shadow_hit','shadow_rejected')], *[(name,C.c_uint32) for name in
          ('fault_code','fault_offset','fault_size','partial_write')]]


def access():
    global _dll, _operation
    if _operation is None:
        if C.sizeof(NativeResult) != 328:
            raise RuntimeError('publisher Result ABI size differs')
        _dll = C.CDLL(str(DLL_PATH))
        _operation = _dll.shared_operation_receipt_v1
        _operation.argtypes = (C.c_void_p,C.c_uint32,C.c_uint32,C.c_uint64,C.c_uint64,
            C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_uint32,C.c_void_p,
            C.c_void_p,C.c_void_p,C.c_uint32,C.c_uint32,C.POINTER(NativeResult))
        _operation.restype = None
    return _operation


class OwnedAllocation:
    def __init__(self, variant, debug):
        self.variant, self.slot_size = variant, SLOT_SIZES[variant]
        self.buffer = C.create_string_buffer(MAPPING_SIZE)
        self.address = C.addressof(self.buffer)
        descriptor = struct.pack('<8s10I2Q', b'BF2SHM01', 2, 1, PID,
            1 if variant == 26 else 2, variant, FORMAL_SIZES[variant],
            BASE, PREFIX, MAPPING_SIZE, 0, TICKS, NONCE)
        C.memmove(self.address, descriptor, len(descriptor))
        self.write(0, b'BF2HSP01')
        for offset, value in ((8,1), (12,1), (20,32768), (24,64), (28,1),
                              (32,variant), (0x44,2), (0x48,1)):
            self.write(offset, struct.pack('<I', value))
        self.write(0x1800, struct.pack('<4IQ2I', 0x314D4941, 1, int(debug),
                                     1024, NONCE, 0, 0))

    def write(self, offset, raw):
        C.memmove(self.address + PREFIX + offset, raw, len(raw))

    def slot(self):
        return C.string_at(self.address + PREFIX + SLOTS, self.slot_size)

    def publish(self, packet, shadow=None, debug=False):
        result = NativeResult()
        packet_buffer = C.create_string_buffer(packet)
        shadow_buffer = C.create_string_buffer(shadow) if shadow is not None else None
        access()(self.address, MAPPING_SIZE, PID, TICKS, NONCE, BASE, self.variant,
            1, 0, struct.unpack_from('<I',packet,4)[0], packet_buffer, shadow_buffer,
            None, 0, int(debug), C.byref(result))
        return result


class PublishClassification(unittest.TestCase):
    def full(self, variant, debug):
        owned = OwnedAllocation(variant, debug)
        packet = bytearray(owned.slot_size)
        struct.pack_into('<3I', packet, 0, 1, 77, 88)
        for page in range(owned.slot_size//4096):
            packet[page*4096+512] = (page % 255)+1
        result = owned.publish(bytes(packet), debug=debug)
        self.assertEqual(result.ok, 1, result.error)
        self.assertEqual((result.before, result.after), (0,2))
        self.assertEqual(result.full_publish, 1)
        self.assertEqual(result.copied_pages, owned.slot_size//4096)
        self.assertEqual(result.packet_copy_bytes, owned.slot_size-4)
        expected = bytearray(packet)
        struct.pack_into('<I', expected, 0, 2)
        self.assertEqual(owned.slot(), bytes(expected))

    def test_local_full_compact(self):
        self.full(26, False)

    def test_cluster_full_compact(self):
        self.full(30, False)

    def test_local_full_debug(self):
        self.full(26, True)

    def test_cluster_full_debug(self):
        self.full(30, True)

    def test_cluster_exactly_sixteen_dirty_pages_is_sparse(self):
        owned = OwnedAllocation(30, True)
        shadow = bytearray(owned.slot_size)
        struct.pack_into('<3I', shadow, 0, 0, 77, 88)
        # The live EMPTY header matches the previous proof. Only pages 1..16
        # change; packet state is excluded from dirty-page comparisons.
        owned.write(SLOTS, bytes(shadow))
        packet = bytearray(shadow)
        struct.pack_into('<I', packet, 0, 1)
        for page in range(1,17):
            packet[page*4096+512] = page
        result = owned.publish(bytes(packet), bytes(shadow), debug=True)
        self.assertEqual(result.ok, 1, result.error)
        self.assertEqual((result.before, result.after), (0,2))
        self.assertEqual(result.shadow_hit, 1)
        self.assertEqual(result.compared_pages, 204)
        self.assertEqual(result.copied_pages, 16)
        self.assertEqual(result.packet_copy_bytes, 16*4096)
        self.assertEqual(result.full_publish, 0)
        expected = bytearray(packet)
        struct.pack_into('<I', expected, 0, 2)
        self.assertEqual(owned.slot(), bytes(expected))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll', type=Path, default=DLL_PATH,
                        help='Exact production shared_access.dll to exercise')
    options, test_args = parser.parse_known_args()
    DLL_PATH = options.dll.resolve()
    print('Production DLL:', DLL_PATH, flush=True)
    print('SHA256:', hashlib.sha256(DLL_PATH.read_bytes()).hexdigest(), flush=True)
    unittest.main(argv=[sys.argv[0], *test_args], verbosity=2)
