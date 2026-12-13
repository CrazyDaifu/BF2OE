"""Current owner-derived selected-cost traversal, bounded guarded loads only."""
from pathlib import Path
import runpy
_base=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-local-terminal-20261024/payload.py'))
for _name in ('load','store','imm','add','cmpi','cmp','mov','mset','incmem','lea'):
    globals()[_name]=_base[_name]
globals().update(runpy.run_path(str(Path(__file__).with_name('layout.py'))))
AX,CX,DX,BX,SP,BP,SI,DI=range(8)


def end(c,prefix):
    load(c,AX,DI,COST_FIELDS['seh_active']);cmpi(c,AX,1);c.branch('0f85',prefix+'_no_seh')
    load(c,AX,SP);c.emit('64a30000000083c418');mset(c,DI,COST_FIELDS['seh_active'],0)
    c.label(prefix+'_no_seh')


def stage(c,allocation,*,debug=True):
    # Source root was matched to the live native manager before this stage.
    # Expected pointers may only be compared; all dereferences derive from
    # the actual object, then its bounded actual vector, then actual records.
    for i in range(32):mset(c,DI,COST_META+i*4,0)
    mset(c,DI,COST_FIELDS['magic'],COST_MAGIC);mset(c,DI,COST_FIELDS['version'],COST_VERSION)
    for packet,field in ((0x38,'count'),(4,'cookie'),(8,'resource'),(12,'tid'),(16,'ready_sequence'),(20,'owner'),(24,'manager'),(32,'cost_object')):
        load(c,AX,DI,packet);store(c,DI,COST_FIELDS[field],AX)
    mset(c,DI,COST_FIELDS['phase'],1)
    # Exactly the same stack discipline as the geometry guard.
    c.emit('83ec18');c.emit('64a100000000');store(c,SP,0,AX)
    imm(c,AX,allocation+SEH_HANDLER);store(c,SP,4,AX);store(c,SP,8,DI)
    imm(c,AX,allocation+COST_FAULT_EPILOGUE);store(c,SP,12,AX)
    mov(c,AX,SP);c.emit('64a300000000');mset(c,DI,COST_FIELDS['seh_active'],1)
    load(c,DX,DI,0x20);cmpi(c,DX,0x10000);c.branch('0f82','cost_bad_bounds')
    cmpi(c,DX,0xFFFFFFF0);c.branch('0f87','cost_bad_bounds');c.emit('f7c203000000');c.branch('0f85','cost_bad_bounds')
    for offset,field,expected in ((4,'begin',0x4C),(8,'end',0x50),(12,'capacity',None)):
        load(c,DX,DI,0x20);add(c,DX,offset);c.branch('e8',allocation+COST_SAFE_READ)
        store(c,DI,COST_FIELDS[field],AX)
        if expected is not None:
            load(c,BP,DI,expected);cmp(c,AX,BP);c.branch('0f85','cost_bad_header')
    # Count and exact size, including carry, are independently checked here.
    load(c,CX,DI,0x38);cmpi(c,CX,1);c.branch('0f82','cost_bad_bounds')
    cmpi(c,CX,64);c.branch('0f87','cost_bad_bounds')
    for field in ('begin','end','capacity'):
        load(c,AX,DI,COST_FIELDS[field]);cmpi(c,AX,0x10000);c.branch('0f82','cost_bad_bounds')
        c.emit('a903000000');c.branch('0f85','cost_bad_bounds')
    load(c,DX,DI,COST_FIELDS['begin']);mov(c,AX,CX);c.emit('c1e00201d0');c.branch('0f82','cost_bad_bounds')
    load(c,BP,DI,COST_FIELDS['end']);cmp(c,AX,BP);c.branch('0f85','cost_bad_bounds')
    load(c,AX,DI,COST_FIELDS['capacity']);cmp(c,AX,BP);c.branch('0f82','cost_bad_bounds')
    # Prepared capacity is evidence, not a new current-capacity equality gate.
    load(c,AX,DI,COST_EXPECTED_CAPACITY);c.emit('a903000000');c.branch('0f85','cost_bad_bounds')
    cmp(c,AX,BP);c.branch('0f82','cost_bad_bounds')
    lea(c,SI,DI,0x4100)
    c.label('cost_loop');mset(c,DI,COST_FIELDS['phase'],2)
    c.branch('e8',allocation+COST_SAFE_READ);c.emit('3b06');c.branch('0f85','cost_bad_pointer')
    cmpi(c,AX,0x10000);c.branch('0f82','cost_bad_bounds');cmpi(c,AX,0xFFFFFFFC);c.branch('0f87','cost_bad_bounds')
    c.emit('a903000000');c.branch('0f85','cost_bad_bounds')
    load(c,BP,DI,COST_FIELDS['captured'])
    if debug: c.emit('8984ef');c.u32(COST_ACTUAL)
    c.emit('52');mov(c,DX,AX);mset(c,DI,COST_FIELDS['phase'],3)
    c.branch('e8',allocation+COST_SAFE_READ);c.emit('5a')
    if debug: c.emit('8984ef');c.u32(COST_ACTUAL+4)
    incmem(c,DI,COST_FIELDS['captured'])
    c.emit('3b4604');c.branch('0f85','cost_bad_bits')
    add(c,SI,8);c.emit('49');c.branch('0f84','cost_stage_done')
    add(c,DX,4);c.branch('e9','cost_loop')
    c.label('cost_stage_done');mset(c,DI,COST_FIELDS['phase'],4);end(c,'cost_stage_end')
    c.branch('e9','cost_stage_continue')
    c.label('cost_bad_header')
    store(c,DI,COST_FIELDS['actual_pointer'],AX);store(c,DI,COST_FIELDS['expected_pointer'],BP)
    c.branch('e9','cost_bad_mismatch')
    c.label('cost_bad_pointer')
    load(c,BP,DI,COST_FIELDS['captured']);store(c,DI,COST_FIELDS['bad_index'],BP)
    store(c,DI,COST_FIELDS['actual_pointer'],AX);load(c,AX,SI);store(c,DI,COST_FIELDS['expected_pointer'],AX)
    c.branch('e9','cost_bad_mismatch')
    c.label('cost_bad_bits')
    load(c,BP,DI,COST_FIELDS['captured']);c.emit('4d');store(c,DI,COST_FIELDS['bad_index'],BP)
    store(c,DI,COST_FIELDS['actual_bits'],AX);load(c,AX,SI,4);store(c,DI,COST_FIELDS['expected_bits'],AX)
    load(c,AX,SI);store(c,DI,COST_FIELDS['expected_pointer'],AX);store(c,DI,COST_FIELDS['actual_pointer'],AX)
    c.label('cost_bad_mismatch');mset(c,DI,COST_FIELDS['status'],2);end(c,'cost_mismatch_end');c.branch('e9','adopt_bad6')
    c.label('cost_bad_bounds');mset(c,DI,COST_FIELDS['status'],4);end(c,'cost_bounds_end');c.branch('e9','adopt_bad6')
    c.label('cost_stage_continue')
