"""V022 local A* lifecycle: reset, advance, path expansion, release, caller status."""
import struct
import runpy
from pathlib import Path

Code = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                         'ai-numeric-shadow-20261021/payload.py'))['Code']
SITES = {
 1:dict(name='request_inputs',rva=0x47E95,original=bytes.fromhex('8b4f108b442414')),
 2:dict(name='request_ready',rva=0x47EB2,original=bytes.fromhex('c70601000000')),
 3:dict(name='advance_begin',rva=0x4B982,original=bytes.fromhex('83ec08dd1c24')),
 4:dict(name='advance_end',rva=0x4B98D,original=bytes.fromhex('8b078b4e20')),
 5:dict(name='path_expand_begin',rva=0x4820F,original=bytes.fromhex('518b4c2430')),
 6:dict(name='release_check',rva=0x47DF3,original=bytes.fromhex('8b501c3b542414')),
 7:dict(name='release_clear',rva=0x47E24,original=bytes.fromhex('c70600000000')),
 8:dict(name='navigation_cancel',rva=0xB2ED0,original=bytes.fromhex('515355568bf1')),
}
ENTRY_RVA, ENTRY_ORIGINAL = SITES[1]['rva'], SITES[1]['original']
EXIT_RVA_ARGUMENT = ','.join(str(SITES[k]['rva']) for k in range(2, 9))
EXIT_HEX_ARGUMENT = ','.join(SITES[k]['original'].hex() for k in range(2, 9))
EVENTS, CAPACITY, EVENT_SIZE = 0x10000, 32768, 64
SIZE, VARIANT = 0x410000, 21
PATHS, PATH_CAPACITY, PATH_STRIDE, MAX_NODES = 0x210000, 128, 0x4000, 201
PAYLOAD_FIELDS = tuple('w'+str(i) for i in range(16))


def body(offset, kind, allocation, module):
    c = Code(offset)
    c.emit('9c6089e6bd'); c.u32(allocation)
    c.emit('837d0c01'); c.branch('0f85', 'restore')
    c.emit('8d8424e0fdffff643b0508000000'); c.branch('0f82', 'no_fx')
    c.emit('81ec1002000083e4f00fae0424')
    c.emit('b802000000f00fc1451089c725'); c.u32(CAPACITY-1)
    c.emit('c1e0068d9c05'); c.u32(EVENTS)
    c.emit('c74304'); c.u32(kind)
    c.emit('64a1240000008943108b46088943148b4618894318c7431c'); c.u32(SITES[kind]['rva'])

    def put(index):
        c.emit('8943'); c.data.append(32 + index * 4 if index < 8 else 96 + (index - 8) * 4)

    def copy(code, index):
        c.emit(code); put(index)

    for index in range(16):
        c.emit('31c0'); put(index)
    # EDX becomes the native subject, ECX the original stack.
    c.emit('8b4e0c83c104')
    if kind == 8:
        c.emit('8b5618')
        copy('89d0',0)
        for i,d in ((1,0x4c),(2,0x88),(3,0x3c),(4,0x48),(5,0x38),(6,0x50)):
            copy('8b82'+struct.pack('<I',d).hex(),i)
        copy('8b01',10);copy('89c8',12)
    else:
        if kind in (1,2,7): c.emit('8b5604')
        elif kind == 3: c.emit('8b5618')
        elif kind in (5,6): c.emit('8b561c')
        else: c.emit('8b46048b40048b56008b52088b1490')
        copy('89d0',0)
        if kind == 1:
            copy('8b421c',1);copy('8b4220',2)
            c.emit('8b5220')  # manager
            copy('8b02',3)
            c.emit('8b4600')  # original EDI start node
            copy('8b4010',4)
            c.emit('8b4114')  # goal node argument, original SP+14
            copy('8b4010',5)
            for i,d in ((6,0x20),(7,0x24),(8,0x28)):
                copy('8b46008b40'+f'{d:02x}',i)
            for i,d in ((9,0x20),(10,0x24),(11,0x28)):
                copy('8b41148b40'+f'{d:02x}',i)
            for i,d in ((12,0x38),(13,0x2c),(14,0x30),(15,0x34)):
                copy('8b42'+f'{d:02x}',i)
        elif kind == 2:
            # Selected polygon rows and costs; does not copy a complete graph.
            c.emit('8b5220')  # manager
            copy('8b02',1)    # tree
            copy('8b4238',13) # cost table object
            c.emit('89d1') # ECX manager; original stack not needed in this event
            c.emit('8b12') # EDX tree
            copy('8b4268',2)
            copy('8b8280000000',3)
            copy('8b8290000000',4)
            c.emit('8b46008b4010');put(5) # start ID
            c.emit('8b51048b4210');put(6) # manager.goal.ID
            # Bounds for extra row reads; these branches only suppress observation.
            c.emit('3b4328');c.branch('0f83','bad_rows') # w2 at +40
            c.emit('8b43343b4328');c.branch('0f83','bad_rows') # w5 at +52
            c.emit('8b43348d04808b532c8d1482') # start row = polygons + ID*20
            copy('8b02',7);copy('8b4204',8)
            c.emit('8b43388d04808b532c8d1482') # goal row
            copy('8b02',9);copy('8b4204',10)
            # Only selected cost values, same byte-index/table contract as DA680.
            c.emit('8b437485c0');c.branch('0f84','bad_rows')
            c.emit('8b500485d2');c.branch('0f84','bad_rows') # vector begin
            c.emit('0fb6433d8b04828b00');put(11) # start material byte w7+1
            c.emit('0fb643658b04828b00');put(12) # goal material byte w9+1 (w9 at100)
            c.branch('e9','rows_done')
            c.label('bad_rows');c.emit('f0ff4524')
            c.label('rows_done')
        else:
            for i,d in ((1,0),(2,0x10),(3,0x1c),(4,0x44),(5,8),(6,0xc)):
                copy('8b42'+f'{d:02x}',i)
            copy('8b4220',7)
            copy('8b42208b00',8)
            if kind in (3,4):
                copy('8b46008b4008',9)
                copy('8b4604',10);copy('8b4600',11)
            elif kind == 5:
                copy('8b4604c1e802',9);copy('8b412c',10)
            elif kind in (6,7):
                copy('8b4600',9)
                copy('8b41'+('14' if kind==6 else '1c'),10)
                copy('8b41'+('0c' if kind==6 else '14'),11)
            copy('89c8',12);copy('8b461c',13)
    if kind == 5:
        # Resource.result remains owner-live here, before the original D9740
        # output traversal. Copy raw parent nodes into a separate bounded ring.
        # Integer-only; no calls, waits, allocations or changes to game state.
        c.emit('535756')  # preserve event EBX, sequence EDI, saved-register ESI
        c.emit('89f9b801000000f00fc1452c89c725');c.u32(PATH_CAPACITY-1)
        c.emit('c1e00e8d9c05');c.u32(PATHS)
        c.emit('c70300000000418b02')  # clear commit; INC ECX; temporary EAX
        c.emit('894b048953088b422089430c8b00894310')
        c.emit('8b724489731464a124000000894320')
        c.emit('c743240000000031c98d5340') # flags=0,count=0,dst=slot+64
        c.label('path_loop')
        c.emit('85f6');c.branch('0f84','path_done')
        c.emit('81f9');c.u32(MAX_NODES);c.branch('0f83','path_truncated')
        c.emit('8932')  # original node pointer
        for disp in range(0, 44, 4):
            c.emit('8b46'+f'{disp:02x}'+'8942'+f'{disp+4:02x}')
        c.emit('8b760883c23041');c.branch('e9','path_loop')
        c.label('path_truncated');c.emit('c7432402000000')
        c.label('path_done');c.emit('894b1889731c85c9');c.branch('0f85','path_commit')
        c.emit('c7432401000000')
        c.label('path_commit');c.emit('8d470189035e5f5b')
    if kind != 1:
        copy('0fb70424',14)
        c.emit('0fb7442402c1e0080fb654240409d0');put(15)
    c.emit('0f01f90faee889430889530c894b58')
    for source in (4,8,12,16,20,28):
        c.emit('8b43'); c.data.append(source); c.emit('8943'); c.data.append(source+64)
    c.emit('8d470189038d4702894340'); c.branch('e9', 'restore')
    c.label('no_fx'); c.emit('f0ff4528'); c.branch('e9', 'restore')
    c.label('restore'); c.emit('89f4619d')
    c.data.extend(SITES[kind]['original'])
    c.branch('e9', module+SITES[kind]['rva']+len(SITES[kind]['original']))
    return c.finish(allocation)


def build(allocation, module):
    if not 0x10000 <= allocation <= 0xffffffff-SIZE or not 0x10000 <= module <= 0xffffffff-0xB4400:
        raise ValueError('invalid x86 address')
    out = bytearray(SIZE); out[:8] = b'BF2HSP01'
    struct.pack_into('<5I', out, 8, 1, 0, 0, CAPACITY, EVENT_SIZE)
    struct.pack_into('<I', out, 32, VARIANT)
    for kind in SITES:
        entry, destination = 0x100+(kind-1)*0x200, 0x2000+(kind-1)*0x1000
        out[entry:entry+5] = b'\xe9'+struct.pack('<I', destination-entry-5)
        data = body(destination,kind,allocation,module)
        if len(data)>0x1000: raise ValueError('body exceeds cave')
        out[destination:destination+len(data)] = data
    return bytes(out)
