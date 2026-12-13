"""Private actual-x86 owner CUT1 fixture. Does not enumerate/attach to BF2."""
from pathlib import Path
import ctypes as C
from ctypes import wintypes as W
import importlib.util,json,struct,subprocess,time
HERE=Path(__file__).resolve().parent
def load(name,p):
    s=importlib.util.spec_from_file_location(name,p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
payload=load('_cut_fixture_payload',HERE/'payload.py');layout=load('_cut_fixture_layout',HERE/'layout.py');qualification=load('_cut_fixture_qualification',HERE/'qualification.py')
BASE,DATA,MODULE=0x30000000,0x20000000,0x10000000
RESOURCE,MANAGER,GRAPH,TREE=DATA,DATA+0x100,DATA+0x200,DATA+0x300
FRAME,STACK,START,GOAL=DATA+0x400,DATA+0x600,DATA+0x800,DATA+0x900
CLUSTERS,PORTALS,WEIGHTS=DATA+0x1000,DATA+0x5000,DATA+0x7000
F=dict(state=0,cookie=4,resource=8,tid=12,ready_sequence=16,owner=20,manager=24,graph=28,tree=32,selector=40,node_count=44,start=48,goal=52,check_count=56,tail=60,start_pointer=64,goal_pointer=68,adopted=72,consumed=76,released=80,reject_reason=84,check_bytes=88,input_revision=0x88,check_format=0x8C,overlay_address=0xA0,overlay_pointer=0xA8,overlay_size=0xAC,result_kind=0xB0,terminal_status=0xB4)
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=(W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t));k.ReadProcessMemory.restype=W.BOOL
k.GetProcessDEPPolicy.argtypes=(W.HANDLE,C.POINTER(W.DWORD),C.POINTER(W.BOOL));k.GetProcessDEPPolicy.restype=W.BOOL
k.CloseHandle.argtypes=(W.HANDLE,)
class Reader:
    def __init__(self,pid):
        self.h=k.OpenProcess(0x410,False,pid)
        if not self.h:raise C.WinError(C.get_last_error())
        flags=W.DWORD();permanent=W.BOOL()
        if not k.GetProcessDEPPolicy(self.h,C.byref(flags),C.byref(permanent)) or flags.value:raise RuntimeError('fixture DEP must be known disabled; no policy changes')
    def read(self,a,n):
        b=C.create_string_buffer(n);done=C.c_size_t()
        if not k.ReadProcessMemory(self.h,a,b,n,C.byref(done)) or done.value!=n:raise C.WinError(C.get_last_error())
        return b.raw
    def close(self):k.CloseHandle(self.h)
def word(b,o):return struct.unpack_from('<I',b,o)[0]
def put(b,o,v):struct.pack_into('<I',b,o,v)
def assets():
    b=bytearray(0x200000)
    def words(a,*v):struct.pack_into('<'+'I'*len(v),b,a-DATA,*v)
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0)))
    words(RESOURCE+8,0,0xFFFFFFFF);words(RESOURCE+0x1C,13,MANAGER)
    words(MANAGER,TREE,GRAPH,*xyz,GOAL);words(MANAGER+0x48,0)
    words(GRAPH,DATA+0x8000,3,CLUSTERS,3,4,PORTALS);words(GRAPH+0x28,1,WEIGHTS)
    words(FRAME,START,RESOURCE,0,STACK-4,0,0,RESOURCE)
    words(STACK+8,MODULE+0x4834C);words(STACK+0x28,MODULE+0xB3457)
    words(START+20,0xFFFF0000);words(GOAL+20,0xFFFF0002)
    rows=b''.join(struct.pack('<IIHHHBB',i,1,first,degree,0,int(i!=1),0xCD) for i,(first,degree) in enumerate(((0,1),(1,2),(3,1))))
    portals=b''.join(struct.pack('<3fHHI',x,0,0,dst,0xCDCD,poly) for x,dst,poly in ((0,1,10),(0,0,10),(10,2,20),(10,1,20)))
    b[0x1000:0x1000+len(rows)]=rows;b[0x5000:0x5000+len(portals)]=portals;words(WEIGHTS,0x41200000)
    return b
def encode(words):
    # Small original exact DWORD typed stream; no topology expected words.
    spans=[]
    for address,value in sorted(words.items()):
        if spans and address==spans[-1][0]+4*len(spans[-1][1]):spans[-1][1].append(value)
        else:spans.append((address,[value]))
    return b''.join(struct.pack('<II',a,len(v))+struct.pack('<'+'I'*len(v),*v) for a,v in spans)
def run(out):
    image=bytearray(payload.build(BASE,MODULE))
    struct.pack_into('<5I',image,payload.HOLD_ACTIVE,1,1,TREE,GRAPH,0)
    for offset,fn,args in ((0x1A00,payload.release,(BASE,MODULE)),(0x9000,payload.generation,(BASE,MODULE))):
        c=payload.Code(offset);fn(c,*args);c.emit('c3');b=c.finish(BASE);assert len(b)<=2048
        if offset==0x1A00:
            assert payload.MODE_OFFSET+32<=payload._TIMING['HELPER_LIMIT']<=offset
            assert offset+len(b)<=0x2000
            assert image[offset:offset+len(b)]==bytes(len(b))
        image[offset:offset+len(b)]=b
    (out/'payload.bin').write_bytes(image);initial=assets();(out/'data.bin').write_bytes(initial[:0x10000])
    process=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin')],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    reader=None;ticket=3;cases={};checks=[]
    def response():
        line=process.stdout.readline()
        if not line:raise RuntimeError(f'fixture exit {process.poll()}: '+process.stderr.read())
        return json.loads(line)
    def cmd(s):process.stdin.write(s+'\n');process.stdin.flush();return response()
    def setword(a,v):return cmd(f'SET {a} {v}')
    def image_with_seam(call_offset,target,updates=()):
        # Private fixture only: mutate inputs after the real scan and execute
        # the complete, unchanged final checker. No game code is touched.
        b=bytearray(image);c=payload.Code(0x1400)
        if updates:
            c.emit('9c60')
            for address,value in updates:c.emit('c705');c.u32(address);c.u32(value)
            c.emit('619d')
        else:
            # Actual access violation at the original SAFE_READ instruction,
            # reached with the boundary branch's temporary ECX still pushed.
            payload.imm(c,payload.DX,0x10)
        c.branch('e9',BASE+target);raw=c.finish(BASE);b[0x1400:0x1400+len(raw)]=raw
        assert b[call_offset]==0xE8
        struct.pack_into('<I',b,call_offset+1,(0x1400-call_offset-5)&0xFFFFFFFF)
        return b
    def install_image(name,b=image):
        p=out/(name+'-fixture-image.bin');p.write_bytes(b);cmd('IMAGE '+str(p))
    def restore(b=initial):
        p=out/'current-data.bin';p.write_bytes(b);cmd('LOAD '+str(p))
    def packet(bitmap=b'\1',members=1,edges=1,*,capture=True):
        nonlocal ticket
        cmd(f'READY {ticket}');ticket+=2
        gen=struct.unpack('<8I',reader.read(BASE+payload.GEN,32));resource,tid,seq,owner,sp,gp,manager,held=gen;assert held==1
        graph=struct.unpack('<12I',reader.read(GRAPH,48));n=graph[3];portals=graph[4];cp,pp=graph[2],graph[5]
        ov=BASE+payload.OVERLAYS+((seq>>1)&127)*payload.OVERLAY_STRIDE;revision=word(reader.read(ov+0x28,4),0)
        p=bytearray(payload.SLOT_STRIDE);values=dict(cookie=seq,resource=resource,tid=tid,ready_sequence=seq,owner=owner,manager=manager,graph=GRAPH,tree=TREE,selector=word(reader.read(MANAGER+0x48,4),0),node_count=0,start=word(reader.read(sp+20,4),0)&65535,goal=word(reader.read(gp+20,4),0)&65535,tail=0,start_pointer=sp,goal_pointer=gp,input_revision=revision,check_format=payload.CHECK_FORMAT,overlay_address=ov,overlay_pointer=cp,overlay_size=n,result_kind=2,terminal_status=3)
        words={GRAPH+o:graph[o//4] for o in (0,4,8,12,16,20,40,44)}
        for a,c in ((MANAGER+8,6),(RESOURCE+8,2),(sp+20,1),(gp+20,1)):
            raw=reader.read(a,c*4);words.update({a+4*i:word(raw,4*i) for i in range(c)})
        raw=encode(words);values.update(check_count=len(words),check_bytes=len(raw))
        for key,value in values.items():put(p,F[key],value)
        p[256:256+len(raw)]=raw;p[layout.BITMAP:layout.BITMAP+len(bitmap)]=bitmap
        struct.pack_into('<16I',p,layout.DESC,layout.MAGIC,layout.VERSION,n,members,edges,(n+7)//8,cp,pp,portals,values['selector']&65535,*([0]*6))
        return p
    def adopt(p,name,expected_raw=3,reason=None):
        (out/(name+'.bin')).write_bytes(p);cmd('PACKET '+str(out/(name+'.bin')));a=cmd('ADOPT');proof=reader.read(BASE+payload.SLOTS,payload.SLOT_STRIDE);(out/(name+'-proof.bin')).write_bytes(proof)
        assert a['gp_errors']==0 and a['fp_same'] and a['fs_same'] and a['esp_same'],(name,a)
        d={k:word(proof,o) for k,o in F.items()};m={k:word(proof,o) for k,o in layout.FIELDS.items()}
        assert a['raw']==expected_raw,(name,a,d,m)
        if reason is not None:assert d['reject_reason']==reason and not m['complete'],(name,d,m)
        if expected_raw==3:
            assert a['adopted']==1 and d['adopted']==m['complete']==m['status']==1 and m['phase']==4 and m['seh_active']==0,(name,a,d,m)
            assert m['rows']==word(p,layout.INPUT_FIELDS['member_count']) and m['edges']==word(p,layout.INPUT_FIELDS['edge_count']) and m['enabled_pre']==m['enabled_post']==word(p,layout.INPUT_FIELDS['node_count'])
        cases[name]=True;checks.append(dict(case=name,result=a,metadata=m,reject_reason=d['reject_reason']))
        return proof,d,m
    try:
        meta=response();reader=Reader(meta['pid']);restore()
        for mode in range(6):cmd(f'FP {mode}');p=packet();adopt(p,'normal_fp_'+str(mode))
        cmd('RELEASE 12');d=reader.read(BASE+payload.SLOTS,256);assert word(d,0)==3 and word(d,80)==0
        cmd('RELEASE 13');proof=reader.read(BASE+payload.SLOTS,payload.SLOT_STRIDE);assert word(proof,0)==4 and word(proof,80)==word(proof,0xBC)==1 and word(proof,0xB8)==3 and word(proof,0xC4)==MODULE+0xB3488 and word(proof,layout.FIELDS['complete'])==1
        (out/'normal-release-proof.bin').write_bytes(proof);cases['wrong_owner_then_matched_terminal_release']=True
        restore();p=packet();setword(RESOURCE+0x44,0xC0DEC0DE);proof,d,m=adopt(p,'result_poison_preserved');assert word(proof,0xC0)==0xC0DEC0DE
        for name,offset,value in [('missing_start',layout.BITMAP,0),('includes_goal',layout.BITMAP,5),('outside_count_bit',layout.BITMAP,9),('last_bitmap_byte',layout.BITMAP+1020,0x80000000),('members_mismatch',layout.INPUT_FIELDS['member_count'],2),('edge_mismatch',layout.INPUT_FIELDS['edge_count'],0),('edge_declared_over_cap',layout.INPUT_FIELDS['edge_count'],65537),('nodes_over_cap',layout.INPUT_FIELDS['node_count'],8193),('selector_mismatch',layout.INPUT_FIELDS['selector'],1),('reserved_nonzero',layout.DESC+40,1)]:
            restore();p=packet();put(p,offset,value);adopt(p,name,1,22)
        restore();p=packet();setword(CLUSTERS+16+12,0xCD010000);proof,d,m=adopt(p,'enabled_boundary_reopened',1,20);assert m['status']==2 and word(proof,0xA4)==2
        restore();p=packet();setword(CLUSTERS+12,0xCD020000);adopt(p,'nonzero_truth_preserved')
        restore();p=packet();setword(PORTALS+12,0xCDCD0002);adopt(p,'new_edge_outside_cut',1,22)
        restore();p=packet();setword(PORTALS+12,0xCDCD0003);adopt(p,'invalid_destination',1,22)
        restore();p=packet();setword(PORTALS+12,0xCDCDFFFF);adopt(p,'native_invalid_ffff_sentinel')
        restore();p=packet();setword(CLUSTERS+8,0x0001FFFF);adopt(p,'portal_span_out_of_bounds',1,22)
        restore();p=packet();cmd('GENCLEAR');adopt(p,'canceled_generation_before_adopt',1,1)
        restore();old=packet();packet();adopt(old,'old_generation_after_reuse',1,1)
        # New reads only: real page faults in the exact guarded DWORD read.
        for name,a,protection,expected in [('cluster_noaccess',CLUSTERS,1,0xC0000005),('portal_guard',PORTALS,0x104,0x80000001),('portal_decommit',PORTALS,0,0xC0000005)]:
            restore();p=packet()
            if protection:cmd(f'PROTECT {a} {protection}')
            else:cmd(f'DECOMMIT {a}')
            proof,d,m=adopt(p,name,1,23);assert m['status']==4 and m['fault_code']==expected and m['fault_eip']==BASE+layout.SAFE_READ and not m['seh_active']
            if protection:cmd(f'PROTECT {a} 4')
            else:cmd(f'COMMIT {a}')
            restore();p=packet();adopt(p,name+'_memory_reused')
        final_calls=[i for i in range(payload.ADOPT_HELPER,0xB000-5) if image[i]==0xE8
            and (i+5+struct.unpack_from('<i',image,i+1)[0])==layout.FINAL_HELPER]
        assert len(final_calls)==1,final_calls
        for name,updates,raw in (
            ('post_scan_cancel',[(RESOURCE,0)],0),
            ('post_scan_iteration',[(RESOURCE+0x10,1)],1),
            ('post_scan_owner',[(RESOURCE+0x1C,14)],1),
            ('post_scan_gen',[(BASE+payload.GEN+8,0)],1),
            ('post_scan_hold',[(BASE+payload.GEN+28,0)],1),
            ('post_scan_endpoint',[(GOAL+20,0xFFFF0001)],1),
            ('post_scan_graph',[(GRAPH+8,CLUSTERS+16)],1)):
            install_image(name,image_with_seam(final_calls[0],layout.FINAL_HELPER,updates))
            restore();p=packet();proof,d,m=adopt(p,name,raw,1)
            assert m['rows']==1 and m['edges']==1 and m['phase']==4
            assert d['adopted']==0 and word(reader.read(RESOURCE+0x44,4),0)==0
        install_image('normal_after_final_seams');restore();p=packet();adopt(p,'normal_after_final_seams')
        scan_calls=[i for i in range(payload.ADOPT_HELPER,0xB000-5) if image[i]==0xE8
            and (i+5+struct.unpack_from('<i',image,i+1)[0])==layout.HELPER]
        assert len(scan_calls)==1,scan_calls
        install_image('post_scan_original_typed_reject',image_with_seam(scan_calls[0],layout.HELPER,[(MANAGER+8,0x3F800000)]))
        restore();p=packet();proof,d,m=adopt(p,'post_scan_original_typed_reject',1,1)
        assert m['phase']==4 and m['status']==0 and not m['complete'] and word(proof,0x90)==10
        stage=payload.Code(layout.HELPER);payload.cut.stage(stage,BASE)
        boundary_call=stage.labels['cut_boundary_read']
        install_image('boundary_temporary_stack_fault',image_with_seam(boundary_call,layout.SAFE_READ))
        restore();p=packet();proof,d,m=adopt(p,'boundary_temporary_stack_fault',1,23)
        assert m['phase']==2 and m['fault_address']==0x10 and m['fault_eip']==BASE+layout.SAFE_READ
        install_image('normal_after_boundary_fault');restore();p=packet();adopt(p,'normal_after_boundary_fault')
        # Actual maximum row/edge traversal, followed by one extra overlapping
        # row. Both arrays remain inside this fixture's owned 2MiB data area.
        wide=bytearray(initial);cp=DATA+0x20000;pp=DATA+0x50000;n=8192
        struct.pack_into('<4I',wide,GRAPH-DATA+8,cp,n,65536,pp)
        struct.pack_into('<I',wide,GOAL-DATA+20,0xFFFF0000|8191)
        for cid in range(n):struct.pack_into('<IIHHHBB',wide,cp-DATA+cid*16,cid,1,0,0,0,1,0)
        struct.pack_into('<HH',wide,cp-DATA+8,0,65535)
        struct.pack_into('<HH',wide,cp-DATA+2*16+8,65535,1)
        for index in range(65536):struct.pack_into('<3fHHI',wide,pp-DATA+index*20,0,0,0,65535,0,0)
        struct.pack_into('<H',wide,pp-DATA+12,2)
        restore(wide);p=packet(bitmap=b'\x05'+bytes(1023),members=2,edges=65536)
        proof,d,m=adopt(p,'actual_8192_nodes_65536_edges')
        assert m['enabled_pre']==m['enabled_post']==8192 and m['edges']==65536
        struct.pack_into('<HH',wide,cp-DATA+3*16+8,65535,1)
        struct.pack_into('<H',wide,pp-DATA+65535*20+12,3)
        restore(wide);p=packet(bitmap=b'\x0d'+bytes(1023),members=3,edges=65536)
        proof,d,m=adopt(p,'actual_65537_edges_rejected',1,22);assert m['edges']==65536
        restore();p=packet();adopt(p,'normal_after_wide_inputs')
        # Handler ABI filtering is synthetic; it is not a real IN_PAGE event.
        for flags in (1,2,4,8,16,32,64):
            a=cmd(f'SYNTH {0xC0000005} {flags} {BASE+layout.SAFE_READ} 0 2');assert a==dict(disposition=1,eip=BASE+layout.SAFE_READ,esp=0x12345678),a
        for code,pc,kind,n in ((0xE0001234,BASE+layout.SAFE_READ,0,2),(0xC0000005,BASE+layout.SAFE_READ+1,0,2),(0xC0000005,BASE+layout.SAFE_READ,1,2),(0xC0000005,BASE+layout.SAFE_READ,0,1)):
            a=cmd(f'SYNTH {code} 0 {pc} {kind} {n}');assert a==dict(disposition=1,eip=pc,esp=0x12345678),a
        a=cmd(f'SYNTH {0xC0000006} 0 {BASE+layout.SAFE_READ} 0 2');assert a['disposition']==0 and a['eip']==BASE+layout.FAULT_EPILOGUE
        cases['handler_flags_unknown_eip_write_short_and_synthetic_inpage']=True
        save=dict(passed=True,cases=cases,case_count=len(cases),identity=qualification.identity(),actual=checks,scope='Private x86 verifier; synthetic handler flags/IN_PAGE separately identified; no game access or full native search.')
        (out/'RESULT.json').write_text(json.dumps(save,ensure_ascii=False,indent=2),encoding='utf-8');return save
    finally:
        if reader:reader.close()
        if process.poll() is None:
            try:process.stdin.write('QUIT\n');process.stdin.flush();process.wait(timeout=5)
            except BaseException:process.terminate();process.wait(timeout=5)
if __name__=='__main__':
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True);print('Results:',out,flush=True);r=run(out);print(json.dumps(dict(passed=r['passed'],case_count=r['case_count'])))
