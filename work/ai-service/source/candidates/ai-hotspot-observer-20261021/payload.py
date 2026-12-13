"""PIC x86 entry/return logger. Only writes its own bounded append buffer."""
import struct

MAGIC = b'BF2HSP01'
ENTRY_RVA = 0xD9370
EXIT_RVAS = (0xD9404, 0xD94AA, 0xD94C7, 0xD9543, 0xD95E3, 0xD9617, 0xD962E)
EXIT_RVA = EXIT_RVAS[0]
ENTRY_ORIGINAL = bytes.fromhex('558bec81ec10010000')
EXIT_ORIGINAL = bytes.fromhex('5b8be55dc20c00')
EXIT_RVA_ARGUMENT = ','.join(str(rva) for rva in EXIT_RVAS)
EXIT_HEX_ARGUMENT = ','.join(EXIT_ORIGINAL.hex() for _ in EXIT_RVAS)
ENTRY_STUB, EXIT_STUB = 0x100, 0x300
EVENTS, EVENT_SIZE, CAPACITY = 0x10000, 64, 4096
SIZE = EVENTS+EVENT_SIZE*CAPACITY


class Code:
    def __init__(self, offset):
        self.offset, self.data, self.labels, self.fixups = offset, bytearray(), {}, []
    def emit(self, hexbytes): self.data.extend(bytes.fromhex(hexbytes))
    def u32(self, value): self.data.extend(struct.pack('<I', value & 0xFFFFFFFF))
    def label(self, name): self.labels[name] = self.offset+len(self.data)
    def branch(self, opcode, target):
        self.emit(opcode)
        self.fixups.append((len(self.data), target))
        self.u32(0)
    def finish(self, allocation):
        for position, target in self.fixups:
            absolute = allocation+self.labels[target] if isinstance(target, str) else target
            delta = absolute-(allocation+self.offset+position+4)
            struct.pack_into('<I', self.data, position, delta & 0xFFFFFFFF)
        return self.data


def logger(offset, kind, hook_rva, allocation, module):
    c = Code(offset)
    if kind == 2:
        c.data.extend(EXIT_ORIGINAL[:4])   # original epilogue; ESP now points at caller
    c.emit('9c60')                          # pushfd; pushad
    c.emit('89e6')                          # ESI = saved context
    c.emit('e8000000005d')                  # call next; pop ebp
    return_offset = offset+(4 if kind == 2 else 0)+9
    c.emit('81ed'); c.u32(return_offset)   # EBP = allocation base, no relocations
    c.emit('837d0c01')                      # enabled == 1
    c.branch('0f85', 'restore')
    c.emit('b801000000f00fc14510')          # EAX = atomic reserve(counter,1)
    c.emit('3d'); c.u32(CAPACITY)
    c.branch('0f83', 'full')
    c.emit('89c7c1e0068d9c05'); c.u32(EVENTS)  # EDI=index, EBX=record
    c.emit('c74304'); c.u32(kind)
    c.emit('0f3189430889530c')              # raw RDTSC, GP restored below
    c.emit('64a124000000894310')            # x86 TEB ClientId thread id
    c.emit('8b560c83c204895314')            # original entry/return ESP
    c.emit('8b02894318')                    # caller return address
    c.emit('8b461889431c')                  # saved ECX, opaque this candidate
    for displacement, destination in ((4,32),(8,36),(12,40)):
        c.emit('8b42'); c.data.append(displacement)
        c.emit('8943'); c.data.append(destination)
    for saved, destination in ((28,44),(20,48),(32,52)):
        c.emit('8b46'); c.data.append(saved)
        c.emit('8943'); c.data.append(destination)
    c.emit('c74338'); c.u32(hook_rva)
    c.emit('c7433c00000000')
    c.emit('8d47018903')                    # commit=index+1, last aligned store
    c.branch('e9', 'restore')
    c.label('full')
    c.emit('c7450c00000000')                # stop appending at fixed capacity
    c.label('restore')
    c.emit('619d')                          # popad; popfd
    if kind == 1:
        c.data.extend(ENTRY_ORIGINAL)
        c.branch('e9', module+ENTRY_RVA+len(ENTRY_ORIGINAL))
    else:
        c.emit('c20c00')                    # original RET 12, padding not executed
    result = c.finish(allocation)
    if len(result) > 0x200:
        raise ValueError('logger exceeds reserved code window')
    return result


def build(allocation, module):
    if not 0x10000 <= allocation <= 0xFFFFFFFF-SIZE or not 0x10000 <= module <= 0xFFFFFFFF-max(EXIT_RVAS)-7:
        raise ValueError('payload outside x86 address space')
    output = bytearray(SIZE)
    output[:8] = MAGIC
    struct.pack_into('<5I', output, 8, 1, 0, 0, CAPACITY, EVENT_SIZE)
    sites = [(ENTRY_STUB,1,ENTRY_RVA)]+[(EXIT_STUB+i*0x200,2,rva) for i,rva in enumerate(EXIT_RVAS)]
    for offset, kind, rva in sites:
        code = logger(offset,kind,rva,allocation,module)
        output[offset:offset+len(code)] = code
    return bytes(output)
