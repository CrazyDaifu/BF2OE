"""Execute the B420 per-node mixer and real BAF channel reads in an offline x86 emulator."""
import argparse
import math
from pathlib import Path
import struct
import sys
import zipfile

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDI, UC_X86_REG_ESI, UC_X86_REG_ESP,
                               UC_X86_REG_EIP, UC_X86_REG_EBP, UC_X86_REG_FPSW, UC_X86_REG_FPCW, UC_X86_REG_MXCSR)

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'diagnostics'))
from pose_lifetime import PROBES, analyze
from replay_sight_shadow import clip_records, reference_image, require

STOP, ACC, NODES, DESC, STACK = 0x210000, 0x220000, 0x221000, 0x222000, 0x308000
A, B = 0x230000, 0x250000
STUB = 0x280000
OUT = STUB + 64


class Replay:
    def __init__(self, image):
        u = self.u = Uc(UC_ARCH_X86, UC_MODE_32)
        u.mem_map(0x400000, 0x700000)
        u.mem_write(0x400000, image)
        u.mem_map(0x200000, 0x110000)
        self.trace, self.outputs, self.frees = [], [], []
        self.pending = None
        self.snapshot = {}
        self.live = {}
        self.fast = False
        self.skips = 0
        # Isolated reference for the external x87 _CIacos. Both sides use this same shim.
        u.mem_write(STUB, b'\xdd\x1d' + struct.pack('<I', OUT) + b'\xcc\xdd\x05' +
                    struct.pack('<I', OUT) + b'\xc3')
        self.put(0x87F5C8, STUB)
        for pc in (*PROBES, STUB + 6, 0x402D10, 0x402D20, 0x7FFE50, 0x7FFEA0,
                   0x7F4F93, 0x7F4FAB, 0x7F5048):
            u.hook_add(UC_HOOK_CODE, self.on_code, begin=pc, end=pc)

    def put(self, address, *words):
        self.u.mem_write(address, struct.pack('<' + 'I'*len(words), *words))

    def read(self, address):
        return int.from_bytes(self.u.mem_read(address, 4), 'little')

    def run(self, pc, this, *args, stop=STOP):
        self.put(STACK, STOP, *args)
        self.u.reg_write(UC_X86_REG_ESP, STACK)
        self.u.reg_write(UC_X86_REG_ECX, this)
        self.u.emu_start(pc, stop, count=2000000)
        require(self.u.reg_read(UC_X86_REG_EIP) == stop, 'Instruction budget exceeded')

    def on_code(self, u, pc, size, _):
        reg, r = u.reg_read, self.read
        sp, ecx = reg(UC_X86_REG_ESP), reg(UC_X86_REG_ECX)
        if pc == STUB + 6:
            x, = struct.unpack('<d', u.mem_read(OUT, 8))
            u.mem_write(OUT, struct.pack('<d', math.acos(x)))
            u.reg_write(UC_X86_REG_EIP, pc+1)
            return
        if pc in (0x402D10, 0x402D20):
            self.frees.append(r(sp+4))
            u.reg_write(UC_X86_REG_ESP, sp+4)
            u.reg_write(UC_X86_REG_EIP, r(sp))
            return
        if pc in (0x7FFE50, 0x7FFEA0):
            key = (ecx-0x3c, r(sp+4), r(sp+8), pc)
            if self.fast and key in self.snapshot and self.live.get(key[0]) == self.identity(key[0]):
                u.mem_write(r(sp+12), self.snapshot[key])
                u.reg_write(UC_X86_REG_ESP, sp+16)
                u.reg_write(UC_X86_REG_EIP, r(sp))
                self.skips += 1
            return
        if pc in (0x7F4F93, 0x7F4FAB, 0x7F5048):
            if self.pending is None:  # Double sampling also joins at 7F5048.
                return
            quat, pos = self.pending
            self.outputs.append((pc, bytes(u.mem_read(quat, 16)), bytes(u.mem_read(pos, 12)),
                                 reg(UC_X86_REG_FPSW), reg(UC_X86_REG_FPCW), reg(UC_X86_REG_MXCSR)))
            self.pending = None
            return
        if pc == 0x7FCC70:
            self.live.pop(ecx, None)
            self.snapshot = {k:v for k,v in self.snapshot.items() if k[0] != ecx}
        if pc == 0x7FD553:
            resource = reg(UC_X86_REG_EBX)
            self.live[resource] = self.identity(resource)
            # File service cleanup is out of scope.
            u.reg_write(UC_X86_REG_EIP, pc+5)
        if pc == 0x7FCD10:
            self.pending = (r(sp+12), r(sp+16))
        registers = {'@eax': UC_X86_REG_EAX, '@ebx': UC_X86_REG_EBX, '@ecx': UC_X86_REG_ECX,
                     '@edi': UC_X86_REG_EDI, '@esi': UC_X86_REG_ESI, '@esp': UC_X86_REG_ESP}

        def value(expr):
            if expr in registers:
                return reg(registers[expr])
            name, _, offset = expr[expr.index('(')+1:-1].partition('+')
            addr = reg(registers[name]) + int(offset or '0', 16)
            return r(addr) & (255 if expr.startswith('by') else 0xffffffff)
        label, *args = PROBES[pc]
        self.trace.append('POSE1 ' + label + ' 1' + ''.join(f' {value(arg):x}' for arg in args))

    def identity(self, resource):
        return tuple(self.read(resource+offset) for offset in (0x30, 0x3c, 0x40)) + (
            self.u.reg_read(UC_X86_REG_FPCW),)

    def publish(self, resource, token, table):
        # Object identity fences generations even when all metadata recurs.
        if self.live.get(resource) is not token:
            return False
        self.snapshot.update(table)
        return True

    def install(self, resource, packed):
        u = self.u
        count, frames, precision = struct.unpack_from('<III', packed)
        require(8 <= count <= 70 and len(packed) < 0xe000, 'Unexpected fixture size')
        self.run(0x7FCC30, resource)
        ids, mapping, table = resource+128, resource+384, resource+640
        # Selected eight tracks. Unsorted descriptor IDs, inactive node four.
        count = 8
        self.put(resource+0x24, 0xffffffff, count, ids, mapping, count)
        self.put(resource+0x14, 0, 0, 0x3f000000, 1)
        self.put(resource+0x3c, frames | count << 16 | precision << 24, table)
        u.mem_write(ids, struct.pack('<8H', 7, 5, 1, 4, 6, 3, 2, 8))
        u.mem_write(mapping, struct.pack('<9H', 65535, *range(8)))
        at = 12
        for j in range(count):
            size = struct.unpack_from('<H', packed, at+12)[0]*2
            addr = resource + 0x1000 + at
            u.mem_write(table+j*16, packed[at:at+12] + struct.pack('<I', addr))
            u.mem_write(addr, packed[at+14:at+14+size])
            at += 14 + size
        # Synthetic loader input, real publication instruction only.
        u.reg_write(UC_X86_REG_EBX, resource)
        self.run(0x7FD550, resource, stop=0x7FD558)
        self.fast = False
        table = {}
        for j in range(8):
            for frame in (0, 1):
                for pc, length in ((0x7FFE50,16), (0x7FFEA0,12)):
                    self.run(pc, resource+0x3c, j, frame, OUT+32)
                    table[resource,j,frame,pc] = bytes(u.mem_read(OUT+32,length))
        return self.live[resource], table

    def mix(self, layers):
        self.put(ACC, 0x3f800000, NODES)
        self.put(ACC+0x14, 9)
        self.put(ACC+0x3c, DESC, DESC+len(layers)*28, 0)
        for bone in range(9):
            node = NODES+bone*72
            self.u.mem_write(node, bytes(72))
            for off in (0,20,40):
                self.put(node+off,0x3f800000)
            self.u.mem_write(node+69, bytes([bone not in (0,4)]))
        for i,(first,second,weight) in enumerate(layers):
            self.put(DESC+i*28,weight,first,0,0x3f000000,weight,second,0)
        self.run(0x7F4E10, ACC)
        require(self.frees[-1] == DESC and self.read(ACC+0x3c)==0, 'Descriptor release')
        return bytes(self.u.mem_read(NODES,9*72))

    def retire(self, resource):
        start = len(self.frees)
        self.run(0x7FCCE0, resource)
        # 7FCC70 frees backing storage without clearing the loaded byte.
        require(self.read(resource) & 255 == 1, 'Unexpected loaded byte after teardown')
        return self.frees[start:]


def check_loader(image, files):
    """Replay actual v4 parsing from after the file read to publication and release."""
    obj = Replay(image)
    u = obj.u
    source, arena = 0x320000, 0x340000
    u.mem_map(source, 0x40000)
    allocations = {}

    def allocate(emu, pc, size, _):
        nonlocal cursor
        sp = emu.reg_read(UC_X86_REG_ESP)
        length = obj.read(sp+4)
        require(0 < length <= arena+0x20000-cursor, 'Loader fixture capacity')
        allocations[cursor] = length
        emu.reg_write(UC_X86_REG_EAX, cursor)
        cursor += (length+15) & ~15
        emu.reg_write(UC_X86_REG_EIP, obj.read(sp))
        emu.reg_write(UC_X86_REG_ESP, sp+4)

    def before_free(emu, pc, size, _):
        require(not obj.frees and not (obj.read(A) & 255) and obj.read(0xa33bdc) == source+len(raw),
                'Snapshot boundary must precede release and publication')
        require(emu.mem_read(source, len(raw)) == raw, 'Load buffer changed')
        captured.append(pc)

    u.hook_add(UC_HOOK_CODE, before_free, begin=0x7fd50a, end=0x7fd50a)
    u.hook_add(UC_HOOK_CODE, allocate, begin=0x402cf0, end=0x402cf0)
    for raw in files:
        require(len(raw) <= 0x20000, 'Loader input too large')
        packed = b''.join(clip_records(raw))
        count, frames, precision = struct.unpack_from('<III', packed)
        ids = struct.unpack_from('<' + 'H'*count, raw, 6)
        require(count <= 255 and max(ids) < 4096, 'Unsupported fixture mapping')
        allocations.clear()
        obj.frees.clear()
        cursor = arena
        obj.run(0x7fcc30, A)
        u.mem_write(source, raw)
        obj.put(0xa33bd8, source, source)
        u.reg_write(UC_X86_REG_EBX, A)
        u.reg_write(UC_X86_REG_EBP, STACK + 0x100)
        captured = []
        obj.run(0x7fd2e9, A, stop=0x7fd558)
        require(captured == [0x7fd50a], 'Missing snapshot point')
        require(obj.frees == [source] and obj.read(0xa33bdc) == source+len(raw),
                'Temporary input was not consumed exactly once')
        u.mem_write(source, bytes(len(raw)))
        require(A in obj.live and obj.read(A+0x28) == count and
                obj.read(A+0x3c) == (frames | count << 16 | precision << 24), 'Header')
        id_ptr, mapping, table = (obj.read(A+offset) for offset in (0x2c, 0x30, 0x40))
        require(u.mem_read(id_ptr, 2*count) == raw[6:6+2*count], 'Bone identifiers')
        at = 12
        for j, bone in enumerate(ids):
            require(obj.read(mapping+2*bone) & 65535 == j, 'Mapping')
            length = 2*struct.unpack_from('<H', packed, at+12)[0]
            track = table+16*j
            ptr = obj.read(track+12)
            require(allocations[ptr] == length and u.mem_read(track, 12) == packed[at:at+12] and
                    u.mem_read(ptr, length) == packed[at+14:at+14+length], 'Compressed track')
            at += 14+length
        released = obj.retire(A)
        require(len(released) == count+3 and sorted(released) == sorted(allocations) and A not in obj.live,
                'Release mismatch')
        u.mem_write(arena, bytes(cursor-arena))
    info = analyze(obj.trace)
    require(len(info['generations']) == len(files) and not info['openSnapshots'] and
            not info['openResources'] and all(g['snapshot'] and g['release'] for g in info['generations']),
            'Missing or inconsistent snapshot and lifetime markers')
    print('PASS: actual B420 loader body and release', len(files))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--trace', type=Path, help='Write simulated markers to a new file')
    args = parser.parse_args()
    data = reference_image(ROOT)
    image = pefile.PE(data=data,fast_load=True).get_memory_mapped_image()
    with zipfile.ZipFile(args.game/'mods/bf2/Objects_client.zip') as z:
        names = sorted(x for x in z.namelist() if '/3p/' in x.lower() and x.lower().endswith('runforward.baf'))
        require(len(names) >= 3 and all(z.getinfo(x).file_size < 4000000 for x in names[:3]),
                'Missing or oversized replay clips')
        clips = [b''.join(clip_records(z.read(x))) for x in names[:3]]
    for control in (0x7f, 0x27f, 0x37f):
        direct = compare(image, clips, control)
        print(f'x87 {control:x} passed')
    if args.trace:
        with args.trace.open('x', encoding='ascii') as stream:
            print(*direct[2], sep='\n', file=stream)
    print('PASS: per-sample values, FP state, mixer output and event order')

def compare(image, clips, control, dense=None):
    def install(obj, resource, index):
        token, table = obj.install(resource, clips[index])
        if dense is not None and fast:
            for key, original in table.items():
                _, track, frame, pc = key
                start = (frame*8 + track)*28 + (0 if pc == 0x7FFE50 else 16)
                value = dense[index][start:start+len(original)]
                require(value == original, 'Predecoded channel mismatch')
                table[key] = value
        return token, table

    passes = []
    for fast in (False, True):
        obj = Replay(image)
        obj.u.reg_write(UC_X86_REG_FPCW, control)
        stale, old = install(obj, A, 0)
        token, second = install(obj, B, 1)
        require(obj.publish(A, stale, old), 'Initial publication')
        obj.fast = fast
        half, full = 0x3f000000, 0x3f800000
        nodes = []

        def check(layers, order):
            offset = len(obj.trace)
            nodes.append(obj.mix(layers))
            observed = [(int(line.split()[4],16),int(line.split()[3],16)) for line in obj.trace[offset:]
                        if line.startswith('POSE1 sample ')]
            expected = [(bone, source) for bone in (1,2,3,5,6,7,8) for source in order]
            require(observed == expected, f'Order mismatch: {observed}')
        check([(A,0,half)], [A])
        check([(A,B,half)], [A,B])  # B still pending, always take native reads.
        require(obj.publish(B, token, second), 'Delayed publication')
        check([(A,0,half),(B,0,half)], [A,B])
        check([(A,0,half),(B,0,full)], [B])
        check([(x,0,half) for x in (A,B,A,B,A,B)], [B,A,B,A,B])
        previous = obj.snapshot.copy()

        def release(resource):
            expected = [resource+384,resource+128]
            expected += [obj.read(resource+640+16*j+12) for j in range(8)]
            expected += [resource+640]
            require(obj.retire(resource) == expected, 'Free order mismatch')
            require(all(k[0] != resource for k in obj.snapshot), 'Stale entry')
        release(A)
        check([(B,0,half)], [B])
        require(not obj.publish(A, stale, old), 'Late result after retirement')
        current, new = install(obj, A, 2)
        require(stale == current and not obj.publish(A, stale, old), 'Same-address stale result')
        require(obj.publish(A, current, new), 'Same-address new result')
        require(any(v!=previous[k] for k,v in obj.snapshot.items() if k[0]==A), 'No ABA contrast')
        obj.fast = fast
        check([(A,0,half)], [A])
        release(A)
        release(B)
        info = analyze(obj.trace)
        if fast:
            print(info['counts'], info['sites'], 'predecoded reads', obj.skips)
        require(info['counts'].get('pairedTrack') == len(obj.outputs) == 91 and
                info['counts'].get('addressReused') == 1 and not info['openResources'] and
                not info['openMixers'] and obj.skips == (336 if fast else 0), 'Incomplete trace')
        passes.append((nodes, obj.outputs, obj.trace))
    direct, shadow = passes
    require(direct[0] == shadow[0] and direct[2] == shadow[2], 'Nodes or consumption changed')
    require([v[:3] for v in direct[1]] == [v[:3] for v in shadow[1]], 'Sample output mismatch')
    require(direct[1] == shadow[1], 'Per-sample FP state changed')
    return direct


if __name__ == '__main__':
    main()
