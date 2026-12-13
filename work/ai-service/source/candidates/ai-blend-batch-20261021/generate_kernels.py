"""Extract the supported 2907 numerical code, with explicit relocation tables."""
import hashlib
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent
EXE = Path('G:/BF2/BF2.exe')
SHA = '2907aed2358f3ba03c05f584927f1d80c7cc191f1b7d8be74211d935f49fe334'


def generate():
    raw = EXE.read_bytes()
    if hashlib.sha256(raw).hexdigest() != SHA:
        raise ValueError('unsupported EXE byte identity')
    pe = struct.unpack_from('<I', raw, 0x3c)[0]
    if raw[pe:pe + 4] != b'PE\0\0' or struct.unpack_from('<H', raw, pe + 4)[0] != 0x14c:
        raise ValueError('expected PE32/i386')
    count, opt = struct.unpack_from('<H', raw, pe + 6)[0], struct.unpack_from('<H', raw, pe + 20)[0]
    sections = [struct.unpack_from('<8sIIII', raw, pe + 24 + opt + i * 40) for i in range(count)]

    def read(va, size):
        rva = va - 0x400000
        for _, virtual_size, address, disk_size, offset in sections:
            if address <= rva and rva + size <= address + disk_size:
                return raw[offset + rva - address:offset + rva - address + size]
        raise ValueError(f'unmapped VA {va:x}')

    arrays = {'slerp_bytes': read(0x6D9290, 0x185), 'clamp_bytes': read(0x402EE0, 0x22),
              'lerp_bytes': read(0x7F509E, 0x7F50E7 - 0x7F509E) + b'\xc3',
              'final_lerp_bytes': read(0x7F51EA, 0x7F525C - 0x7F51EA) + b'\xc3',
              'constant_bytes': read(0x93C850, 4) + read(0x87FE78, 4) + read(0x915210, 8)}
    if arrays['slerp_bytes'][-3:] != bytes.fromhex('c20c00') or arrays['clamp_bytes'][-3:] != bytes.fromhex('c20c00'):
        raise ValueError('unexpected native return')
    patches = []
    for va, own_offset in ((0x93C850, 0x300), (0x87FE78, 0x304), (0x915210, 0x308)):
        needle = struct.pack('<I', va)
        offsets = [i for i in range(len(arrays['slerp_bytes']) - 3) if arrays['slerp_bytes'][i:i + 4] == needle]
        if not offsets:
            raise ValueError('missing constant operand')
        patches.extend((i, own_offset) for i in offsets)
    calls = []
    for va, target, own_offset in ((0x6D92FA, 0x402EE0, 0x200), (0x6D92FF, 0x83D93E, 0x240),
                                   (0x6D9377, 0x402EE0, 0x200), (0x6D937C, 0x83D93E, 0x240)):
        pos = va - 0x6D9290
        if arrays['slerp_bytes'][pos] != 0xE8 or va + 5 + struct.unpack_from('<i', arrays['slerp_bytes'], pos + 1)[0] != target:
            raise ValueError('unexpected native call')
        calls.append((pos + 1, own_offset))
    lines = ['// Generated from exact EXE SHA256 ' + SHA, '#pragma once', '#include <cstdint>',
             'struct Patch { unsigned offset, destination; };']
    for name, value in arrays.items():
        lines.append('static const unsigned char ' + name + '[] = {' + ','.join(f'0x{x:02x}' for x in value) + '};')
    for name, values in (('constant_patches', patches), ('call_patches', calls)):
        lines.append('static const Patch ' + name + '[] = {' + ','.join('{%d,%d}' % p for p in values) + '};')
    (ROOT / 'kernel_bytes.h').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('Generated exact native kernels; constants:', arrays['constant_bytes'].hex())


if __name__ == '__main__':
    generate()
