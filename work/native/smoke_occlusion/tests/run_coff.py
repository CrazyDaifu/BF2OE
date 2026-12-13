"""Run the standalone MSVC x86 fixture object in Unicorn. No linker or game files."""
import struct
import sys
from pathlib import Path
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX

data = Path(sys.argv[1]).read_bytes()
machine, count, _, table, total, optional, _ = struct.unpack_from('<HHIIIHH',data)
assert machine == 0x14c and optional == 0
emu = Uc(UC_ARCH_X86,UC_MODE_32)
emu.mem_map(0x100000,0x2000000)
sentinel, memset = 0x100000, 0x100100
sections = {}
for i in range(1,count+1):
    size, raw, rel, _, n, _ = struct.unpack_from('<IIIIHH',data,20+40*(i-1)+16)
    base = 0x1300000+i*0x10000
    assert size < 65536 and base < 0x2000000
    if raw:
        emu.mem_write(base,data[raw:raw+size])
    sections[i] = (base,rel,0 if data.startswith(b'.debug',20+40*(i-1)) else n)
symbols = {}
i = 0
while i < total:
    pos = table+i*18
    name = data[pos:pos+8]
    if name[:4] == bytes(4):
        start = table+total*18+struct.unpack_from('<I',name,4)[0]
        name = data[start:data.index(b'\0',start)]
    name = name.rstrip(b'\0')
    value,sec,_,_,aux = struct.unpack_from('<IhHBB',data,pos+8)
    if sec > 0:
        symbols[i] = sections[sec][0]+value
        if name == b'_smoke_test':
            entry = symbols[i]
        if name == b'_smoke_calls':
            calls_entry = symbols[i]
    elif name == b'_memset':
        symbols[i] = memset
    i += 1+aux

def read(at):
    return int.from_bytes(emu.mem_read(at,4),'little')

for base,rel,n in sections.values():
    for j in range(n):
        offset,sym,kind = struct.unpack_from('<IIH',data,rel+j*10)
        assert kind in (6,20),kind
        addr = base+offset
        value = read(addr)+symbols[sym]-(addr+4 if kind==20 else 0)
        emu.mem_write(addr,struct.pack('<I',value&0xffffffff))

def zero_fill(cpu,pc,size,ctx):
    sp = cpu.reg_read(UC_X86_REG_ESP)
    dest,byte,length = read(sp+4),read(sp+8),read(sp+12)
    assert length < 65536
    cpu.mem_write(dest,bytes([byte&255])*length)
    cpu.reg_write(UC_X86_REG_EAX,dest)
    cpu.reg_write(UC_X86_REG_ESP,sp+4)
    cpu.reg_write(UC_X86_REG_EIP,read(sp))

emu.hook_add(UC_HOOK_CODE,zero_fill,begin=memset,end=memset)
emu.mem_write(0x2080000,struct.pack('<I',sentinel))
emu.reg_write(UC_X86_REG_ESP,0x2080000)
emu.emu_start(entry,sentinel,count=1000000)
assert emu.reg_read(UC_X86_REG_EIP)==sentinel
line=emu.reg_read(UC_X86_REG_EAX)
assert line==0, f'fixture.cpp failed at line {line}'
print('Smoke occlusion x86 COFF fixture passed')
