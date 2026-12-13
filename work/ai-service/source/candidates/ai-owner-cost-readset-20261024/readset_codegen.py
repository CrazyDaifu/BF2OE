"""Bounded integer producer and exact-PC x86 SEH; no live Python operations."""
from pathlib import Path
import runpy
_base=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-local-terminal-20261024/payload.py'))
for _name in ('Code','load','store','imm','add','cmpi','cmp','mov','mset','incmem','lea'):
    globals()[_name]=_base[_name]
globals().update(runpy.run_path(str(Path(__file__).with_name('layout.py'))))
AX,CX,DX,BX,SP,BP,SI,DI=range(8)


def begin(c,allocation):
    # Called once, after the original identity/GEN/node-span gates.
    for field in ('complete','fault_code','fault_address','fault_eip','status'):
        mset(c,DI,FIELDS[field],0)
    for off in (FIRST_BAD,EXPECTED,OBSERVED,CAPTURED,SEH_ACTIVE):mset(c,DI,off,0)
    mset(c,DI,FIELDS['magic'],MAGIC);mset(c,DI,FIELDS['version'],VERSION)
    for packet,field in ((4,'cookie'),(8,'resource'),(12,'tid'),(16,'ready_sequence'),(20,'owner'),(24,'manager'),(28,'tree'),(0x34,'word_count'),(0x7C,'check_bytes')):
        load(c,AX,DI,packet);store(c,DI,FIELDS[field],AX)
    # All foreign geometry/header reads below use one exact guarded EIP.
    c.emit('83ec18');c.emit('64a100000000');store(c,SP,0,AX)
    imm(c,AX,allocation+SEH_HANDLER);store(c,SP,4,AX);store(c,SP,8,DI)
    imm(c,AX,allocation+FAULT_EPILOGUE);store(c,SP,12,AX)
    mov(c,AX,SP);c.emit('64a300000000');mset(c,DI,SEH_ACTIVE,1)
    load(c,DX,DI,0x1C);cmpi(c,DX,0x10000);c.branch('0f82','readset_bad_range')
    cmpi(c,DX,0xFFFFFF6C);c.branch('0f87','readset_bad_range')
    c.emit('f7c203000000');c.branch('0f85','readset_bad_range')
    for index,native in enumerate((0x68,0x70,0x74,0x78,0x80,0x88,0x8C,0x90)):
        load(c,DX,DI,0x1C);add(c,DX,native)
        c.branch('e8',allocation+SAFE_READ)
        load(c,CX,DI,DESC+index*4);cmp(c,AX,CX);c.branch('0f85','readset_bad_descriptor')
    # Four exact owned array ranges, inclusive last DWORD addresses.
    for index,stride in enumerate((20,12,4,4)):
        load(c,AX,DI,DESC+index*4);cmpi(c,AX,1);c.branch('0f82','readset_bad_range')
        cmpi(c,AX,0xFFFFFFFF//stride);c.branch('0f87','readset_bad_range')
        c.emit('69c0');c.u32(stride);c.emit('83e804')
        load(c,DX,DI,DESC+16+index*4)
        cmpi(c,DX,0x10000);c.branch('0f82','readset_bad_range');c.emit('f7c203000000');c.branch('0f85','readset_bad_range')
        store(c,DI,RANGES+index*8,DX);c.emit('01d0');c.branch('0f82','readset_bad_range')
        store(c,DI,RANGES+index*8+4,AX)
    # Only the eight legitimate tree-header DWORDs are admitted (four spans).
    for index,(offset,last) in enumerate(((0x68,0x68),(0x70,0x78),(0x80,0x80),(0x88,0x90)),4):
        load(c,DX,DI,0x1C);add(c,DX,offset);store(c,DI,RANGES+index*8,DX)
        load(c,AX,DI,0x1C);add(c,AX,last);c.branch('0f82','readset_bad_range');store(c,DI,RANGES+index*8+4,AX)
    # Existing GEN-bound endpoint identity/XYZ. No arbitrary node-pointer span.
    for index,(pointer,first,last) in enumerate(((0x54,0x10,0x10),(0x54,0x20,0x28),(0x58,0x10,0x10),(0x58,0x20,0x28)),8):
        load(c,DX,DI,pointer);cmpi(c,DX,0x10000);c.branch('0f82','readset_bad_range')
        add(c,DX,first);c.branch('0f82','readset_bad_range');store(c,DI,RANGES+index*8,DX)
        load(c,AX,DI,pointer);add(c,AX,last);c.branch('0f82','readset_bad_range');store(c,DI,RANGES+index*8+4,AX)


def end(c,prefix):
    # All paths call this with ESP at the registered record (never inside load).
    load(c,AX,DI,SEH_ACTIVE);cmpi(c,AX,1);c.branch('0f85',prefix+'_no_seh')
    load(c,AX,SP);c.emit('64a30000000083c418');mset(c,DI,SEH_ACTIVE,0)
    c.label(prefix+'_no_seh')


def range_check(c,allocation):
    # Input DX first DWORD/CX count, preserving all GP except return EAX.
    c.emit('60');mov(c,AX,DX);mov(c,BP,CX);c.emit('4d');c.emit('c1e50201d5')
    imm(c,BX,RANGE_COUNT)
    c.label('range_restart');lea(c,SI,DI,RANGES);imm(c,CX,RANGE_COUNT)
    c.label('range_next');load(c,DX,SI);cmp(c,AX,DX);c.branch('0f82','range_step')
    load(c,DX,SI,4);cmp(c,AX,DX);c.branch('0f87','range_step')
    cmp(c,BP,DX);c.branch('0f86','range_ok')
    mov(c,AX,DX);add(c,AX,4);c.branch('0f82','range_bad')
    c.emit('4b');c.branch('0f85','range_restart');c.branch('e9','range_bad')
    c.label('range_step');add(c,SI,8);c.emit('49');c.branch('0f85','range_next')
    c.label('range_bad');c.emit('31c0');c.branch('e9','range_done')
    c.label('range_ok');imm(c,AX,1)
    c.label('range_done');store(c,SP,0x1C,AX);c.emit('61c3')


def handler(c,allocation):
    # EXCEPTION_DISPOSITION cdecl: 0=ContinueExecution, 1=ContinueSearch.
    load(c,AX,SP,4);load(c,CX,AX,4);cmpi(c,CX,0);c.branch('0f85','seh_search')
    load(c,CX,AX)
    for code in (0xC0000005,0xC0000006,0x80000001):
        cmpi(c,CX,code);c.branch('0f84','seh_known')
    c.branch('e9','seh_search')
    c.label('seh_known');load(c,DX,SP,12);load(c,CX,DX,0xB8)
    cmpi(c,CX,allocation+SAFE_READ);c.branch('0f84','seh_read_pc')
    cmpi(c,CX,allocation+COST_SAFE_READ);c.branch('0f85','seh_search')
    c.label('seh_read_pc')
    load(c,CX,AX,0x10);cmpi(c,CX,2);c.branch('0f82','seh_search')
    load(c,CX,AX,0x14);cmpi(c,CX,0);c.branch('0f85','seh_search')
    load(c,CX,SP,8);store(c,DX,0xC4,CX)
    load(c,CX,CX,8);load(c,AX,DX,0xB8)
    cmpi(c,AX,allocation+COST_SAFE_READ);c.branch('0f84','seh_cost_fault')
    for name,epilogue,fields in (('geometry',FAULT_EPILOGUE,FIELDS),('cost',COST_FAULT_EPILOGUE,COST_FIELDS)):
        if name=='cost':c.label('seh_cost_fault')
        load(c,AX,SP,4);load(c,AX,AX);store(c,CX,fields['fault_code'],AX)
        load(c,AX,SP,4);load(c,AX,AX,0x18);store(c,CX,fields['fault_address'],AX)
        load(c,AX,DX,0xB8);store(c,CX,fields['fault_eip'],AX)
        imm(c,AX,allocation+epilogue);store(c,DX,0xB8,AX)
        c.emit('31c0c3')
    c.label('seh_search');imm(c,AX,1);c.emit('c3')


def fault_epilogue(c,allocation):
    load(c,DI,SP,8);load(c,AX,SP);c.emit('64a30000000083c418')
    mset(c,DI,SEH_ACTIVE,0);mset(c,DI,FIELDS['complete'],0);mset(c,DI,FIELDS['status'],3)
    mset(c,DI,0x9C,15);mset(c,DI,0,5)
    c.emit('31c0');store(c,SP,0x1C,AX);c.emit('61c3')


def cost_fault_epilogue(c,allocation):
    load(c,DI,SP,8);load(c,AX,SP);c.emit('64a30000000083c418')
    mset(c,DI,COST_FIELDS['seh_active'],0);mset(c,DI,COST_FIELDS['complete'],0)
    mset(c,DI,COST_FIELDS['status'],3);mset(c,DI,FIELDS['complete'],0)
    mset(c,DI,0x9C,15);mset(c,DI,0,5)
    c.emit('31c0');store(c,SP,0x1C,AX);c.emit('61c3')


def write_helpers(out,allocation):
    for offset,function,limit in ((FAULT_EPILOGUE,fault_epilogue,COST_FAULT_EPILOGUE-FAULT_EPILOGUE),(COST_FAULT_EPILOGUE,cost_fault_epilogue,SAFE_READ-COST_FAULT_EPILOGUE),(SEH_HANDLER,handler,RANGE_HELPER-SEH_HANDLER),(RANGE_HELPER,range_check,0x10000-RANGE_HELPER)):
        c=Code(offset);function(c,allocation);blob=c.finish(allocation)
        if len(blob)>limit:raise ValueError('readset support helper exceeds reserved cave')
        out[offset:offset+len(blob)]=blob
    out[SAFE_READ:SAFE_READ+3]=bytes.fromhex('8b02c3')
    out[COST_SAFE_READ:COST_SAFE_READ+3]=bytes.fromhex('8b02c3')
