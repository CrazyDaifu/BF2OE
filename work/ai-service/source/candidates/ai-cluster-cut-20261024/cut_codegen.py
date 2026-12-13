"""Owner-current over-approximate directed-cut verifier, guarded DWORD loads."""
from pathlib import Path
import runpy
_base=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-cluster-goal-terminal-20261024/payload.py'))
for _n in ('Code','load','store','imm','add','cmpi','cmp','mov','mset','incmem','lea'):globals()[_n]=_base[_n]
globals().update(runpy.run_path(str(Path(__file__).with_name('layout.py'))))
AX,CX,DX,BX,SP,BP,SI,DI=range(8)

def read(c,allocation):c.branch('e8',allocation+SAFE_READ)

def bounds(c,reg,last=0xFFFFFFFC):
    cmpi(c,reg,0x10000);c.branch('0f82','cut_invalid')
    cmpi(c,reg,last);c.branch('0f87','cut_invalid')
    mov(c,AX,reg);c.emit('a903000000');c.branch('0f85','cut_invalid')

def end(c):
    load(c,AX,SP);c.emit('64a30000000083c418')
    mset(c,DI,FIELDS['seh_active'],0)

def enabled_pass(c,allocation,name,phase,field):
    mset(c,DI,FIELDS['phase'],phase);imm(c,BX,0)
    c.label(name+'_loop')
    mov(c,DX,BX);c.emit('c1e204');load(c,AX,DI,INPUT_FIELDS['cluster_pointer']);c.emit('01c2');add(c,DX,12)
    read(c,allocation);c.emit('c1e81025ff00000085c00f95c00fb6c0')
    load(c,SI,DI,0xA0);c.emit('0fb64c1e40') # movzx ecx,byte [esi+ebx+40h]
    cmp(c,AX,CX);c.branch('0f85','cut_enabled_changed')
    incmem(c,DI,FIELDS[field]);c.emit('43');load(c,AX,DI,INPUT_FIELDS['node_count']);cmp(c,BX,AX);c.branch('0f82',name+'_loop')

def stage(c,allocation):
    # Called after original packet/GEN/overlay/shape gates, before its minimal
    # typed stream. PUSHAD plus one exactly registered 24-byte SEH record.
    c.emit('60')
    for i in range(32):mset(c,DI,META+4*i,0)
    mset(c,DI,FIELDS['magic'],MAGIC);mset(c,DI,FIELDS['version'],VERSION)
    for off,name in ((4,'cookie'),(8,'resource'),(12,'tid'),(16,'ready_sequence'),(20,'owner'),(24,'manager'),(28,'graph'),(32,'tree'),(0x88,'input_revision')):
        load(c,AX,DI,off);store(c,DI,FIELDS[name],AX)
    c.emit('83ec18');c.emit('64a100000000');store(c,SP,0,AX)
    imm(c,AX,allocation+SEH_HANDLER);store(c,SP,4,AX);store(c,SP,8,DI)
    imm(c,AX,allocation+FAULT_EPILOGUE);store(c,SP,12,AX)
    mov(c,AX,SP);c.emit('64a300000000');mset(c,DI,FIELDS['seh_active'],1)
    # Exact certificate framing; output never supplies a pointer to read.
    for field,value in (('magic',MAGIC),('version',VERSION)):
        load(c,AX,DI,INPUT_FIELDS[field]);cmpi(c,AX,value);c.branch('0f85','cut_invalid')
    for i in range(10,16):
        load(c,AX,DI,DESC+4*i);cmpi(c,AX,0);c.branch('0f85','cut_invalid')
    load(c,CX,DI,INPUT_FIELDS['node_count']);cmpi(c,CX,1);c.branch('0f82','cut_invalid');cmpi(c,CX,MAX_ROWS);c.branch('0f87','cut_invalid')
    load(c,AX,DI,0xAC);cmp(c,AX,CX);c.branch('0f85','cut_invalid')
    mov(c,AX,CX);add(c,AX,7);c.emit('c1e803');load(c,DX,DI,INPUT_FIELDS['bitmap_bytes']);cmp(c,AX,DX);c.branch('0f85','cut_invalid')
    load(c,AX,DI,INPUT_FIELDS['member_count']);cmpi(c,AX,1);c.branch('0f82','cut_invalid');cmp(c,AX,CX);c.branch('0f87','cut_invalid')
    load(c,AX,DI,INPUT_FIELDS['edge_count']);cmpi(c,AX,MAX_EDGES);c.branch('0f87','cut_invalid')
    load(c,AX,DI,0x28);c.emit('25ffff0000');load(c,DX,DI,INPUT_FIELDS['selector']);cmp(c,AX,DX);c.branch('0f85','cut_invalid')
    for off,member in ((0x30,True),(0x34,False)):
        load(c,AX,DI,off);cmp(c,AX,CX);c.branch('0f83','cut_invalid')
        c.emit('0fa387');c.u32(BITMAP) # bt [edi+bitmap],eax
        c.branch('0f83' if member else '0f82','cut_invalid')
    load(c,CX,DI,0x34);load(c,DX,DI,0xA0);c.emit('0fb6440a40')
    cmpi(c,AX,1);c.branch('0f85','cut_invalid')
    # graph descriptor current values are read only at exact guarded EIP.
    load(c,DX,DI,0x1C);bounds(c,DX,0xFFFFFFD0)
    for off,field in ((8,'cluster_pointer'),(12,'node_count'),(16,'portal_count'),(20,'portal_pointer')):
        load(c,DX,DI,0x1C);add(c,DX,off);read(c,allocation)
        load(c,CX,DI,INPUT_FIELDS[field]);cmp(c,AX,CX);c.branch('0f85','cut_invalid')
    load(c,DX,DI,INPUT_FIELDS['cluster_pointer']);bounds(c,DX)
    load(c,AX,DI,INPUT_FIELDS['node_count']);c.emit('c1e00401d0');c.branch('0f82','cut_invalid')
    # one-past may be exactly 2^32 only by overflow, conservatively rejected.
    load(c,AX,DI,INPUT_FIELDS['portal_count']);cmpi(c,AX,0xFFFFFFFF//20);c.branch('0f87','cut_invalid')
    cmpi(c,AX,0);c.branch('0f84','cut_empty_portals')
    load(c,DX,DI,INPUT_FIELDS['portal_pointer']);bounds(c,DX)
    load(c,AX,DI,INPUT_FIELDS['portal_count']);c.emit('6bc01401d0');c.branch('0f82','cut_invalid')
    c.label('cut_empty_portals')
    enabled_pass(c,allocation,'cut_pre',1,'enabled_pre')
    mset(c,DI,FIELDS['phase'],2);load(c,BP,DI,INPUT_FIELDS['node_count']);imm(c,BX,0)
    c.label('cut_cluster')
    c.emit('0fa39f');c.u32(BITMAP) # bt [edi+bitmap],ebx
    c.branch('0f83','cut_next_cluster')
    load(c,AX,DI,INPUT_FIELDS['node_count']);cmp(c,BX,AX);c.branch('0f83','cut_invalid')
    store(c,DI,FIELDS['bad_cluster'],BX);incmem(c,DI,FIELDS['rows'])
    mov(c,DX,BX);c.emit('c1e204');load(c,AX,DI,INPUT_FIELDS['cluster_pointer']);c.emit('01c2');add(c,DX,8);read(c,allocation)
    mov(c,SI,AX);c.emit('81e6ffff0000');mov(c,CX,AX);c.emit('c1e910')
    mov(c,AX,CX);c.emit('f7a7');c.u32(INPUT_FIELDS['selector']);cmpi(c,DX,0);c.branch('0f85','cut_invalid')
    c.emit('01f0');c.branch('0f82','cut_invalid');mov(c,SI,AX);c.emit('01c8');c.branch('0f82','cut_invalid')
    load(c,DX,DI,INPUT_FIELDS['portal_count']);cmp(c,AX,DX);c.branch('0f87','cut_invalid')
    cmpi(c,CX,0);c.branch('0f84','cut_next_cluster')
    c.label('cut_portal')
    load(c,AX,DI,FIELDS['edges']);cmpi(c,AX,MAX_EDGES);c.branch('0f83','cut_invalid');incmem(c,DI,FIELDS['edges'])
    store(c,DI,FIELDS['bad_portal'],SI)
    mov(c,DX,SI);c.emit('6bd214');load(c,AX,DI,INPUT_FIELDS['portal_pointer']);c.emit('01c2');add(c,DX,12);read(c,allocation)
    c.emit('25ffff0000');store(c,DI,FIELDS['bad_destination'],AX)
    cmpi(c,AX,0xFFFF);c.branch('0f84','cut_next_portal')
    load(c,DX,DI,INPUT_FIELDS['node_count']);cmp(c,AX,DX);c.branch('0f83','cut_invalid')
    c.emit('0fa387');c.u32(BITMAP);c.branch('0f82','cut_next_portal')
    # External edge: a currently enabled destination disproves the cut.
    c.emit('51');mov(c,CX,AX);mov(c,DX,AX);c.emit('c1e204');load(c,AX,DI,INPUT_FIELDS['cluster_pointer']);c.emit('01c2');add(c,DX,12)
    c.label('cut_boundary_read');read(c,allocation)
    c.emit('c1e81025ff00000085c00f95c00fb6c0');store(c,DI,FIELDS['actual_enabled'],AX)
    cmpi(c,AX,0);c.branch('0f84','cut_disabled_boundary')
    load(c,DX,DI,0xA0);c.emit('0fb6540a40');cmp(c,AX,DX);c.emit('59');c.branch('0f85','cut_enabled_changed');c.branch('e9','cut_invalid')
    c.label('cut_disabled_boundary');c.emit('59');incmem(c,DI,FIELDS['boundary_edges'])
    c.label('cut_next_portal');c.emit('4649');c.branch('0f85','cut_portal')
    c.label('cut_next_cluster');c.emit('43');cmp(c,BX,BP);c.branch('0f82','cut_cluster')
    # Only live graph rows require the per-row bitmap walk. Keep the former
    # rejection of every out-of-range member, but scan its empty tail a DWORD
    # at a time after the live rows so failure metadata retains the same order.
    mov(c,DX,BX);c.emit('c1ea05');mov(c,CX,BX);c.emit('83e11f')
    c.branch('0f84','cut_tail_words')
    imm(c,AX,0xffffffff);c.emit('d3e0238497');c.u32(BITMAP)
    c.emit('85c0');c.branch('0f85','cut_invalid');c.emit('42')
    c.label('cut_tail_words');cmpi(c,DX,BITMAP_SIZE//4);c.branch('0f83','cut_tail_done')
    c.label('cut_tail_word');c.emit('8b8497');c.u32(BITMAP)
    c.emit('85c0');c.branch('0f85','cut_invalid');c.emit('42')
    cmpi(c,DX,BITMAP_SIZE//4);c.branch('0f82','cut_tail_word')
    c.label('cut_tail_done')
    for field,expected in (('rows','member_count'),('edges','edge_count')):
        load(c,AX,DI,FIELDS[field]);load(c,CX,DI,INPUT_FIELDS[expected]);cmp(c,AX,CX);c.branch('0f85','cut_invalid')
    enabled_pass(c,allocation,'cut_post',3,'enabled_post')
    # Original final typed/GEN/overlay gates still run in the caller.
    for field in ('bad_cluster','bad_portal','bad_destination','actual_enabled'):mset(c,DI,FIELDS[field],0)
    mset(c,DI,FIELDS['phase'],4);end(c);imm(c,AX,1);c.branch('e9','cut_return')
    c.label('cut_enabled_changed');mset(c,DI,FIELDS['status'],2);end(c);imm(c,AX,2);c.branch('e9','cut_return')
    c.label('cut_invalid');mset(c,DI,FIELDS['status'],3);mset(c,DI,0x54,REASON_INVALID);mset(c,DI,0,5);end(c);imm(c,AX,0)
    c.label('cut_return');store(c,SP,28,AX);c.emit('61c3')

def handler(c,allocation):
    # cdecl EXCEPTION_DISPOSITION: continue execution=0, continue search=1.
    load(c,AX,SP,4);load(c,CX,AX,4);cmpi(c,CX,0);c.branch('0f85','seh_search')
    load(c,CX,AX)
    for code in (0xC0000005,0xC0000006,0x80000001):cmpi(c,CX,code);c.branch('0f84','seh_known')
    c.branch('e9','seh_search');c.label('seh_known')
    load(c,DX,SP,12);load(c,CX,DX,0xB8);cmpi(c,CX,allocation+SAFE_READ);c.branch('0f85','seh_search')
    load(c,CX,AX,0x10);cmpi(c,CX,2);c.branch('0f82','seh_search')
    load(c,CX,AX,0x14);cmpi(c,CX,0);c.branch('0f85','seh_search')
    load(c,CX,SP,8);store(c,DX,0xC4,CX);load(c,CX,CX,8)
    load(c,AX,SP,4);load(c,AX,AX);store(c,CX,FIELDS['fault_code'],AX)
    load(c,AX,SP,4);load(c,AX,AX,0x18);store(c,CX,FIELDS['fault_address'],AX)
    load(c,AX,DX,0xB8);store(c,CX,FIELDS['fault_eip'],AX)
    imm(c,AX,allocation+FAULT_EPILOGUE);store(c,DX,0xB8,AX);c.emit('31c0c3')
    c.label('seh_search');imm(c,AX,1);c.emit('c3')

def fault_epilogue(c,allocation):
    load(c,DI,SP,8);end(c);mset(c,DI,FIELDS['status'],4);mset(c,DI,FIELDS['complete'],0)
    mset(c,DI,0x54,REASON_FAULT);mset(c,DI,0,5);c.emit('31c0');store(c,SP,28,AX);c.emit('61c3')

def final(c,allocation):
    # Fresh post-scan cancellation/identity gates. No live resource writes.
    c.emit('60');c.emit('83ec18');c.emit('64a100000000');store(c,SP,0,AX)
    imm(c,AX,allocation+SEH_HANDLER);store(c,SP,4,AX);store(c,SP,8,DI)
    imm(c,AX,allocation+FAULT_EPILOGUE);store(c,SP,12,AX)
    mov(c,AX,SP);c.emit('64a300000000');mset(c,DI,FIELDS['seh_active'],1)
    load(c,BX,DI,8)
    def field(base,off,packet=None,value=None,low16=False):
        mov(c,DX,base)
        if off:add(c,DX,off)
        read(c,allocation)
        if low16:c.emit('25ffff0000')
        if packet is not None:load(c,CX,DI,packet);cmp(c,AX,CX)
        else:cmpi(c,AX,value)
        c.branch('0f85','cut_final_bad')
    field(BX,0,value=1);field(BX,0x10,value=0)
    field(BX,0x1C,packet=0x14);field(BX,0x20,packet=0x18)
    imm(c,SI,allocation+_base['GEN']);imm(c,BP,_base['GEN_COUNT'])
    c.label('cut_final_gen_scan');load(c,AX,SI);cmp(c,AX,BX);c.branch('0f84','cut_final_gen_found')
    add(c,SI,32);c.emit('4d');c.branch('0f85','cut_final_gen_scan');c.branch('e9','cut_final_bad')
    c.label('cut_final_gen_found')
    for off,packet in ((4,12),(8,16),(12,20),(16,64),(20,68),(24,24)):
        load(c,AX,SI,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','cut_final_bad')
    load(c,AX,SI,28);cmpi(c,AX,1);c.branch('0f85','cut_final_bad')
    load(c,BP,DI,24)
    for off,packet in ((0,32),(4,28),(0x20,68),(0x48,40)):field(BP,off,packet=packet)
    for ptr,packet in ((64,48),(68,52)):
        load(c,BP,DI,ptr);field(BP,20,packet=packet,low16=True)
    load(c,BP,DI,28)
    for off,name in ((8,'cluster_pointer'),(12,'node_count'),(16,'portal_count'),(20,'portal_pointer')):
        field(BP,off,packet=INPUT_FIELDS[name])
    # Last check stays after all foreign reads. GEN is our owned registration.
    for off,packet in ((8,16),(12,20),(24,24)):
        load(c,AX,SI,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','cut_final_bad')
    load(c,AX,SI,28);cmpi(c,AX,1);c.branch('0f85','cut_final_bad')
    load(c,BP,DI,0xA0)
    for off,packet in ((0,16),(0x28,0x88)):
        load(c,AX,BP,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','cut_final_bad')
    end(c);imm(c,AX,1);c.branch('e9','cut_final_return')
    c.label('cut_final_bad');mset(c,DI,0x54,1);mset(c,DI,0,5);end(c);imm(c,AX,0)
    c.label('cut_final_return');store(c,SP,28,AX);c.emit('61c3')

def write(out,allocation):
    for off,fn,limit in ((HELPER,stage,FINAL_HELPER-HELPER),(FINAL_HELPER,final,0x10000-FINAL_HELPER),(SEH_HANDLER,handler,FAULT_EPILOGUE-SEH_HANDLER),(FAULT_EPILOGUE,fault_epilogue,256)):
        c=Code(off);fn(c,allocation);b=c.finish(allocation)
        if len(b)>limit:raise ValueError(('cut cave overflow',off,len(b),limit))
        out[off:off+len(b)]=b
    out[SAFE_READ:SAFE_READ+3]=bytes.fromhex('8b02c3')
