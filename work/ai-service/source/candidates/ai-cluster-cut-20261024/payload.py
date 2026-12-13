"""V022 cluster A*: owner-only adoption of an owned external result chain."""
from pathlib import Path
import runpy
import struct
_TIMING=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-native-timing-20261028/timing_codegen.py'))

DEBUG_ENABLED = True
MODE_OFFSET, MODE_MAGIC, RECEIPT_SIZE = 0x1800, 0x314D4941, 1024
import importlib.util

_spec=importlib.util.spec_from_file_location("cluster_cut_codegen",Path(__file__).with_name("cut_codegen.py"))
cut=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(cut)
_return_spec=importlib.util.spec_from_file_location('cluster_return_codegen',Path(__file__).with_name('return_codegen.py'))
native_return=importlib.util.module_from_spec(_return_spec);_return_spec.loader.exec_module(native_return)

_base=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023/payload.py'))
for _name in ('Code','load','store','imm','add','cmpi','cmp','mov','mset','incmem','lea'):
    globals()[_name]=_base[_name]
AX,CX,DX,BX,SP,BP,SI,DI=range(8)
SIZE,VARIANT=0xA70000,30
HOLD_ACTIVE,HOLD_COUNT,HOLD_MAPS,HOLD_MAX_MAPS=0x60,0x64,0x68,8
HOLD_READY_COUNT,HOLD_SKIP_COUNT,HOLD_FAULT=0xD0,0xD4,0xD8
EVENTS,CAPACITY,EVENT_SIZE=0x10000,32768,64
SLOTS,SLOT_COUNT,SLOT_STRIDE=0x410000,8,0xCC000
GEN,GEN_COUNT,GEN_STRIDE=0xB000,512,32
NODES,OUTPUT,MAX_NODES,MAX_CHECKS=0xC6F88,0xCA788,512,67894
CHECK_BYTES=814728
CHECK_FORMAT=3
ADOPT_HELPER=0xA000
RESULT_KIND,TERMINAL_STATUS,TERMINAL_OBSERVED_RAW=0xB0,0xB4,0xB8
TERMINAL_CONSUMED,RESULT_BEFORE,RELEASE_RETURN_PC=0xBC,0xC0,0xC4
CHECK_COUNT_MASK=0x3FFFFFFF
CHECK_LOW16=0x40000000
CHECK_BOOL_BYTE2=0x80000000
OVERLAYS,OVERLAY_COUNT,OVERLAY_STRIDE=0x210000,128,0x4000
OVERLAY_HEADER,OVERLAY_MAX=64,8192
OVERLAY_MAGIC=0x31564F43 # COV1
INPUT_REVISION,CHECK_FORMAT_OFFSET=0x88,0x8C
REJECT_STAGE,REJECT_ADDRESS,REJECT_EXPECTED,REJECT_ACTUAL=0x90,0x94,0x98,0x9C
OVERLAY_ADDRESS,REFRESH_REVISION,OVERLAY_POINTER,OVERLAY_SIZE=0xA0,0xA4,0xA8,0xAC
assert 0x100+CHECK_BYTES==NODES
assert NODES+MAX_NODES*28==OUTPUT
assert OUTPUT+MAX_NODES*4==0xCAF88
assert 0xCAF88+1024==0xCB388
assert 0xCB408+128<=SLOT_STRIDE
assert SLOTS+SLOT_COUNT*SLOT_STRIDE==SIZE
assert OVERLAYS+OVERLAY_COUNT*OVERLAY_STRIDE==SLOTS
SITES={
 1:dict(name='request_inputs',rva=0x48045,original=bytes.fromhex('668b4f148b442414')),
 2:dict(name='request_ready',rva=0x48064,original=bytes.fromhex('c70601000000')),
 3:dict(name='advance_begin',rva=0x4BA92,original=bytes.fromhex('83ec08dd1c24')),
 4:dict(name='advance_end',rva=0x4BA9D,original=bytes.fromhex('8b078b4e20')),
 5:dict(name='output_begin',rva=0x46628,original=bytes.fromhex('8b54240851')),
 6:dict(name='output_end',rva=0x46636,original=bytes.fromhex('b001c20800')),
 7:dict(name='release_check',rva=0x47FA3,original=bytes.fromhex('8b501c3b542414')),
 8:dict(name='release_clear',rva=0x47FD4,original=bytes.fromhex('c70600000000')),
}
ENTRY_RVA,ENTRY_ORIGINAL=SITES[1]['rva'],SITES[1]['original']
EXIT_RVA_ARGUMENT=','.join(str(s['rva']) for k,s in SITES.items() if k!=1)
EXIT_HEX_ARGUMENT=','.join(s['original'].hex() for k,s in SITES.items() if k!=1)

def scan(c,allocation,prefix,resource,states,done):
    imm(c,DI,allocation+SLOTS)
    c.label(prefix+'_next');load(c,AX,DI)
    for value in states:cmpi(c,AX,value);c.branch('0f84',prefix+'_state')
    c.branch('e9',prefix+'_step')
    c.label(prefix+'_state');load(c,AX,DI,8);cmp(c,AX,resource);c.branch('0f85',prefix+'_step')
    c.emit('64a124000000');load(c,CX,DI,0xC);cmp(c,AX,CX);c.branch('0f84',prefix+'_found')
    c.label(prefix+'_step');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82',prefix+'_next');c.branch('e9',done)
    c.label(prefix+'_found')

def generation(c,allocation,module):
    c.emit('60');load(c,BX,SI,4);imm(c,DI,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('gen_next');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84','gen_found')
    cmpi(c,AX,0);c.branch('0f85','gen_step');c.emit('31c0f00fb11f');c.branch('0f84','gen_found')
    c.label('gen_step');add(c,DI,32);c.emit('49');c.branch('0f85','gen_next');c.branch('e9','gen_done')
    c.label('gen_found');mset(c,DI,8,0);c.emit('64a124000000');store(c,DI,4,AX)
    load(c,AX,BX,0x1C);store(c,DI,0xC,AX);load(c,AX,SI);store(c,DI,0x10,AX)
    load(c,DX,BX,0x20);store(c,DI,0x18,DX);load(c,AX,DX,0x20);store(c,DI,0x14,AX)
    # The ticket is the outer logger's saved EDI, at PUSHAD top.
    load(c,AX,SP);c.emit('40');store(c,DI,8,AX)
    mset(c,DI,0x1C,0)
    load(c,AX,BP,HOLD_ACTIVE);cmpi(c,AX,1);c.branch('0f85','gen_hold_done')
    # At ready: 48020 saved EDI/ESI, its return and three args, then
    # 48230 saved EBP/EBX/EDI/ESI and its true B33E0 return address.
    load(c,DX,SI,0xC);add(c,DX,4)
    load(c,AX,DX,8);cmpi(c,AX,module+0x4834C);c.branch('0f85','gen_hold_done')
    load(c,AX,DX,0x28);cmpi(c,AX,module+0xB3457);c.branch('0f85','gen_hold_done')
    load(c,CX,BP,HOLD_COUNT);cmpi(c,CX,1);c.branch('0f82','gen_hold_done');cmpi(c,CX,HOLD_MAX_MAPS);c.branch('0f87','gen_hold_done')
    lea(c,DX,BP,HOLD_MAPS)
    c.label('gen_hold_map')
    load(c,AX,BX,0x20);load(c,AX,AX);load(c,SI,DX);cmp(c,AX,SI);c.branch('0f85','gen_hold_next')
    load(c,AX,BX,0x20);load(c,AX,AX,4);load(c,SI,DX,4);cmp(c,AX,SI);c.branch('0f85','gen_hold_next')
    load(c,AX,BX,0x20);load(c,AX,AX,0x48);load(c,SI,DX,8);cmp(c,AX,SI);c.branch('0f85','gen_hold_next')
    mset(c,DI,0x1C,1);c.branch('e9','gen_hold_done')
    c.label('gen_hold_next');add(c,DX,12);c.emit('49');c.branch('0f85','gen_hold_map')
    c.label('gen_hold_done');load(c,AX,DI,0x1C);cmpi(c,AX,1);c.branch('0f85','gen_overlay_done')
    capture_overlay(c,allocation,'ready_overlay',refresh=False)
    c.label('gen_overlay_done');load(c,AX,DI,0x1C);cmpi(c,AX,1);c.branch('0f85','gen_publish_hold')
    incmem(c,BP,HOLD_READY_COUNT)
    c.label('gen_publish_hold');load(c,DX,SP,0x10);store(c,DX,116,AX)
    c.label('gen_done');c.emit('61')


def capture_overlay(c,allocation,prefix,refresh):
    """Game owner copies only current enabled truth values; BX resource/DI GEN.

    The selected live graph is never exposed to a worker. Commit is invalidated
    before any header/data write and atomically published after all bytes.
    """
    c.emit('60');mov(c,BP,DI)
    load(c,AX,BP,8);c.emit('d1e8257f000000c1e00e');add(c,AX,allocation+OVERLAYS);mov(c,DI,AX)
    if not refresh:
        # Ticket indexing wraps every 128 ready requests. A slow earlier
        # request can still own this slot, even when later requests are ready.
        # Refuse only the new hold before overwriting any bytes; its original
        # native search remains enabled. The existing release clears GEN and
        # makes the slot reusable, without a second ownership/retirement table.
        load(c,DX,DI);cmpi(c,DX,0);c.branch('0f84',prefix+'_available')
        load(c,AX,BP,8);cmp(c,AX,DX);c.branch('0f84',prefix+'_available')
        load(c,SI,DI,8);imm(c,CX,allocation+GEN)
        c.label(prefix+'_owner_scan');load(c,AX,CX);cmp(c,AX,SI);c.branch('0f84',prefix+'_owner_found')
        add(c,CX,GEN_STRIDE);cmpi(c,CX,allocation+GEN+GEN_COUNT*GEN_STRIDE)
        c.branch('0f82',prefix+'_owner_scan');c.branch('e9',prefix+'_available')
        c.label(prefix+'_owner_found');load(c,AX,CX,8);cmp(c,AX,DX);c.branch('0f85',prefix+'_available')
        load(c,AX,CX,0x1C);cmpi(c,AX,1);c.branch('0f85',prefix+'_available')
        mset(c,BP,0x1C,0);c.branch('e9',prefix+'_done')
        c.label(prefix+'_available')
    if refresh:
        load(c,AX,DI,0x28);cmpi(c,AX,0xFFFFFFFF);c.branch('0f84',prefix+'_bad');c.emit('40')
    else:imm(c,AX,1)
    mov(c,DX,AX);mset(c,DI,0,0);store(c,DI,0x28,DX);mset(c,DI,4,OVERLAY_MAGIC)
    store(c,DI,8,BX);c.emit('64a124000000');store(c,DI,0xC,AX)
    load(c,AX,BX,0x1C);store(c,DI,0x10,AX)
    load(c,DX,BX,0x20);store(c,DI,0x14,DX)
    load(c,AX,DX,4);store(c,DI,0x18,AX)
    load(c,SI,AX,8);store(c,DI,0x1C,SI)
    load(c,CX,AX,0xC);store(c,DI,0x20,CX);store(c,DI,0x30,CX)
    cmpi(c,CX,1);c.branch('0f82',prefix+'_bad');cmpi(c,CX,OVERLAY_MAX);c.branch('0f87',prefix+'_bad')
    cmpi(c,SI,0x10000);c.branch('0f82',prefix+'_bad');c.emit('f7c603000000');c.branch('0f85',prefix+'_bad')
    mov(c,AX,CX);c.emit('c1e00401f0');c.branch('0f82',prefix+'_bad')
    load(c,AX,DX,0x48);store(c,DI,0x24,AX)
    load(c,AX,BP,8);store(c,DI,0x2C,AX)
    mset(c,DI,0x34,1);load(c,AX,DX);store(c,DI,0x38,AX);mset(c,DI,0x3C,0)
    lea(c,DX,DI,OVERLAY_HEADER)
    c.label(prefix+'_copy');c.emit('0fb6460e85c00f95c08802');add(c,SI,16);c.emit('4249');c.branch('0f85',prefix+'_copy')
    load(c,AX,BP,8);c.emit('8707');c.branch('e9',prefix+'_done')
    c.label(prefix+'_bad');mset(c,DI,0,0);imm(c,DX,allocation);mset(c,DX,HOLD_FAULT,2)
    c.label(prefix+'_done');c.emit('61')

def pending(c,allocation,prefix="pending"):
    """Retain raw1 only for the generation admitted at its proven caller."""
    c.emit('60');load(c,BX,SI,0x18)
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85',prefix+'_no')
    imm(c,DI,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label(prefix+'_scan');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84',prefix+'_found')
    add(c,DI,GEN_STRIDE);c.emit('49');c.branch('0f85',prefix+'_scan');c.branch('e9',prefix+'_no')
    c.label(prefix+'_found');load(c,AX,DI,0x1C);cmpi(c,AX,1);c.branch('0f85',prefix+'_no')
    load(c,AX,DI,8);cmpi(c,AX,0);c.branch('0f84',prefix+'_no')
    c.emit('64a124000000');load(c,DX,DI,4);cmp(c,AX,DX);c.branch('0f85',prefix+'_fault')
    load(c,AX,BX,0x1C);load(c,DX,DI,0xC);cmp(c,AX,DX);c.branch('0f85',prefix+'_fault')
    load(c,AX,BX,0x20);load(c,DX,DI,0x18);cmp(c,AX,DX);c.branch('0f85',prefix+'_fault')
    c.branch('e9',prefix+'_hold')
    c.label(prefix+'_fault');mset(c,BP,HOLD_FAULT,1)
    c.label(prefix+'_hold')
    incmem(c,BP,HOLD_SKIP_COUNT);c.emit('61');imm(c,AX,1);c.branch('e9',prefix+'_return')
    c.label(prefix+'_no');c.emit('61');imm(c,AX,0)
    c.label(prefix+'_return')

def release(c,allocation,module=0):
    c.emit('60');load(c,BX,SI,0x1C);load(c,DX,SI,0xC);add(c,DX,4)
    load(c,AX,BX,0x1C);load(c,CX,DX,0x14);cmp(c,AX,CX);c.branch('0f85','rel_done')
    scan(c,allocation,'rel',BX,(2,3),'rel_gen')
    load(c,DX,SI,0xC);add(c,DX,4);load(c,CX,DX,0x14)
    load(c,AX,DI,0x14);cmp(c,AX,CX);c.branch('0f85','rel_done')
    load(c,AX,BX,0x20);load(c,CX,DI,0x18);cmp(c,AX,CX);c.branch('0f85','rel_done')
    load(c,AX,DI);cmpi(c,AX,2);c.branch('0f84','rel_unused')
    # A successful external terminal result has no fake parent chain. Keep
    # the native result, OPEN/CLOSED and scratch ownership unchanged.
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,0);c.branch('0f85','rel_terminal')
    cmpi(c,AX,0);c.branch('0f85','rel_done')
    load(c,AX,BX,0x44);load(c,CX,DI,0x3C);cmp(c,AX,CX);c.branch('0f85','rel_done')
    mset(c,BX,0x44,0);mset(c,DI,0x80,0);load(c,DX,BX,0x20)
    load(c,AX,DX,0x3C);store(c,DX,0x40,AX);store(c,DI,0x84,AX)
    incmem(c,DI,0x50);mset(c,DI,0,4);c.branch('e9','rel_gen')
    c.label('rel_terminal')
    # Recheck the exact GEN before retiring a terminal slot. Matching only
    # the resource address/owner would admit a later request using both.
    imm(c,DX,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('rel_terminal_scan');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84','rel_terminal_gen')
    add(c,DX,GEN_STRIDE);c.emit('49');c.branch('0f85','rel_terminal_scan');c.branch('e9','rel_done')
    c.label('rel_terminal_gen')
    for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x18,0x18)):
        load(c,AX,DX,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','rel_done')
    load(c,AX,BX);store(c,DI,TERMINAL_OBSERVED_RAW,AX)
    load(c,AX,BX,0x44);store(c,DI,0x80,AX)
    load(c,DX,SI,0xC);add(c,DX,4);load(c,AX,DX,0xC);store(c,DI,RELEASE_RETURN_PC,AX)
    cmpi(c,AX,module+0xB3488);c.branch('0f85','rel_terminal_retire')
    load(c,AX,DI,TERMINAL_OBSERVED_RAW);cmpi(c,AX,3);c.branch('0f85','rel_terminal_retire')
    incmem(c,DI,TERMINAL_CONSUMED)
    c.label('rel_terminal_retire');incmem(c,DI,0x50);mset(c,DI,0,4);c.branch('e9','rel_gen')
    c.label('rel_unused');mset(c,DI,0x54,10);mset(c,DI,0,5)
    c.label('rel_gen');imm(c,DI,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('rel_gen_scan');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84','rel_gen_found')
    add(c,DI,32);c.emit('49');c.branch('0f85','rel_gen_scan');c.branch('e9','rel_done')
    c.label('rel_gen_found');mset(c,DI,8,0);mset(c,DI,0x1C,0)
    c.label('rel_done');c.emit('61')

def _field(c,base,offset,*,packet=None,value=None,stage=2,bad='adopt_bad'):
    mset(c,DI,REJECT_STAGE,stage);lea(c,SI,base,offset);store(c,DI,REJECT_ADDRESS,SI)
    load(c,AX,base,offset)
    if packet is not None:load(c,CX,DI,packet)
    else:imm(c,CX,value)
    store(c,DI,REJECT_EXPECTED,CX);store(c,DI,REJECT_ACTUAL,AX)
    cmp(c,AX,CX);c.branch('0f85',bad)


def adopt(c,allocation):
    c.emit('60');load(c,BX,SI,0x18)
    scan(c,allocation,'adopt',BX,(2,),'adopt_done')
    imm(c,AX,2);imm(c,CX,3);c.emit('f00fb10f');c.branch('0f85','adopt_done')
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,native_return.KIND);c.branch('0f84','adopt_return_identity')
    _field(c,BX,0,value=1);_field(c,BX,0x10,value=0)
    c.label('adopt_return_identity')
    _field(c,BX,0x1C,packet=0x14);_field(c,BX,0x20,packet=0x18)
    imm(c,DX,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('adopt_gen_scan');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84','adopt_gen')
    add(c,DX,32);c.emit('49');c.branch('0f85','adopt_gen_scan');c.branch('e9','adopt_bad')
    c.label('adopt_gen')
    for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x10,0x40),(0x14,0x44),(0x18,0x18)):
        _field(c,DX,off,packet=packet,stage=3)
    store(c,DI,0xCC,DX)
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,native_return.KIND);c.branch('0f85','adopt_external')
    c.branch('e8',allocation+native_return.HELPER);c.branch('e9','adopt_done')
    c.label('adopt_external')
    # A returned generation can never be reclaimed by a late external result.
    load(c,AX,DX,0x1C);cmpi(c,AX,1);c.branch('0f85','adopt_bad')
    load(c,DX,BX,0x20)
    for off,packet in ((0,0x20),(4,0x1C),(0x48,0x28)):_field(c,DX,off,packet=packet)
    load(c,DX,DI,0xCC)
    _field(c,DI,CHECK_FORMAT_OFFSET,value=CHECK_FORMAT,stage=5)
    load(c,AX,DI,0x10);cmpi(c,AX,0);c.branch('0f84','adopt_bad')
    load(c,AX,DX,8);c.emit('d1e8257f000000c1e00e');add(c,AX,allocation+OVERLAYS)
    mov(c,DX,AX);mset(c,DI,REJECT_STAGE,4);lea(c,SI,DI,OVERLAY_ADDRESS);store(c,DI,REJECT_ADDRESS,SI)
    load(c,AX,DI,OVERLAY_ADDRESS);store(c,DI,REJECT_EXPECTED,DX);store(c,DI,REJECT_ACTUAL,AX)
    cmp(c,AX,DX);c.branch('0f85','adopt_bad')
    for off,packet in ((0,0x10),(8,8),(0xC,0xC),(0x10,0x14),(0x14,0x18),
                       (0x18,0x1C),(0x1C,OVERLAY_POINTER),(0x20,OVERLAY_SIZE),
                       (0x24,0x28),(0x2C,0x10),(0x30,OVERLAY_SIZE),(0x38,0x20)):
        _field(c,DX,off,packet=packet,stage=4)
    _field(c,DX,4,value=OVERLAY_MAGIC,stage=4);_field(c,DX,0x34,value=1,stage=4)
    load(c,AX,DX,0x28);store(c,DI,REFRESH_REVISION,AX)
    _field(c,DX,0x28,packet=INPUT_REVISION,stage=4,bad='adopt_revision_bad')
    load(c,AX,DI,INPUT_REVISION);cmpi(c,AX,0);c.branch('0f84','adopt_bad')
    load(c,AX,DX,0x20);cmpi(c,AX,1);c.branch('0f82','adopt_bad');cmpi(c,AX,OVERLAY_MAX);c.branch('0f87','adopt_bad')
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,2);c.branch('0f87','adopt_bad')
    cmpi(c,AX,0);c.branch('0f85','adopt_terminal_shape')
    _field(c,DI,TERMINAL_STATUS,value=2,stage=13)
    load(c,CX,DI,0x2C);cmpi(c,CX,2);c.branch('0f82','adopt_bad');cmpi(c,CX,MAX_NODES);c.branch('0f87','adopt_bad')
    mov(c,AX,CX);c.emit('48');imm(c,DX,28);c.emit('0fafc2');lea(c,DX,DI,NODES);c.emit('01d0')
    load(c,CX,DI,0x3C);cmp(c,AX,CX);c.branch('0f85','adopt_bad')
    c.branch('e9','adopt_shape_done')
    c.label('adopt_terminal_shape')
    _field(c,DI,0x2C,value=0,stage=13);_field(c,DI,0x3C,value=0,stage=13)
    _field(c,DI,TERMINAL_STATUS,value=3,stage=13)
    load(c,AX,DI,0x30);load(c,CX,DI,0x34);cmp(c,AX,CX);c.branch('0f84','adopt_bad')
    load(c,DX,DI,0x40);c.emit('0fb78214000000');load(c,CX,DI,0x30);cmp(c,AX,CX);c.branch('0f85','adopt_bad')
    load(c,DX,DI,0x44);c.emit('0fb78214000000');load(c,CX,DI,0x34);cmp(c,AX,CX);c.branch('0f85','adopt_bad')
    c.label('adopt_shape_done')
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,2);c.branch('0f85','adopt_cut_done')
    c.branch('e8',allocation+cut.HELPER)
    cmpi(c,AX,0);c.branch('0f84','adopt_done')
    cmpi(c,AX,2);c.branch('0f85','adopt_cut_done')
    imm(c,AX,1);c.branch('e9','adopt_enabled_bad')
    c.label('adopt_cut_done');mset(c,DI,REJECT_STAGE,6)
    load(c,CX,DI,0x38);cmpi(c,CX,1);c.branch('0f82','adopt_format_bad');cmpi(c,CX,MAX_CHECKS);c.branch('0f87','adopt_format_bad');store(c,DI,0xE0,CX)
    load(c,AX,DI,0x58);cmpi(c,AX,12);c.branch('0f82','adopt_format_bad');cmpi(c,AX,CHECK_BYTES);c.branch('0f87','adopt_format_bad')
    c.emit('a903000000');c.branch('0f85','adopt_format_bad')
    lea(c,SI,DI,0x100);mov(c,DX,SI);c.emit('01c2');store(c,DI,0xDC,DX)
    c.label('adopt_block_loop');load(c,AX,DI,0xDC);cmp(c,SI,AX)
    c.branch('0f84','adopt_stream_done');c.branch('0f87','adopt_format_bad')
    c.emit('29f0');cmpi(c,AX,12);c.branch('0f82','adopt_format_bad')
    load(c,DX,SI);cmpi(c,DX,0x10000);c.branch('0f82','adopt_format_bad');c.emit('f7c203000000');c.branch('0f85','adopt_format_bad')
    load(c,CX,SI,4);mov(c,BP,CX);c.emit('81e5000000c081e1ffffff3f')
    cmpi(c,BP,0xC0000000);c.branch('0f84','adopt_format_bad')
    cmpi(c,CX,1);c.branch('0f82','adopt_format_bad')
    load(c,AX,DI,0xE0);cmp(c,CX,AX);c.branch('0f87','adopt_format_bad')
    load(c,AX,DI,0xDC);c.emit('29f083e808c1e802');cmp(c,CX,AX);c.branch('0f87','adopt_format_bad')
    mov(c,AX,CX);c.emit('c1e00283e80401d0');c.branch('0f82','adopt_format_bad')
    load(c,AX,DI,0xE0);c.emit('29c8');store(c,DI,0xE0,AX);add(c,SI,8)
    c.label('adopt_word_loop');load(c,AX,DX)
    cmpi(c,BP,CHECK_LOW16);c.branch('0f84','adopt_word_low16')
    cmpi(c,BP,CHECK_BOOL_BYTE2);c.branch('0f84','adopt_word_bool')
    c.branch('e9','adopt_word_compare')
    c.label('adopt_word_low16');c.emit('25ffff0000');c.branch('e9','adopt_word_compare')
    c.label('adopt_word_bool');c.emit('c1e81025ff00000085c00f95c00fb6c0')
    c.label('adopt_word_compare');c.emit('3b06');c.branch('0f85','adopt_word_bad')
    add(c,SI,4);c.emit('49');c.branch('0f84','adopt_block_loop');add(c,DX,4);c.branch('e9','adopt_word_loop')
    c.label('adopt_stream_done');load(c,AX,DI,0xE0);cmpi(c,AX,0);c.branch('0f85','adopt_format_bad')
    # Recheck the committed overlay after the potentially long typed stream.
    load(c,DX,DI,OVERLAY_ADDRESS);_field(c,DX,0,packet=0x10,stage=4)
    load(c,AX,DX,0x28);store(c,DI,REFRESH_REVISION,AX)
    _field(c,DX,0x28,packet=INPUT_REVISION,stage=4,bad='adopt_revision_bad')
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,0);c.branch('0f85','adopt_terminal')
    mset(c,DI,REJECT_STAGE,7);load(c,CX,DI,0x2C);lea(c,SI,DI,NODES);imm(c,DX,0)
    c.label('adopt_nodes');add(c,SI,8);load(c,AX,SI)
    store(c,DI,REJECT_ADDRESS,SI);store(c,DI,REJECT_EXPECTED,DX);store(c,DI,REJECT_ACTUAL,AX)
    cmp(c,AX,DX);c.branch('0f85','adopt_bad');add(c,SI,0xFFFFFFF8)
    mov(c,DX,SI);add(c,SI,28);c.emit('49');c.branch('0f85','adopt_nodes')
    load(c,AX,DI,0x3C);store(c,BX,0x44,AX);mset(c,BX,0,2);mset(c,DI,0x48,1)
    for offset in (REJECT_STAGE,REJECT_ADDRESS,REJECT_EXPECTED,REJECT_ACTUAL):mset(c,DI,offset,0)
    c.branch('e9','adopt_success')
    c.label('adopt_terminal')
    load(c,AX,DI,RESULT_KIND);cmpi(c,AX,2);c.branch('0f84','adopt_cut_commit')
    # A fresh read of the actual disabled goal is the sufficient condition;
    # worker status or an old copied overlay alone is never that condition.
    load(c,DX,BX,0x20);load(c,DX,DX,4)
    _field(c,DX,8,packet=OVERLAY_POINTER,stage=13)
    _field(c,DX,0xC,packet=OVERLAY_SIZE,stage=13)
    load(c,AX,DI,0x34);load(c,CX,DX,0xC);cmp(c,AX,CX);c.branch('0f83','adopt_bad')
    c.emit('c1e004');load(c,DX,DX,8);c.emit('01c2');add(c,DX,12)
    load(c,AX,DX);c.emit('c1e81025ff00000085c00f95c00fb6c0')
    store(c,DI,REJECT_ADDRESS,DX);store(c,DI,REJECT_ACTUAL,AX);mset(c,DI,REJECT_EXPECTED,0)
    load(c,AX,DI,REJECT_ACTUAL);cmpi(c,AX,0);c.branch('0f85','adopt_enabled_bad')
    c.branch('e9','adopt_terminal_commit')
    c.label('adopt_cut_commit')
    c.branch('e8',allocation+cut.FINAL_HELPER);cmpi(c,AX,1);c.branch('0f85','adopt_done')
    mset(c,DI,cut.FIELDS['status'],1);mset(c,DI,cut.FIELDS['complete'],1)
    c.label('adopt_terminal_commit')
    load(c,AX,BX,0x44);store(c,DI,RESULT_BEFORE,AX);store(c,DI,0x80,AX)
    mset(c,BX,0,3);mset(c,DI,0x48,1)
    for offset in (REJECT_STAGE,REJECT_ADDRESS,REJECT_EXPECTED,REJECT_ACTUAL):mset(c,DI,offset,0)
    c.label('adopt_success');c.emit('61');imm(c,AX,1);c.branch('e9','adopt_return')
    c.label('adopt_word_bad');store(c,DI,REJECT_ADDRESS,DX);store(c,DI,REJECT_ACTUAL,AX)
    load(c,AX,SI);store(c,DI,REJECT_EXPECTED,AX)
    cmpi(c,BP,CHECK_BOOL_BYTE2);c.branch('0f84','adopt_enabled_bad')
    cmpi(c,BP,CHECK_LOW16);c.branch('0f84','adopt_low16_bad')
    mset(c,DI,REJECT_STAGE,10);c.branch('e9','adopt_bad')
    c.label('adopt_low16_bad');mset(c,DI,REJECT_STAGE,11);c.branch('e9','adopt_bad')
    c.label('adopt_enabled_bad');cmpi(c,AX,1);c.branch('0f87','adopt_format_bad')
    mset(c,DI,REJECT_STAGE,12);c.emit('57');load(c,DI,DI,0xCC)
    capture_overlay(c,allocation,'refresh_overlay',refresh=True);c.emit('5f')
    load(c,DX,DI,OVERLAY_ADDRESS);load(c,AX,DX,0x28);store(c,DI,REFRESH_REVISION,AX)
    mset(c,DI,0x54,20);mset(c,DI,0,5);c.branch('e9','adopt_done')
    c.label('adopt_revision_bad');mset(c,DI,0x54,21);mset(c,DI,0,5);c.branch('e9','adopt_done')
    c.label('adopt_format_bad');mset(c,DI,REJECT_STAGE,6);store(c,DI,REJECT_ADDRESS,SI)
    c.label('adopt_bad');mset(c,DI,0x54,1);mset(c,DI,0,5)
    c.label('adopt_done');c.emit('61');imm(c,AX,0)
    c.label('adopt_return')

def proof(c,allocation,post):
    c.emit('60')
    if not post:
        load(c,BX,SI,0x1C);scan(c,allocation,'proof',BX,(3,),'proof_done')
        load(c,AX,BX,0x44);load(c,CX,DI,0x3C);cmp(c,AX,CX);c.branch('0f85','proof_done')
        load(c,DX,SI,0xC);add(c,DX,4);store(c,DI,0x78,DX);load(c,BX,DX,8);store(c,DI,0x60,BX)
        for off,packet in ((0x14,0x64),(0x18,0x68),(0x1C,0x6C)):
            load(c,AX,BX,off);store(c,DI,packet,AX)
        mset(c,DI,0x7C,1)
    else:
        imm(c,DI,allocation+SLOTS);load(c,DX,SI,0xC);add(c,DX,4)
        c.label('post_scan');load(c,AX,DI);cmpi(c,AX,3);c.branch('0f85','post_step')
        load(c,AX,DI,0x7C);cmpi(c,AX,1);c.branch('0f85','post_step')
        load(c,AX,DI,0x78);cmp(c,AX,DX);c.branch('0f85','post_step')
        c.emit('64a124000000');load(c,CX,DI,0xC);cmp(c,AX,CX);c.branch('0f84','post_found')
        c.label('post_step');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82','post_scan');c.branch('e9','proof_done')
        c.label('post_found');mset(c,DI,0x7C,0);load(c,BX,DI,0x60)
        # DA550 may grow the output vector. Compare lengths, never old addresses.
        load(c,CX,DI,0x68);load(c,AX,DI,0x64);cmp(c,CX,AX);c.branch('0f82','proof_bad');c.emit('29c1')
        c.emit('f7c103000000');c.branch('0f85','proof_bad');cmpi(c,CX,16384);c.branch('0f87','proof_bad')
        store(c,DI,0xD0,CX)
        load(c,SI,BX,0x14);load(c,AX,BX,0x18);cmp(c,AX,SI);c.branch('0f82','proof_bad');c.emit('29f0')
        load(c,DX,DI,0x2C);c.emit('c1e20201ca');cmp(c,AX,DX);c.branch('0f85','proof_bad')
        load(c,AX,BX,0x1C);load(c,CX,BX,0x18);cmp(c,AX,CX);c.branch('0f82','proof_bad')
        load(c,AX,DI,0xD0);c.emit('01c6')
        load(c,CX,DI,0x2C);store(c,DI,0x70,CX)
        if DEBUG_ENABLED:
            mov(c,DX,DI);lea(c,DI,DI,OUTPUT);c.emit('fcf3a5');mov(c,DI,DX)
        incmem(c,DI,0x4C);c.branch('e9','proof_done')
        c.label('proof_bad');mset(c,DI,0x74,1)
    c.label('proof_done');c.emit('61')

def body(offset,kind,allocation,module):
    c=Code(offset);c.emit('9c6089e6bd');c.u32(allocation);c.emit('c746fc00000000')
    if kind==7:release(c,allocation,module)
    if kind in (5,6):proof(c,allocation,kind==6)
    c.emit('837d0c01');c.branch('0f85','restore')
    # FXSAVE alignment + nested generation/adopt/refresh PUSHAD/PUSH DI.
    # Reserve 0x300 below the outer PUSHFD/PUSHAD frame before entering it.
    c.emit('8d842400fdffff643b0508000000');c.branch('0f82','no_fx')
    if kind in (3,4):_TIMING['start'](c)
    c.emit('81ec1002000083e4f00fae0424')
    c.emit('b802000000f00fc1451089c725');c.u32(CAPACITY-1);c.emit('c1e0068d9c05');c.u32(EVENTS)
    c.emit('c74304');c.u32(kind);c.emit('64a1240000008943108b46088943148b4618894318c7431c');c.u32(SITES[kind]['rva'])
    def put(index):c.emit('8943');c.data.append(32+index*4 if index<8 else 96+(index-8)*4)
    def copy(code,index):c.emit(code);put(index)
    for i in range(16):copy('31c0',i)
    c.emit('8b4e0c83c104')
    if kind in (1,2,8):c.emit('8b5604')
    elif kind==3:c.emit('8b5618')
    elif kind in (5,7):c.emit('8b561c')
    elif kind==4:c.emit('8b46048b40048b56008b52088b1490')
    if kind!=6:copy('89d0',0)
    if kind==1:
        copy('8b421c',1);copy('8b4220',2);c.emit('8b5220');copy('8b4204',3)
        copy('8b46000fb74014',4);copy('8b41140fb74014',5)
        for i,off in enumerate(range(8,0x20,4),6):copy('8b42'+f'{off:02x}',i)
        copy('8b02',12);copy('8b4248',14)
    elif kind==2:
        c.emit('8b5220');copy('8b4204',1);copy('8b4248',10);copy('8b4600',11);copy('8b4220',12)
        c.emit('8b5204')
        for i,off in ((2,0xC),(3,8),(4,0x10),(5,0x14),(6,4),(7,0),(8,0x28),(9,0x2C)):copy('8b42'+f'{off:02x}',i)
        generation(c,allocation,module)
    elif kind!=6:
        for i,off in ((1,0),(2,0x10),(3,0x1C),(4,0x44),(5,8),(6,0xC),(7,0x20)):copy('8b42'+f'{off:02x}',i)
        copy('89c8',12)
        if kind in (7,8):copy('8b41'+('14' if kind==7 else '1C'),10)
    if kind!=1:
        copy('0fb70424',14);c.emit('0fb7442402c1e0080fb654240409d0');put(15)
    if kind in (3,4):_TIMING['timestamp'](c)
    else:c.emit('0f01f90faee889430889530c894b58')
    for off in (4,8,12,16,20,28):c.emit('8b43');c.data.append(off);c.emit('8943');c.data.append(off+64)
    if kind==3:_TIMING['begin'](c)
    else:c.emit('8d470189038d4702894340')
    if kind==3:
        c.branch('e8',allocation+ADOPT_HELPER);cmpi(c,AX,1);c.branch('0f85','timing_not_adopt')
        _TIMING['mark_adopt'](c);c.branch('e9','advance_selected');c.label('timing_not_adopt')
        pending(c,allocation)
        c.label('advance_selected');c.emit('8946fc')
        _TIMING['finish'](c,allocation)
    c.branch('e9','restore');c.label('no_fx');c.emit('f0ff4528')
    if kind==3:pending(c,allocation,'no_fx_pending');c.emit('8946fc')
    c.label('restore')
    if kind==3:c.emit('837efc01');c.branch('0f84','skip')
    c.emit('89f4619d');c.data.extend(SITES[kind]['original'])
    if kind!=6:c.branch('e9',module+SITES[kind]['rva']+len(SITES[kind]['original']))
    if kind==3:
        c.label('skip');c.emit('89f4619d');c.data.extend(SITES[kind]['original']);c.emit('8d642408');c.branch('e9',module+SITES[4]['rva'])
    return c.finish(allocation)

def build(allocation,module):
    if not 0x10000<=allocation<=0xFFFFFFFF-SIZE or not 0x10000<=module<=0xFFFFFFFF-0x18E000:raise ValueError('PE32 addresses')
    out=bytearray(SIZE);out[:8]=b'BF2HSP01'
    if type(DEBUG_ENABLED) is not bool: raise ValueError('payload mode must be boolean')
    struct.pack_into('<4I',out,MODE_OFFSET,MODE_MAGIC,1,int(DEBUG_ENABLED),RECEIPT_SIZE);struct.pack_into('<5I',out,8,1,0,0,CAPACITY,EVENT_SIZE);struct.pack_into('<I',out,32,VARIANT)
    _TIMING['write'](out,allocation,Code,mode_offset=MODE_OFFSET,capacity=CAPACITY,events=EVENTS)
    for kind in SITES:
        entry,dst=0x100+(kind-1)*0x200,0x2000+(kind-1)*0x1000
        out[entry:entry+5]=b'\xE9'+struct.pack('<I',dst-entry-5);b=body(dst,kind,allocation,module)
        if len(b)>4096:raise ValueError('hook cave overflow')
        out[dst:dst+len(b)]=b
    c=Code(ADOPT_HELPER);adopt(c,allocation);c.emit('c3');helper=c.finish(allocation)
    if len(helper)>4096:raise ValueError('adopt helper cave overflow')
    out[ADOPT_HELPER:ADOPT_HELPER+len(helper)]=helper
    cut.write(out,allocation)
    c=Code(native_return.HELPER);native_return.emit(globals(),c,allocation);helper=c.finish(allocation)
    if len(helper)>native_return.LIMIT-native_return.HELPER:raise ValueError('native return helper cave overflow')
    if any(out[native_return.HELPER:native_return.LIMIT]):raise ValueError('native return helper cave overlaps')
    out[native_return.HELPER:native_return.HELPER+len(helper)]=helper
    return bytes(out)
