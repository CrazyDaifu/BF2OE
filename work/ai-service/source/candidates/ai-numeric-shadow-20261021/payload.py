"""Stack-only producer for the 3210E0 numerical leaf; native execution unchanged."""
import struct
SITES = {
 1: {'name':'numeric_begin','rva':0x321E28,'original':bytes.fromhex('e8b3f2ffff')},
 2: {'name':'numeric_end','rva':0x321E2D,'original':bytes.fromhex('84c074d1d945fc')},
}
ENTRY_RVA,ENTRY_ORIGINAL=SITES[1]['rva'],SITES[1]['original']
EXIT_RVA_ARGUMENT=str(SITES[2]['rva'])
EXIT_HEX_ARGUMENT=SITES[2]['original'].hex()
EVENTS,CAPACITY,EVENT_SIZE=0x10000,4096,64
SIZE=EVENTS+CAPACITY*EVENT_SIZE
VARIANT=9


class Code:
    def __init__(self, offset):
        self.offset, self.data, self.labels, self.fixups = offset, bytearray(), {}, []

    def emit(self, value): self.data.extend(bytes.fromhex(value))
    def u32(self, value): self.data.extend(struct.pack('<I', value & 0xFFFFFFFF))
    def label(self, name): self.labels[name] = self.offset + len(self.data)

    def branch(self, opcode, target):
        self.emit(opcode); self.fixups.append((len(self.data), target)); self.u32(0)

    def finish(self, base):
        for position, target in self.fixups:
            destination = base + self.labels[target] if isinstance(target, str) else target
            struct.pack_into('<I', self.data, position,
                             (destination - base - self.offset - position - 4) & 0xFFFFFFFF)
        return self.data


def logger(offset,kind,allocation,module):
    c=Code(offset)
    if kind==1:
        c.emit('68');c.u32(module+0x321E2D)
    c.emit('9c6089e6e8000000005d81ed');c.u32(offset+(5 if kind==1 else 0)+9)
    c.emit('837d0c01');c.branch('0f85','restore')
    # Restrict to the already bound scan68 lineage. All dereferences are on stack.
    c.emit('8b5608817a04');c.u32(module+0x3271CA);c.branch('0f85','restore')
    c.emit('8b0289c129d183f908');c.branch('0f82','restore')
    c.emit('648b0d0400000083e90839c8');c.branch('0f87','restore')
    c.emit('817804');c.u32(module+0x418B1F);c.branch('0f85','restore')
    if kind==1:
        c.emit('8d42d03b4618');c.branch('0f85','mismatch')
        c.emit('8d42203b4614');c.branch('0f85','mismatch')
    c.emit('b802000000f00fc145103d');c.u32(CAPACITY-1);c.branch('0f83','full')
    c.emit('89c7c1e0068d9c05');c.u32(EVENTS)
    c.emit('c74304');c.u32(kind)
    c.emit('64a1240000008943108b46088943148b461c894318c7431c');c.u32(SITES[kind]['rva'])
    for dest in list(range(32,64,4))+list(range(96,128,4)):
        c.emit('c743');c.data.append(dest);c.u32(0)
    c.emit('8b5608')
    def copy(ins,dest):
        c.emit(ins);c.emit('8943');c.data.append(dest)
    if kind==1:
        for i,displacement in enumerate((0xD0,0xD4,0xD8,0x20,0x24,0x28)):
            copy('8b42'+f'{displacement:02x}',32+i*4)
        c.emit('8b460c8b4008');c.emit('894338') # radius original ESP before CALL
        copy('8b42fc',60);copy('8b42f8',96)   # initial out1/out2 bits
        c.emit('d97b64')                    # FNSTCW word at data9
    else:
        copy('8b42fc',32);copy('8b42f8',36)
        copy('8b461c',40)
        c.emit('d97b2c')                    # current FCW at data3
    copy('8b4204',104)                     # enclosing helper's native return PC
    c.emit('8b02');copy('8b480489c8',108)    # scan native return PC
    copy('8b02',112)                       # scan EBP token only
    c.emit('dfe00fb7c0894378')              # non-waiting FNSTSW, data14
    c.emit('0f01f90faee889430889530c894b58')
    for source in (4,8,12,16,20,28):
        c.emit('8b43');c.data.append(source);c.emit('8943');c.data.append(source+64)
    c.emit('8d470189038d4702894340');c.branch('e9','restore')
    c.label('mismatch');c.emit('f0ff4524');c.branch('e9','restore')
    c.label('full');c.emit('c7450c00000000')
    c.label('restore');c.emit('619d')
    if kind==1:c.branch('e9',module+0x3210E0)
    else:
        c.emit('84c0');c.branch('0f84',module+0x321E02)
        c.emit('d945fc');c.branch('e9',module+0x321E34)
    data=c.finish(allocation)
    if len(data)>0x200:raise ValueError(f'stub {kind} too large: {len(data)}')
    return data


def build(allocation, module):
    if not 0x10000 <= allocation <= 0xFFFFFFFF - SIZE or not 0x10000 <= module <= 0xFFFFFFFF - 0x327388:
        raise ValueError('invalid x86 address')
    out = bytearray(SIZE); out[:8] = b'BF2HSP01'
    struct.pack_into('<5I', out, 8, 1, 0, 0, CAPACITY, EVENT_SIZE)
    struct.pack_into('<I', out, 32, VARIANT)
    for kind in SITES:
        offset = 0x100 + (kind - 1) * 0x200
        data = logger(offset, kind, allocation, module)
        out[offset:offset + len(data)] = data
    return bytes(out)
