"""Local integer-only admission/pending maintenance for owner-owned inputs."""
from pathlib import Path
import runpy
_base=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-owner-cost-readset-20261024/payload.py'))
for _n in ('load','store','imm','add','cmpi','cmp','mov','mset','incmem','lea'):globals()[_n]=_base[_n]
globals().update({k:v for k,v in runpy.run_path(str(Path(__file__).with_name('hold_layout.py'))).items() if not k.startswith('_')})
AX,CX,DX,BX,SP,BP,SI,DI=range(8)

def fault(c,allocation,reason,prefix):
    imm(c,DX,allocation);load(c,AX,DX,FAULT);cmpi(c,AX,0);c.branch('0f85',prefix+'_recorded')
    store(c,DX,FAULT_RESOURCE,BX);mset(c,DX,FAULT_REASON,reason);mset(c,DX,FAULT,1)
    c.label(prefix+'_recorded')

def held_address(c,allocation,gen,out):
    mov(c,out,gen);add(c,out,-(allocation+GEN));c.emit('d1'+f'{0xE8|out:02x}');add(c,out,allocation+HELD)

def map_match(c,allocation,manager,good,bad,prefix):
    # Current manager/tree reads are the same objects and descriptor fields
    # already observed by the ready/advance owner, never host-supplied pointers.
    imm(c,DX,allocation);load(c,CX,DX,COUNT);cmpi(c,CX,1);c.branch('0f82',bad);cmpi(c,CX,MAX_MAPS);c.branch('0f87',bad)
    lea(c,DX,DX,MAPS)
    c.label(prefix+'_map')
    load(c,AX,manager,0);load(c,BP,DX,0);cmp(c,AX,BP);c.branch('0f85',prefix+'_next')
    load(c,AX,manager,0x38);load(c,BP,DX,4);cmp(c,AX,BP);c.branch('0f85',prefix+'_next')
    load(c,BP,manager,0)
    for off,expected in ((0x68,8),(0x80,12),(0x90,16)):
        load(c,AX,BP,off);load(c,SI,DX,expected);cmp(c,AX,SI);c.branch('0f85',prefix+'_next')
    c.branch('e9',good)
    c.label(prefix+'_next');add(c,DX,MAP_STRIDE);c.emit('49');c.branch('0f85',prefix+'_map');c.branch('e9',bad)

def ready(c,allocation):
    # Called after the original ready MOV has set raw1. GEN registration is
    # complete and the surrounding ready event is not committed yet.
    c.emit('60');load(c,BX,SI,4);imm(c,DI,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('hold_ready_gen');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84','hold_ready_found')
    add(c,DI,GEN_STRIDE);c.emit('49');c.branch('0f85','hold_ready_gen');c.branch('e9','hold_ready_done')
    c.label('hold_ready_found');held_address(c,allocation,DI,DX);mset(c,DX,0,0)
    imm(c,DX,allocation)
    for off,value in ((PROTOCOL,MAGIC),(ACTIVE,1),(0x4C,0),(0xC,1),(0x44,2)):
        load(c,AX,DX,off);cmpi(c,AX,value);c.branch('0f85','hold_ready_done')
    load(c,AX,DI,0x1C);cmpi(c,AX,1);c.branch('0f85','hold_ready_done')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85','hold_ready_done')
    load(c,AX,BX,0x10);cmpi(c,AX,0);c.branch('0f85','hold_ready_done')
    load(c,AX,BX,8);cmpi(c,AX,0);c.branch('0f85','hold_ready_done')
    load(c,AX,BX,12);cmpi(c,AX,0xFFFFFFFF);c.branch('0f85','hold_ready_done')
    load(c,AX,DI,8);cmpi(c,AX,0);c.branch('0f84','hold_ready_done')
    load(c,AX,BX,0x1C);load(c,DX,DI,0xC);cmp(c,AX,DX);c.branch('0f85','hold_ready_done')
    load(c,AX,BX,0x20);load(c,DX,DI,0x18);cmp(c,AX,DX);c.branch('0f85','hold_ready_done')
    c.emit('64a124000000');load(c,DX,DI,4);cmp(c,AX,DX);c.branch('0f85','hold_ready_done')
    load(c,BX,BX,0x20)
    map_match(c,allocation,BX,'hold_ready_publish','hold_ready_done','hold_ready')
    c.label('hold_ready_publish');held_address(c,allocation,DI,DX)
    for off,source in ((4,4),(8,0),(12,24)):
        load(c,AX,DI,source);store(c,DX,off,AX)
    load(c,AX,DI,8);c.emit('8702') # XCHG [EDX],EAX, commit last.
    imm(c,DX,allocation);incmem(c,DX,READY_COUNT)
    c.label('hold_ready_done');c.emit('61')

def clear(c,allocation,resource,prefix):
    c.emit('60');mov(c,BX,resource);imm(c,DI,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label(prefix+'_scan');load(c,AX,DI);cmp(c,AX,BX);c.branch('0f84',prefix+'_found')
    add(c,DI,GEN_STRIDE);c.emit('49');c.branch('0f85',prefix+'_scan');c.branch('e9',prefix+'_done')
    c.label(prefix+'_found');held_address(c,allocation,DI,DX)
    load(c,AX,DX,8);cmp(c,AX,BX);c.branch('0f85',prefix+'_done')
    load(c,AX,DI,8);load(c,CX,DX,0);cmp(c,AX,CX);c.branch('0f85',prefix+'_done')
    mset(c,DX,0,0)
    c.label(prefix+'_done');c.emit('61')

def pending(c,allocation,prefix='local_pending',no_fx=False,count_skip=True,resource=None):
    c.label(prefix+'_entry')
    c.emit('60')
    if resource is None:load(c,BX,SI,0x18)
    else:mov(c,BX,resource)
    imm(c,DI,allocation+HELD);imm(c,CX,GEN_COUNT)
    c.label(prefix+'_scan');load(c,AX,DI,0);cmpi(c,AX,0);c.branch('0f84',prefix+'_next')
    load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f84',prefix+'_found')
    c.label(prefix+'_next');add(c,DI,HELD_STRIDE);c.emit('49');c.branch('0f85',prefix+'_scan');c.branch('e9',prefix+'_no')
    c.label(prefix+'_found')
    if no_fx:
        fault(c,allocation,4,prefix+'_no_fx');c.branch('e9',prefix+'_hold')
    # Recover the GEN record paired to this held slot. Validate every binding
    # before reading the current manager descriptors.
    mov(c,DX,DI);add(c,DX,-(allocation+HELD));c.emit('d1e2');add(c,DX,allocation+GEN)
    for genoff,holdoff in ((0,8),(4,4),(8,0),(24,12)):
        load(c,AX,DX,genoff);load(c,BP,DI,holdoff);cmp(c,AX,BP);c.branch('0f85',prefix+'_bad_identity')
    load(c,AX,DX,28);cmpi(c,AX,1);c.branch('0f85',prefix+'_bad_identity')
    c.emit('64a124000000');load(c,BP,DI,4);cmp(c,AX,BP);c.branch('0f85',prefix+'_bad_identity')
    load(c,AX,BX,0x1C);load(c,BP,DX,12);cmp(c,AX,BP);c.branch('0f85',prefix+'_bad_identity')
    load(c,AX,BX,0x20);load(c,BP,DI,12);cmp(c,AX,BP);c.branch('0f85',prefix+'_bad_identity')
    load(c,AX,BP,4);load(c,SI,DX,20);cmp(c,AX,SI);c.branch('0f85',prefix+'_bad_identity')
    load(c,AX,BX);cmpi(c,AX,1);c.branch('0f85',prefix+'_bad_raw')
    load(c,AX,BX,0x10);cmpi(c,AX,0);c.branch('0f85',prefix+'_bad_iteration')
    load(c,AX,BX,8);cmpi(c,AX,0);c.branch('0f85',prefix+'_bad_limits')
    load(c,AX,BX,12);cmpi(c,AX,0xFFFFFFFF);c.branch('0f85',prefix+'_bad_limits')
    imm(c,DX,allocation)
    for off,value in ((PROTOCOL,MAGIC),(ACTIVE,1)):
        load(c,AX,DX,off);cmpi(c,AX,value);c.branch('0f85',prefix+'_bad_configuration')
    load(c,AX,BX,0x20);mov(c,BX,AX)
    map_match(c,allocation,BX,prefix+'_map_ok',prefix+'_bad_map',prefix+'_owned')
    c.label(prefix+'_map_ok');c.branch('e9',prefix+'_hold')
    for label,reason in (('bad_identity',1),('bad_raw',2),('bad_iteration',3),('bad_configuration',5),('bad_map',6),('bad_limits',7)):
        c.label(prefix+'_'+label)
        # BX may have become the manager only during map validation. Restore
        # the registered resource for diagnostic ownership.
        load(c,BX,DI,8);fault(c,allocation,reason,prefix+'_'+label);c.branch('e9',prefix+'_hold')
    c.label(prefix+'_hold')
    if count_skip:imm(c,DX,allocation);incmem(c,DX,SKIP_COUNT)
    c.emit('61');imm(c,AX,1);c.branch('e9',prefix+'_return')
    c.label(prefix+'_no');c.emit('61');imm(c,AX,0)
    c.label(prefix+'_return')

def final(c,allocation,resource,bad,prefix):
    pending(c,allocation,prefix=prefix,count_skip=False,resource=resource)
    cmpi(c,AX,1);c.branch('0f85',prefix+'_not_held')
    imm(c,DX,allocation);load(c,AX,DX,FAULT);cmpi(c,AX,0);c.branch('0f85',bad)
    c.label(prefix+'_not_held')
