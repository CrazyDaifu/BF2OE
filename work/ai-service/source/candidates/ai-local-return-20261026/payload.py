"""V022 local A* lifecycle: reset, advance, path expansion, release, caller status."""
import struct

DEBUG_ENABLED = True  # product lane overrides from actual loaded Config
MODE_OFFSET, MODE_MAGIC, RECEIPT_SIZE = 0x1800, 0x314D4941, 1024
import runpy
from pathlib import Path

_READSET = runpy.run_path(str(Path(__file__).with_name('readset_codegen.py')))
_LAYOUT = runpy.run_path(str(Path(__file__).with_name('layout.py')))
_COST = runpy.run_path(str(Path(__file__).with_name('cost_codegen.py')))
_HOLD = runpy.run_path(str(Path(__file__).with_name('hold_codegen.py')))
_RETURN = runpy.run_path(str(Path(__file__).with_name('return_codegen.py')))
_HOLD_LAYOUT = runpy.run_path(str(Path(__file__).with_name('hold_layout.py')))
_TIMING = runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-native-timing-20261028/timing_codegen.py'))
for _key in ('ACTUAL','FIELDS','FIRST_BAD','EXPECTED','OBSERVED','CAPTURED','SEH_ACTIVE','ADOPT_HELPER','FAULT_EPILOGUE','SAFE_READ','RANGE_HELPER','COST_FIELDS'):
    globals()[_key] = _LAYOUT[_key]

Code = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                         'ai-numeric-shadow-20261021/payload.py'))['Code']
_BaseCode=Code
class Code(_BaseCode):
    def label(self,name):
        if name in self.labels:raise ValueError('duplicate local pending label: '+name)
        super().label(name)
SITES = {
 1:dict(name='request_inputs',rva=0x47E95,original=bytes.fromhex('8b4f108b442414')),
 2:dict(name='request_ready',rva=0x47EB2,original=bytes.fromhex('c70601000000')),
 3:dict(name='advance_begin',rva=0x4B982,original=bytes.fromhex('83ec08dd1c24')),
 4:dict(name='advance_end',rva=0x4B98D,original=bytes.fromhex('8b078b4e20')),
 5:dict(name='path_expand_begin',rva=0x4820F,original=bytes.fromhex('518b4c2430')),
 6:dict(name='release_check',rva=0x47DF3,original=bytes.fromhex('8b501c3b542414')),
 7:dict(name='release_clear',rva=0x47E24,original=bytes.fromhex('c70600000000')),
 8:dict(name='navigation_cancel',rva=0xB2ED0,original=bytes.fromhex('515355568bf1')),
 9:dict(name='adoption_output',rva=0x4821D,original=bytes.fromhex('8b55348b4204')),
}
ENTRY_RVA, ENTRY_ORIGINAL = SITES[1]['rva'], SITES[1]['original']
EXIT_RVA_ARGUMENT = ','.join(str(SITES[k]['rva']) for k in range(2, 10))
EXIT_HEX_ARGUMENT = ','.join(SITES[k]['original'].hex() for k in range(2, 10))
EVENTS, CAPACITY, EVENT_SIZE = 0x10000, 32768, 64
SIZE, VARIANT = 0x490000, 26
TERMINAL_MAGIC, TERMINAL_VERSION = 0x3154474E, 1 # NGT1
TERMINAL_TAG, TERMINAL_PROTOCOL, TERMINAL_DATA = 0xC4, 0xC8, 0x4400
TERMINAL_HELPER = 0xC000
SLOTS, SLOT_COUNT, SLOT_STRIDE = 0x410000, 8, 0x10000
PATHS, PATH_CAPACITY, PATH_STRIDE, MAX_NODES = 0x210000, 128, 0x4000, 201
PAYLOAD_FIELDS = tuple('w'+str(i) for i in range(16))

# Register-number helpers deliberately emit only integer instructions. Every
# maintenance block runs inside the outer PUSHFD/PUSHAD and adds a local PUSHAD.
AX,CX,DX,BX,SP,BP,SI,DI = range(8)


def load(c,dst,base,disp=0):
    c.emit('8b'+f'{0x80|(dst<<3)|base:02x}')
    if base==SP:c.emit('24')
    c.u32(disp)


def store(c,base,disp,src):
    c.emit('89'+f'{0x80|(src<<3)|base:02x}')
    if base==SP:c.emit('24')
    c.u32(disp)


def imm(c,reg,value):c.emit(f'{0xB8+reg:02x}');c.u32(value)
def add(c,reg,value):c.emit('81'+f'{0xC0+reg:02x}');c.u32(value)
def cmpi(c,reg,value):c.emit('81'+f'{0xF8+reg:02x}');c.u32(value)
def cmp(c,left,right):c.emit('39'+f'{0xC0|(right<<3)|left:02x}')
def mov(c,dst,src):c.emit('89'+f'{0xC0|(src<<3)|dst:02x}')
def mset(c,base,disp,value):imm(c,AX,value);store(c,base,disp,AX)
def incmem(c,base,disp):c.emit('ff'+f'{0x80|base:02x}');c.u32(disp)

def lea(c,dst,base,disp):
    c.emit('8d'+f'{0x80|(dst<<3)|base:02x}');c.u32(disp)

def find_slot(c,allocation,prefix,resource,states,done):
    imm(c,DI,allocation+SLOTS)
    c.label(prefix+'_scan');load(c,AX,DI)
    for state in states:
        cmpi(c,AX,state);c.branch('0f84',prefix+'_candidate')
    c.branch('e9',prefix+'_next')
    c.label(prefix+'_candidate');load(c,AX,DI,8);cmp(c,AX,resource);c.branch('0f85',prefix+'_next')
    c.emit('64a124000000');c.emit('50');load(c,AX,DI,0xC);c.emit('3b042458');c.branch('0f84',prefix+'_found')
    c.label(prefix+'_next');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82',prefix+'_scan');c.branch('e9',done)
    c.label(prefix+'_found')


def sweep_stale(c,allocation,prefix):
    # A stale precheck is only a hint. Reserve with CAS, then recheck the entire
    # generation identity under state3 before retiring; recycle may have raced
    # the precheck. Publishing state2/5 is always our final slot access.
    c.emit('60');imm(c,DI,allocation+SLOTS)
    def check_generation(label,valid,stale):
        load(c,BX,DI,8);imm(c,DX,allocation+0xB000);imm(c,CX,64)
        c.label(label+'_scan');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84',label+'_found')
        add(c,DX,32);c.emit('49');c.branch('0f85',label+'_scan');c.branch('e9',stale)
        c.label(label+'_found')
        load(c,AX,DX,8);cmpi(c,AX,0);c.branch('0f84',stale)
        for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x18,0x18)):
            load(c,AX,DX,off);load(c,BX,DI,packet);cmp(c,AX,BX);c.branch('0f85',stale)
        c.branch('e9',valid)
    c.label(prefix+'_slot');load(c,AX,DI);cmpi(c,AX,2);c.branch('0f85',prefix+'_next')
    check_generation(prefix+'_pre',prefix+'_next',prefix+'_reserve')
    c.label(prefix+'_reserve');imm(c,AX,2);imm(c,CX,3);c.emit('f00fb10f');c.branch('0f85',prefix+'_next')
    check_generation(prefix+'_owned',prefix+'_restore_ready',prefix+'_retire')
    c.label(prefix+'_restore_ready');mset(c,DI,0,2);c.branch('e9',prefix+'_next')
    c.label(prefix+'_retire');mset(c,DI,0x9C,11);mset(c,DI,0,5)
    c.label(prefix+'_next');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82',prefix+'_slot')
    c.emit('61')


def config_membership(c,packet_pointer,count_field,keys_offset,region=False):
    # Native owner enters through its current manager pointer. Never dereference
    # a historical config node supplied by the host. GP state is locally saved.
    prefix='region_cfg' if region else 'alt_cfg'
    c.emit('60');load(c,BX,DI,packet_pointer);load(c,CX,DI,count_field)
    cmpi(c,CX,512);c.branch('0f87',prefix+'_bad')
    cmpi(c,BX,0);c.branch('0f85',prefix+'_nonnull')
    cmpi(c,CX,0);c.branch('0f85',prefix+'_bad');c.branch('e9',prefix+'_done')
    c.label(prefix+'_nonnull');cmpi(c,BX,0x10000);c.branch('0f82',prefix+'_bad')
    cmpi(c,BX,0xFFFFFFF4);c.branch('0f87',prefix+'_bad')
    c.emit('f7c303000000');c.branch('0f85',prefix+'_bad')
    load(c,AX,BX,8);cmp(c,AX,CX);c.branch('0f85',prefix+'_bad')
    load(c,BP,BX,4);cmpi(c,BP,0x10000);c.branch('0f82',prefix+'_bad')
    cmpi(c,BP,0xFFFFFFF0 if region else 0xFFFFFFEC);c.branch('0f87',prefix+'_bad')
    c.emit('f7c503000000');c.branch('0f85',prefix+'_bad')
    c.emit('80bd');c.u32(0xF if region else 0x11);c.emit('00');c.branch('0f84',prefix+'_bad')
    cmpi(c,CX,0);c.branch('0f85',prefix+'_keys')
    for off in (0,4,8):load(c,AX,BP,off);cmp(c,AX,BP);c.branch('0f85',prefix+'_bad')
    c.branch('e9',prefix+'_done')
    c.label(prefix+'_keys');store(c,DI,0xB0,CX);mset(c,DI,0xF4,0);lea(c,SI,DI,keys_offset)
    c.label(prefix+'_key');load(c,AX,SI)
    if region:cmpi(c,AX,0xFFFF);c.branch('0f87',prefix+'_bad')
    load(c,DX,DI,0xF4);cmpi(c,DX,0);c.branch('0f84',prefix+'_ordered')
    load(c,DX,DI,0xAC);cmp(c,AX,DX);c.branch('0f86',prefix+'_bad')
    c.label(prefix+'_ordered');store(c,DI,0xAC,AX);load(c,DX,BP,4);imm(c,CX,512)
    c.label(prefix+'_walk');cmp(c,DX,BP);c.branch('0f84',prefix+'_bad')
    cmpi(c,DX,0x10000);c.branch('0f82',prefix+'_bad')
    cmpi(c,DX,0xFFFFFFF0 if region else 0xFFFFFFEC);c.branch('0f87',prefix+'_bad')
    c.emit('f7c203000000');c.branch('0f85',prefix+'_bad')
    c.emit('80ba');c.u32(0xF if region else 0x11);c.emit('00');c.branch('0f85',prefix+'_bad')
    if region:c.emit('0fb782');c.u32(0xC)
    else:load(c,AX,DX,0xC)
    c.emit('3b06');c.branch('0f84',prefix+'_found');c.branch('0f87',prefix+'_left')
    load(c,DX,DX,8);c.branch('e9',prefix+'_descend')
    c.label(prefix+'_left');load(c,DX,DX)
    c.label(prefix+'_descend');c.emit('49');c.branch('0f85',prefix+'_walk');c.branch('e9',prefix+'_bad')
    c.label(prefix+'_found');add(c,SI,4);incmem(c,DI,0xF4)
    load(c,AX,DI,0xB0);c.emit('48');store(c,DI,0xB0,AX);c.branch('0f85',prefix+'_key')
    c.branch('e9',prefix+'_done')
    c.label(prefix+'_bad');c.emit('61');c.branch('e9','adopt_bad4')
    c.label(prefix+'_done');c.emit('61')


def ready_generation(c,allocation,module=0):
    c.emit('60');load(c,BX,SI,4);imm(c,DI,allocation+0xB000);imm(c,CX,64)
    c.label('gen_scan');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84','gen_found')
    cmpi(c,AX,0);c.branch('0f85','gen_next')
    # Atomically claim an empty slot; another thread cannot lose a resource.
    c.emit('31c0f00fb11f');c.branch('0f84','gen_found')
    c.label('gen_next');add(c,DI,32);c.emit('49');c.branch('0f85','gen_scan');c.branch('e9','gen_done')
    c.label('gen_found');mset(c,DI,8,0)
    c.emit('64a124000000');store(c,DI,4,AX)
    load(c,AX,BX,0x1c);store(c,DI,0xC,AX)
    load(c,AX,SI);store(c,DI,0x10,AX)
    load(c,DX,BX,0x20);store(c,DI,0x18,DX)
    load(c,AX,DX,4);store(c,DI,0x14,AX)
    # GEN+1C: 0=ineligible, 1=eligible, 2=native-returned tombstone.
    # Reset together with generation identity at every ready registration.
    mset(c,DI,0x1C,0)
    load(c,DX,SI,0xC);add(c,DX,4)
    mov(c,AX,DX);add(c,AX,0x64);c.branch('0f82','gen_caller_done')
    c.emit('643b0504000000');c.branch('0f87','gen_caller_done')
    for offset,rva in ((8,0x481F3),(0x28,0x46D26),(0x60,0xB43C8)):
        load(c,AX,DX,offset);cmpi(c,AX,module+rva);c.branch('0f85','gen_caller_done')
    mset(c,DI,0x1C,1)
    c.label('gen_caller_done')
    load(c,AX,SP);c.emit('40');store(c,DI,8,AX)  # outer ticket EDI +1, committed last
    c.label('gen_done');c.emit('61')


def release_maintenance(c,allocation,module=0):
    c.emit('60');load(c,BX,SI,0x1c)
    load(c,DX,SI,0xC);add(c,DX,4);load(c,CX,DX,0x14)
    load(c,AX,BX,0x1c);cmp(c,AX,CX);c.branch('0f85','release_done')
    find_slot(c,allocation,'release_slot',BX,(2,3),'release_invalidate')
    imm(c,SI,0);load(c,AX,DI);cmpi(c,AX,2);c.branch('0f85','release_adopted')
    imm(c,AX,2);imm(c,DX,3);c.emit('f00fb117');c.branch('0f85','release_invalidate')
    imm(c,SI,1);c.branch('e9','release_bound')
    c.label('release_adopted');load(c,AX,DI,0xCC);cmpi(c,AX,1);c.branch('0f85','release_invalidate')
    c.label('release_bound')
    load(c,AX,DI,0x14);cmp(c,AX,CX);c.branch('0f85','release_identity_fail')
    load(c,DX,BX,0x20);load(c,AX,DI,0x18);cmp(c,AX,DX);c.branch('0f85','release_identity_fail')
    cmpi(c,SI,1);c.branch('0f84','release_unused')
    load(c,AX,DI,TERMINAL_TAG);cmpi(c,AX,TERMINAL_MAGIC);c.branch('0f84','release_terminal')
    load(c,AX,BX,0x44);load(c,CX,DI,0x48);cmp(c,AX,CX);c.branch('0f85','release_identity_fail')
    mset(c,BX,0x44,0);store(c,DI,0xD0,AX)
    load(c,AX,DX,0x20);store(c,DX,0x24,AX);store(c,DI,0xD4,AX);store(c,DI,0xD8,AX)
    load(c,AX,BX,0x1c);store(c,DI,0x98,AX);incmem(c,DI,0xDC)
    mset(c,DI,0,4);c.branch('e9','release_invalidate')
    c.label('release_terminal')
    imm(c,DX,allocation+0xB000);imm(c,CX,64)
    c.label('release_terminal_scan');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84','release_terminal_gen')
    add(c,DX,32);c.emit('49');c.branch('0f85','release_terminal_scan');c.branch('e9','release_done')
    c.label('release_terminal_gen')
    for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x18,0x18)):
        load(c,AX,DX,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','release_done')
    load(c,AX,DX,0x1C);cmpi(c,AX,1);c.branch('0f85','release_done')
    load(c,AX,BX);store(c,DI,TERMINAL_DATA+0x14,AX)
    load(c,AX,BX,0x44);load(c,CX,DI,TERMINAL_DATA+0x10);cmp(c,AX,CX);c.branch('0f85','release_identity_fail')
    store(c,DI,0xD0,AX)
    load(c,DX,BX,0x20);load(c,AX,DX,0x20);store(c,DI,0xD4,AX)
    load(c,AX,DX,0x24);store(c,DI,0xD8,AX)
    load(c,AX,BX,0x1C);store(c,DI,0x98,AX)
    load(c,DX,SP,0x04)
    # Saved outer SI (logger frame) is at PUSHAD+4; native return follows
    # 47DE0's three DWORD saves. Only B4150's matched failure is certified.
    load(c,DX,DX,0xC);add(c,DX,4);load(c,AX,DX,0xC)
    store(c,DI,TERMINAL_DATA+0x18,AX)
    cmpi(c,AX,module+0xB43FD);c.branch('0f85','release_terminal_retire')
    load(c,AX,DI,TERMINAL_DATA+0x14);cmpi(c,AX,3);c.branch('0f85','release_terminal_retire')
    incmem(c,DI,TERMINAL_DATA+0xC)
    c.label('release_terminal_retire');incmem(c,DI,0xDC);mset(c,DI,0,4);c.branch('e9','release_invalidate')
    c.label('release_unused');mset(c,DI,0x9C,10);mset(c,DI,0,5);c.branch('e9','release_invalidate')
    c.label('release_identity_fail');mset(c,DI,0x9C,9);cmpi(c,SI,1);c.branch('0f85','release_done')
    mset(c,DI,0,5);c.branch('e9','release_invalidate')
    c.label('release_invalidate');_HOLD['clear'](c,allocation,BX,'hold_release_clear');imm(c,DI,allocation+0xB000);imm(c,CX,64)
    c.label('release_gen_scan');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84','release_gen_found')
    add(c,DI,32);c.emit('49');c.branch('0f85','release_gen_scan');c.branch('e9','release_done')
    c.label('release_gen_found');mset(c,DI,8,0)
    c.label('release_done');c.emit('61')


def success_adopt(c,allocation):
    c.branch('e8',allocation+ADOPT_HELPER)


def owner_success_adopt(c,allocation):
    c.emit('60');load(c,BX,SI,0x18);imm(c,DI,allocation+SLOTS)
    c.label('adopt_slot_scan');load(c,AX,DI);cmpi(c,AX,2);c.branch('0f85','adopt_slot_next')
    load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f85','adopt_slot_next')
    c.emit('64a124000000');load(c,CX,DI,0xC);cmp(c,AX,CX);c.branch('0f85','adopt_slot_next')
    imm(c,AX,2);imm(c,CX,3);c.emit('f00fb10f');c.branch('0f84','adopt_slot_claimed')
    c.label('adopt_slot_next');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82','adopt_slot_scan');c.branch('e9','adopt_no_claim')
    c.label('adopt_slot_claimed')
    load(c,AX,DI,TERMINAL_TAG);cmpi(c,AX,_RETURN['TAG']);c.branch('0f84','adopt_bad2')
    # An unadopted packet never publishes a committed witness.
    mset(c,DI,FIELDS['complete'],0);mset(c,DI,SEH_ACTIVE,0)
    mset(c,DI,COST_FIELDS['complete'],0);mset(c,DI,COST_FIELDS['seh_active'],0)
    incmem(c,DI,0xA0)
    load(c,AX,BP,0x4C);cmpi(c,AX,0);c.branch('0f85','adopt_bad8')
    load(c,AX,BP,0xC);cmpi(c,AX,1);c.branch('0f85','adopt_bad8')
    load(c,AX,BP,0x44);cmpi(c,AX,2);c.branch('0f85','adopt_bad8')
    load(c,AX,DI,4);cmpi(c,AX,0);c.branch('0f84','adopt_bad1')
    load(c,BX,SI,0x18);load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f85','adopt_bad1')
    c.emit('64a124000000');load(c,CX,DI,0xC);cmp(c,AX,CX);c.branch('0f85','adopt_bad1')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85','adopt_bad3')
    load(c,AX,BX,0x10);cmpi(c,AX,0);c.branch('0f84','pending_limit_ok')
    load(c,AX,BX,8);cmpi(c,AX,0);c.branch('0f85','adopt_bad3')
    load(c,AX,BX,0xC);cmpi(c,AX,0xFFFFFFFF);c.branch('0f85','adopt_bad3')
    c.label('pending_limit_ok')
    load(c,AX,BX,0x1c);load(c,CX,DI,0x14);cmp(c,AX,CX);c.branch('0f85','adopt_bad1')
    load(c,DX,BX,0x20);load(c,AX,DI,0x18);cmp(c,AX,DX);c.branch('0f85','adopt_bad1')
    for native,packet in ((0,0x1C),(0x38,0x20),(4,0x58),(0x34,0x3C),(0x2C,0x40),(0x30,0x44)):
        load(c,AX,DX,native);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','adopt_bad4')
    config_membership(c,0x40,0xA8,0x8000)
    config_membership(c,0x44,0xB4,0x8800,region=True)
    imm(c,DX,allocation+0xB000);imm(c,CX,64)
    c.label('adopt_gen_scan');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84','adopt_gen_found')
    add(c,DX,32);c.emit('49');c.branch('0f85','adopt_gen_scan');c.branch('e9','adopt_bad2')
    c.label('adopt_gen_found');store(c,DI,0xF0,DX)
    load(c,AX,DX,28);cmpi(c,AX,_RETURN['RETURNED']);c.branch('0f84','adopt_bad2')
    for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x10,0x54),(0x14,0x58),(0x18,0x18)):
        load(c,AX,DX,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','adopt_bad2')
    load(c,AX,DI,0x10);cmpi(c,AX,0);c.branch('0f84','adopt_bad2')
    # Counts and result range are checked independently of packet source.
    load(c,CX,DI,0x30);cmpi(c,CX,2);c.branch('0f82','adopt_bad7')
    cmpi(c,CX,201);c.branch('0f87','adopt_bad7')
    mov(c,AX,CX);c.emit('486bc02c');c.emit('01f8');add(c,AX,0x4400)
    load(c,DX,DI,0x48);cmp(c,AX,DX);c.branch('0f85','adopt_bad7')
    # Compact stream: (address, count, expected[count]), no padding.
    # AC=end, B0=remaining total words. Packet-owned scratch only.
    load(c,CX,DI,0x34);cmpi(c,CX,1);c.branch('0f82','adopt_bad5')
    cmpi(c,CX,4096);c.branch('0f87','adopt_bad5');store(c,DI,0xB0,CX)
    load(c,AX,DI,0x7C);cmpi(c,AX,12);c.branch('0f82','adopt_bad5')
    cmpi(c,AX,0x4000);c.branch('0f87','adopt_bad5')
    c.emit('a903000000');c.branch('0f85','adopt_bad5')
    _READSET['begin'](c,allocation)
    load(c,AX,DI,0x7C)
    lea(c,SI,DI,0x100);mov(c,DX,SI);c.emit('01c2');store(c,DI,0xAC,DX)
    c.label('adopt_block_loop');load(c,AX,DI,0xAC);cmp(c,SI,AX)
    c.branch('0f84','adopt_stream_done');c.branch('0f87','adopt_bad5')
    c.emit('29f0');cmpi(c,AX,12);c.branch('0f82','adopt_bad5')
    load(c,DX,SI);cmpi(c,DX,0x10000);c.branch('0f82','adopt_bad5')
    c.emit('f7c203000000');c.branch('0f85','adopt_bad5')
    load(c,CX,SI,4);cmpi(c,CX,1);c.branch('0f82','adopt_bad5')
    # Check bounded count before shifting/multiplying and before any live read.
    load(c,AX,DI,0xB0);cmp(c,CX,AX);c.branch('0f87','adopt_bad5')
    load(c,AX,DI,0xAC);c.emit('29f083e808c1e802')
    cmp(c,CX,AX);c.branch('0f87','adopt_bad5')
    mov(c,AX,CX);c.emit('c1e00283e80401d0');c.branch('0f82','adopt_bad5')
    c.branch('e8',allocation+RANGE_HELPER);cmpi(c,AX,1);c.branch('0f85','readset_bad_range')
    # Last address is representable/aligned; never increment it after last read.
    load(c,AX,DI,0xB0);c.emit('29c8');store(c,DI,0xB0,AX);add(c,SI,8)
    c.label('adopt_word_loop');c.branch('e8',allocation+SAFE_READ)
    load(c,BP,DI,CAPTURED)
    if DEBUG_ENABLED:
        c.emit('8984af');c.u32(ACTUAL) # optional same-load audit array; freshness compare below is mandatory
    incmem(c,DI,CAPTURED)
    c.emit('3b06');c.branch('0f85','readset_word_mismatch')
    add(c,SI,4);c.emit('49');c.branch('0f84','adopt_block_loop')
    add(c,DX,4);c.branch('e9','adopt_word_loop')
    c.label('adopt_stream_done');load(c,AX,DI,0xB0);cmpi(c,AX,0);c.branch('0f85','adopt_bad5')
    _READSET['end'](c,'readset_stream_end')
    # Preserve the original full-vector pointer/value gate, with guarded
    # actual owner reads and same-load evidence instead of host cost RPM.
    _COST['stage'](c,allocation,debug=DEBUG_ENABLED)
    # Parent/previous bounded within private allocation; no pointer injection.
    lea(c,SI,DI,0x4400);load(c,CX,DI,0x30);c.emit('31d2');mset(c,DI,0xF4,0)
    c.label('adopt_node_loop');load(c,AX,SI,8);cmp(c,AX,DX);c.branch('0f85','adopt_bad7')
    load(c,AX,SI,0xC);cmp(c,AX,DX);c.branch('0f85','adopt_bad7')
    load(c,AX,SI,0x10);load(c,DX,DI,0x24);cmp(c,AX,DX);c.branch('0f83','adopt_bad7')
    load(c,AX,SI,0x1C);load(c,DX,DI,0xF4);cmp(c,AX,DX);c.branch('0f85','adopt_bad7')
    for off in (0x14,0x18,0x20,0x24,0x28):
        load(c,AX,SI,off);c.emit('25');c.u32(0x7F800000);cmpi(c,AX,0x7F800000);c.branch('0f84','adopt_bad7')
    mov(c,DX,SI);add(c,SI,0x2C);incmem(c,DI,0xF4);c.emit('49');c.branch('0f85','adopt_node_loop')
    # Recheck cancellation/owner/generation after the bounded comparisons.
    load(c,DX,DI,0xF0);load(c,AX,DX,8);load(c,CX,DI,0x10);cmp(c,AX,CX);c.branch('0f85','adopt_bad2')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85','adopt_bad3')
    load(c,AX,BX,0x10);store(c,DI,0xFC,AX)
    load(c,AX,BX,0x1C);load(c,CX,DI,0x14);cmp(c,AX,CX);c.branch('0f85','adopt_bad1')
    _HOLD['final'](c,allocation,BX,'adopt_bad3','hold_success_final')
    # Complete means all original final-owner gates, not just a geometry copy.
    mset(c,DI,FIELDS['status'],1);mset(c,DI,FIELDS['complete'],1)
    mset(c,DI,COST_FIELDS['status'],1);mset(c,DI,COST_FIELDS['complete'],1)
    load(c,AX,DI,0x48);store(c,BX,0x44,AX);mset(c,BX,0,2)
    mset(c,DI,0xCC,1);incmem(c,DI,0xA4);imm(c,AX,1);c.branch('e9','adopt_finish')
    for reason in range(1,9):
        c.label('adopt_bad'+str(reason));_READSET['end'](c,'readset_reject_'+str(reason))
        mset(c,DI,FIELDS['complete'],0);mset(c,DI,0x9C,reason);mset(c,DI,0,5);c.branch('e9','adopt_no_claim')
    c.label('readset_word_mismatch')
    store(c,DI,FIRST_BAD,BP);store(c,DI,OBSERVED,AX);load(c,AX,SI);store(c,DI,EXPECTED,AX)
    mset(c,DI,FIELDS['status'],2);c.branch('e9','adopt_bad5')
    c.label('readset_bad_descriptor');mset(c,DI,FIELDS['status'],5);c.branch('e9','readset_bad16')
    c.label('readset_bad_range');mset(c,DI,FIELDS['status'],4)
    c.label('readset_bad16');_READSET['end'](c,'readset_reject_16')
    mset(c,DI,FIELDS['complete'],0);mset(c,DI,0x9C,16);mset(c,DI,0,5);c.branch('e9','adopt_no_claim')
    c.label('adopt_no_claim');c.emit('31c0')
    c.label('adopt_finish');store(c,SP,0x1C,AX);c.emit('61c3')


def terminal_adopt(c,allocation,module=0):
    """Current-state negative-goal policy, not native future-wait equivalence."""
    c.emit('60');load(c,BX,SI,0x18);imm(c,DI,allocation+SLOTS)
    c.label('t_scan');load(c,AX,DI);cmpi(c,AX,2);c.branch('0f85','t_next')
    load(c,AX,DI,TERMINAL_TAG);cmpi(c,AX,TERMINAL_MAGIC);c.branch('0f85','t_next')
    load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f85','t_next')
    c.emit('64a124000000');load(c,CX,DI,0xC);cmp(c,AX,CX);c.branch('0f85','t_next')
    imm(c,AX,2);imm(c,CX,3);c.emit('f00fb10f');c.branch('0f84','t_claim')
    c.label('t_next');add(c,DI,SLOT_STRIDE);cmpi(c,DI,allocation+SIZE);c.branch('0f82','t_scan');c.branch('e9','t_none')
    c.label('t_claim');incmem(c,DI,0xA0)
    for off,value in ((0x4C,0),(0xC,1),(0x44,2)):
        load(c,AX,BP,off);cmpi(c,AX,value);c.branch('0f85','t_bad8')
    load(c,AX,DI,TERMINAL_PROTOCOL);cmpi(c,AX,TERMINAL_VERSION);c.branch('0f85','t_bad13')
    for off in (0x30,0x48,0x40,0x44,0xA8,0xB4):
        load(c,AX,DI,off);cmpi(c,AX,0);c.branch('0f85','t_bad13')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85','t_bad3')
    load(c,AX,BX,0x10);cmpi(c,AX,0);c.branch('0f85','t_bad3')
    load(c,AX,BX,0x1C);load(c,CX,DI,0x14);cmp(c,AX,CX);c.branch('0f85','t_bad1')
    load(c,DX,BX,0x20);load(c,AX,DI,0x18);cmp(c,AX,DX);c.branch('0f85','t_bad1')
    for native,packet in ((0,0x1C),(4,0x58),(0x38,0x20),(0x34,0x3C),(0x2C,0x40),(0x30,0x44)):
        load(c,AX,DX,native);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','t_bad4')
    imm(c,SI,allocation+0xB000);imm(c,CX,64)
    c.label('t_gen_scan');load(c,AX,SI);cmp(c,AX,BX);c.branch('0f84','t_gen_found')
    add(c,SI,32);c.emit('49');c.branch('0f85','t_gen_scan');c.branch('e9','t_bad2')
    c.label('t_gen_found');store(c,DI,0xF0,SI)
    for off,packet in ((4,0xC),(8,0x10),(0xC,0x14),(0x10,0x54),(0x14,0x58),(0x18,0x18)):
        load(c,AX,SI,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','t_bad2')
    load(c,AX,DI,0x10);cmpi(c,AX,0);c.branch('0f84','t_bad2')
    load(c,AX,SI,0x1C);cmpi(c,AX,1);c.branch('0f85','t_bad14')
    load(c,SI,DI,0x1C);load(c,AX,SI,0x68);load(c,CX,DI,0x24);cmp(c,AX,CX);c.branch('0f85','t_bad4')
    load(c,AX,SI,0x80);load(c,CX,DI,0x28);cmp(c,AX,CX);c.branch('0f85','t_bad4')
    load(c,AX,DI,0x5C);load(c,CX,DI,0x60);cmp(c,AX,CX);c.branch('0f84','t_bad13')
    for pointer,poly,xyz in ((0x54,0x5C,0x64),(0x58,0x60,0x70)):
        load(c,SI,DI,pointer);cmpi(c,SI,0x10000);c.branch('0f82','t_bad13')
        load(c,AX,SI,0x10);load(c,CX,DI,poly);cmp(c,AX,CX);c.branch('0f85','t_bad1')
        load(c,CX,DI,0x24);cmp(c,AX,CX);c.branch('0f83','t_bad13')
        for i in range(3):
            load(c,AX,SI,0x20+i*4);load(c,CX,DI,xyz+i*4);cmp(c,AX,CX);c.branch('0f85','t_bad4')
    load(c,AX,DI,0x60);cmpi(c,AX,0x0CCCCCCC);c.branch('0f87','t_bad13')
    c.emit('6bc014');load(c,SI,DI,0x28);cmpi(c,SI,0x10000);c.branch('0f82','t_bad13')
    c.emit('01c6');c.branch('0f82','t_bad13')
    load(c,AX,DI,TERMINAL_DATA+0x1C);cmp(c,AX,SI);c.branch('0f85','t_bad13')
    c.emit('0fb64e01');load(c,AX,DI,TERMINAL_DATA);cmp(c,AX,CX);c.branch('0f85','t_bad12')
    load(c,SI,DI,0x20);load(c,DX,SI,4);load(c,AX,SI,8)
    load(c,BP,DI,0x4C);cmp(c,DX,BP);c.branch('0f85','t_bad12')
    load(c,BP,DI,0x50);cmp(c,AX,BP);c.branch('0f85','t_bad12')
    load(c,BP,SI,0xC);cmp(c,AX,BP);c.branch('0f87','t_bad13')
    c.emit('29d0');cmpi(c,AX,4);c.branch('0f82','t_bad13');cmpi(c,AX,256);c.branch('0f87','t_bad13')
    c.emit('a903000000');c.branch('0f85','t_bad13');c.emit('c1e802');cmp(c,CX,AX);c.branch('0f83','t_bad13')
    cmpi(c,DX,0x10000);c.branch('0f82','t_bad13');c.emit('f7c203000000');c.branch('0f85','t_bad13')
    c.emit('8b148a');load(c,AX,DI,TERMINAL_DATA+8);cmp(c,AX,DX);c.branch('0f85','t_bad12')
    cmpi(c,DX,0x10000);c.branch('0f82','t_bad13');cmpi(c,DX,0xFFFFFFFC);c.branch('0f87','t_bad13')
    load(c,AX,DX);load(c,CX,DI,TERMINAL_DATA+4);cmp(c,AX,CX);c.branch('0f85','t_bad12')
    c.emit('85c0');c.branch('0f89','t_bad12');c.emit('25ffffff7f');cmpi(c,AX,0);c.branch('0f84','t_bad12')
    c.emit('250000807f');cmpi(c,AX,0x7F800000);c.branch('0f84','t_bad12')
    load(c,SI,DI,0xF0);load(c,AX,SI,8);load(c,CX,DI,0x10);cmp(c,AX,CX);c.branch('0f85','t_bad2')
    load(c,AX,SI,0x1C);cmpi(c,AX,1);c.branch('0f85','t_bad14')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85','t_bad3')
    load(c,AX,BX,0x10);cmpi(c,AX,0);c.branch('0f85','t_bad3')
    load(c,DX,BX,0x20)
    for off in (0x2C,0x30):
        load(c,AX,DX,off);cmpi(c,AX,0);c.branch('0f85','t_bad4')
    _HOLD['final'](c,allocation,BX,'t_bad3','hold_terminal_final')
    load(c,AX,BX,0x44);store(c,DI,TERMINAL_DATA+0x10,AX)
    mset(c,DI,TERMINAL_DATA+0x20,module+0xB43FD)
    mset(c,BX,0,3);mset(c,DI,0xCC,1);incmem(c,DI,0xA4);imm(c,AX,1);c.branch('e9','t_done')
    for reason in (1,2,3,4,8,12,13,14):
        c.label('t_bad'+str(reason));mset(c,DI,0x9C,reason);mset(c,DI,0,5);imm(c,AX,2);c.branch('e9','t_done')
    c.label('t_none');c.emit('31c0')
    c.label('t_done');store(c,SP,0x1C,AX);c.emit('61c3')


def adopt(c,allocation):
    imm(c,AX,allocation+TERMINAL_HELPER);c.emit('ffd0')
    cmpi(c,AX,2);c.branch('0f84','terminal_handled_reject')
    cmpi(c,AX,1);c.branch('0f84','terminal_adopt_done')
    success_adopt(c,allocation);c.branch('e9','terminal_adopt_done')
    c.label('terminal_handled_reject');c.emit('31c0')
    c.label('terminal_adopt_done')


def proof_pre(c,allocation):
    c.emit('60');load(c,BX,SI,0x1C)
    find_slot(c,allocation,'pre_slot',BX,(3,),'proof_pre_done')
    load(c,AX,DI,0xCC);cmpi(c,AX,1);c.branch('0f85','proof_pre_done')
    load(c,DX,SI,0xC);add(c,DX,4);store(c,DI,0xB8,DX)
    load(c,BX,DX,0x2C);store(c,DI,0x84,BX)
    c.emit('64a124000000');store(c,DI,0xBC,AX)
    for off,dst in ((8,0xE0),(0xC,0xE4),(0x10,0xE8)):
        load(c,AX,BX,off);store(c,DI,dst,AX)
    mset(c,DI,0xC0,1)
    c.label('proof_pre_done');c.emit('61')


def proof_post(c,allocation):
    c.emit('60')
    load(c,BX,SI,8);load(c,BX,BX,0x34);load(c,BX,BX,4);load(c,AX,SI,4);c.emit('8b1c03')
    find_slot(c,allocation,'post_slot',BX,(3,),'proof_post_done')
    load(c,AX,DI,0xCC);cmpi(c,AX,1);c.branch('0f85','proof_post_done')
    load(c,AX,DI,0xC0);cmpi(c,AX,1);c.branch('0f85','proof_post_done')
    c.emit('64a124000000');load(c,DX,DI,0xBC);cmp(c,AX,DX);c.branch('0f85','proof_post_done')
    load(c,DX,SI,0xC);add(c,DX,4);load(c,AX,DI,0xB8);cmp(c,AX,DX);c.branch('0f85','proof_post_done')
    load(c,BX,SI,8);load(c,BX,BX,0x34);load(c,BX,BX,4);load(c,AX,SI,4);c.emit('8b1c03')
    load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f85','proof_post_done')
    load(c,AX,BX,0x44);load(c,CX,DI,0x48);cmp(c,AX,CX);c.branch('0f85','proof_post_done')
    load(c,BX,DX,0x2C);load(c,AX,DI,0x84);cmp(c,AX,BX);c.branch('0f85','proof_post_done')
    mset(c,DI,0xC0,0)
    load(c,AX,DI,0xE4);load(c,DX,DI,0xE0);cmp(c,AX,DX);c.branch('0f82','proof_bad')
    c.emit('29d031d2');imm(c,CX,20);c.emit('f7f1');cmpi(c,DX,0);c.branch('0f85','proof_bad')
    cmpi(c,AX,4096);c.branch('0f87','proof_bad');store(c,DI,0xF8,AX)
    load(c,AX,BX,0xC);load(c,SI,BX,8);cmp(c,AX,SI);c.branch('0f82','proof_bad')
    store(c,DI,0x94,AX);c.emit('29f031d2');imm(c,CX,20);c.emit('f7f1')
    cmpi(c,DX,0);c.branch('0f85','proof_bad');load(c,DX,DI,0xF8)
    cmp(c,AX,DX);c.branch('0f82','proof_bad');c.emit('29d0');load(c,CX,DI,0x30)
    cmp(c,AX,CX);c.branch('0f85','proof_bad');store(c,DI,0x88,AX)
    c.emit('6bd21401d6');store(c,DI,0x90,SI)
    load(c,AX,BX,0x18);store(c,DI,0x8C,AX)
    if DEBUG_ENABLED:
        c.emit('6bc905');mov(c,DX,DI);lea(c,DI,DI,0x6800);c.emit('fcf3a5');mov(c,DI,DX)
    incmem(c,DI,0x80);c.branch('e9','proof_post_done')
    c.label('proof_bad');mset(c,DI,0xEC,1)
    c.label('proof_post_done');c.emit('61')


def body(offset, kind, allocation, module):
    c = Code(offset)
    c.emit('9c6089e6bd'); c.u32(allocation)
    c.emit('c746fc00000000')
    if kind == 2:
        # Replay the stolen MOV exactly once before deciding raw1 admission.
        # All GP/flags are already saved; this integer instruction has no
        # intervening game callback. The normal tail must not replay it twice.
        load(c,BX,SI,4);mset(c,BX,0,1)
    if kind == 6: release_maintenance(c, allocation,module)
    if kind == 7:
        load(c,BX,SI,4);_HOLD['clear'](c,allocation,BX,'hold_actual_release_clear')
    if kind == 5: proof_pre(c, allocation)
    if kind == 9: proof_post(c, allocation)
    c.emit('837d0c01'); c.branch('0f85', 'restore')
    c.emit('8d8424e0fdffff643b0508000000'); c.branch('0f82', 'no_fx')
    if kind in (3,4):_TIMING['start'](c)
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
    if kind == 9:
        c.emit('8b56088b52348b52040356048b12')
        copy('89d0',0)
        for i,d in ((1,0),(2,0x10),(3,0x1c),(4,0x44)):
            copy('8b42'+f'{d:02x}',i)
        copy('8b4220',7);copy('8b42208b00',8)
        for i,d in ((9,0x84),(10,0x88),(11,0x8c),(13,4)):
            copy('31c0',i)  # Selected-slot proof lives in its persistent mailbox.
        copy('89c8',12)
    elif kind == 8:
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
    if kind == 2:
        ready_generation(c, allocation,module)
        _HOLD['ready'](c,allocation)
        sweep_stale(c, allocation, "ready_sweep")
    if kind == 5 and DEBUG_ENABLED:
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
    if kind in (3,4):_TIMING['timestamp'](c)
    else:c.emit('0f01f90faee889430889530c894b58')
    for source in (4,8,12,16,20,28):
        c.emit('8b43'); c.data.append(source); c.emit('8943'); c.data.append(source+64)
    if kind == 3:_TIMING['begin'](c)
    else:c.emit('8d470189038d4702894340')
    if kind == 3:
        sweep_stale(c, allocation, "advance_sweep")
        _HOLD['pending'](c,allocation,prefix='hold_pre_adopt',count_skip=False)
        cmpi(c,AX,1);c.branch('0f85','hold_pre_adopt_continue')
        load(c,AX,BP,_HOLD_LAYOUT['FAULT']);cmpi(c,AX,0);c.branch('0f84','hold_pre_adopt_continue')
        incmem(c,BP,_HOLD_LAYOUT['SKIP_COUNT']);imm(c,AX,1);c.branch('e9','hold_advance_selected')
        c.label('hold_pre_adopt_continue')
        imm(c,AX,allocation+_RETURN['HELPER']);c.emit('ffd0')
        cmpi(c,AX,1);c.branch('0f84','timing_finish')
        adopt(c, allocation)
        cmpi(c,AX,1);c.branch('0f85','hold_adopt_not_ready')
        _TIMING['mark_adopt'](c)
        load(c,BX,SI,0x18);_HOLD['clear'](c,allocation,BX,'hold_adopt_clear')
        imm(c,AX,1);c.branch('e9','hold_advance_selected')
        c.label('hold_adopt_not_ready');_HOLD['pending'](c,allocation)
        c.label('hold_advance_selected');c.emit('8946fc')
        c.label('timing_finish');_TIMING['finish'](c,allocation)
    c.branch('e9', 'restore')
    c.label('no_fx'); c.emit('f0ff4528')
    if kind == 3:
        _HOLD['pending'](c,allocation,prefix='local_pending_no_fx',no_fx=True);c.emit('8946fc')
    c.branch('e9', 'restore')
    c.label('restore')
    if kind == 3:
        c.emit('837efc01');c.branch('0f84','adopt_skip_return')
    c.emit('89f4619d')
    if kind != 2:c.data.extend(SITES[kind]['original'])
    c.branch('e9', module+SITES[kind]['rva']+len(SITES[kind]['original']))
    if kind == 3:
        c.label('adopt_skip_return');c.emit('89f4619d')
        c.data.extend(SITES[kind]['original'])
        c.emit('8d642408')
        c.branch('e9',module+0x4B98D)
    return c.finish(allocation)


def build(allocation, module):
    if not 0x10000 <= allocation <= 0xffffffff-SIZE or not 0x10000 <= module <= 0xffffffff-0xB4400:
        raise ValueError('invalid x86 address')
    out = bytearray(SIZE); out[:8] = b'BF2HSP01'
    struct.pack_into('<5I', out, 8, 1, 0, 0, CAPACITY, EVENT_SIZE)
    struct.pack_into('<I', out, 32, VARIANT)
    if type(DEBUG_ENABLED) is not bool: raise ValueError('payload mode must be boolean')
    struct.pack_into('<4I',out,MODE_OFFSET,MODE_MAGIC,1,int(DEBUG_ENABLED),RECEIPT_SIZE)
    struct.pack_into('<I', out, _HOLD_LAYOUT['PROTOCOL'],_HOLD_LAYOUT['MAGIC'])
    _TIMING['write'](out,allocation,Code,mode_offset=MODE_OFFSET,capacity=CAPACITY,events=EVENTS)
    for kind in SITES:
        entry, destination = 0x100+(kind-1)*0x200, 0x2000+(kind-1)*0x1000
        out[entry:entry+5] = b'\xe9'+struct.pack('<I', destination-entry-5)
        data = body(destination,kind,allocation,module)
        if len(data)>0x1000: raise ValueError('body exceeds cave')
        out[destination:destination+len(data)] = data
    c=Code(TERMINAL_HELPER);terminal_adopt(c,allocation,module);blob=c.finish(allocation)
    if len(blob)>ADOPT_HELPER-TERMINAL_HELPER:raise ValueError('terminal helper exceeds reserved cave')
    out[TERMINAL_HELPER:TERMINAL_HELPER+len(blob)]=blob
    c=Code(ADOPT_HELPER);owner_success_adopt(c,allocation);blob=c.finish(allocation)
    if len(blob)>_RETURN['HELPER']-ADOPT_HELPER:raise ValueError('readset owner helper exceeds reserved cave')
    out[ADOPT_HELPER:ADOPT_HELPER+len(blob)]=blob
    c=Code(_RETURN['HELPER']);_RETURN['emit'](c,allocation);blob=c.finish(allocation)
    if len(blob)>FAULT_EPILOGUE-_RETURN['HELPER']:raise ValueError('return helper exceeds reserved cave')
    out[_RETURN['HELPER']:_RETURN['HELPER']+len(blob)]=blob
    _READSET['write_helpers'](out,allocation)
    return bytes(out)
