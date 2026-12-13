"""Observe per-node blend values without changing native arithmetic or output.

All three observation points preserve GP/flags and read x87/SSE state with
FXSAVE only. Each logical event reserves two adjacent 64-byte records.
"""
import struct
import runpy
from pathlib import Path

Code = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                         'ai-numeric-shadow-20261021' / 'payload.py'))['Code']
SITES = {
    1: {'name':'blend_item','rva':0x3F5048,'original':bytes.fromhex('837dc0000f8e97000000')},
    2: {'name':'blend_base','rva':0x3F51AF,'original':bytes.fromhex('8b55d88b4dd4')},
    3: {'name':'blend_final','rva':0x3F525C,'original':bytes.fromhex('8b45e8508d4dd4')},
}
ENTRY_RVA, ENTRY_ORIGINAL = SITES[1]['rva'], SITES[1]['original']
EXIT_RVA_ARGUMENT = ','.join(str(SITES[k]['rva']) for k in (2, 3))
EXIT_HEX_ARGUMENT = ','.join(SITES[k]['original'].hex() for k in (2, 3))
EVENTS, CAPACITY, EVENT_SIZE = 0x10000, 4096, 64
SIZE, VARIANT = EVENTS + CAPACITY * EVENT_SIZE, 15


def logger(offset, kind, allocation, module):
    c=Code(offset)
    c.emit('9c6089e6bd');c.u32(allocation)
    c.emit('837d0c01');c.branch('0f85','restore')
    # FXSAVE only reads FP/SSE state. Reserve+alignment cannot cross StackLimit.
    c.emit('8d8424e0fdffff643b0508000000');c.branch('0f82','no_fx')
    c.emit('81ec1002000083e4f00fae0424')
    c.emit('b802000000f00fc145103d');c.u32(CAPACITY-1);c.branch('0f83','full')
    c.emit('89c7c1e0068d9c05');c.u32(EVENTS)
    c.emit('c74304');c.u32(kind)
    c.emit('64a1240000008943108b46088943148b4618894318c7431c');c.u32(SITES[kind]['rva'])
    c.emit('8b5608')  # original blend EBP
    def put(index):
        c.emit('8943');c.data.append(32+index*4 if index<8 else 96+(index-8)*4)
    def copy(code,index):c.emit(code);put(index)
    quat=0x9c if kind==1 else 0x8c if kind==2 else 0xd4
    for i in range(4):copy('8b42'+f'{quat+i*4:02x}',i)
    if kind==2:
        c.emit('8b4e10')  # saved EBX, native node's current position pointer
        for i,disp in enumerate((0xf8,0xfc,0)):copy('8b41'+f'{disp:02x}',4+i)
    else:
        pos=0xc8 if kind==1 else 0xf4
        for i in range(3):copy('8b42'+f'{pos+i*4:02x}',4+i)
    copy('8b42'+('ec' if kind==1 else 'f0'),7)
    if kind==1:copy('8b42f0',8)
    else:c.emit('31c0');put(8)
    copy('8b42c0',9)
    copy('8b4600',10)
    copy('8b42bc',11)
    copy('0fb70424',12)
    copy('0fb6442404',13)
    copy('0fb7442402',14)
    copy('8b4204',15)
    c.emit('0f01f90faee889430889530c894b58')
    for source in (4,8,12,16,20,28):
        c.emit('8b43');c.data.append(source)
        c.emit('8943');c.data.append(source+64)
    c.emit('8d470189038d4702894340');c.branch('e9','restore')
    c.label('no_fx');c.emit('f0ff4524');c.branch('e9','restore')
    c.label('full');c.emit('c7450c00000000')
    c.label('restore');c.emit('89f4619d')
    if kind==1:
        c.emit('837dc000');c.branch('0f8e',module+0x3F50E9)
        c.branch('e9',module+0x3F5052)
    else:
        c.data.extend(SITES[kind]['original'])
        c.branch('e9',module+SITES[kind]['rva']+len(SITES[kind]['original']))
    return c.finish(allocation)


def build(allocation, module):
    if not 0x10000 <= allocation <= 0xFFFFFFFF - SIZE or not 0x10000 <= module <= 0xFFFFFFFF - 0x3F52A8:
        raise ValueError('invalid x86 address')
    out = bytearray(SIZE); out[:8] = b'BF2HSP01'
    struct.pack_into('<5I', out, 8, 1, 0, 0, CAPACITY, EVENT_SIZE)
    struct.pack_into('<I', out, 32, VARIANT)
    for kind in SITES:
        entry = 0x100 + (kind - 1) * 0x200
        body = 0x2000 + (kind - 1) * 0x1000
        out[entry:entry + 5] = b'\xe9' + struct.pack('<I', body - entry - 5)
        data = logger(body, kind, allocation, module)
        if len(data) > 0x1000:
            raise ValueError(f'logger {kind} exceeds its code region')
        out[body:body + len(data)] = data
    return bytes(out)
