"""Changed-contract native x86 fixture; never attaches to BF2."""
import ctypes as C
from ctypes import wintypes as W
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import time

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import payload
import mailbox
import dynamic_overlay
import qualification


def load(name,path):
    s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m


service=load('fixture_overlay_worker',HERE.parent/'ai-worker-goal-terminal-20261024/service.py')
BASE,DATA,MODULE=0x30000000,0x20000000,0x10000000
RESOURCE,MANAGER,GRAPH,TREE=DATA,DATA+0x100,DATA+0x200,DATA+0x300
FRAME,STACK,START,GOAL=DATA+0x400,DATA+0x600,DATA+0x800,DATA+0x900
CLUSTERS,PORTALS,WEIGHTS=DATA+0x1000,DATA+0x5000,DATA+0x7000

kernel=C.WinDLL('kernel32',use_last_error=True)
kernel.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);kernel.OpenProcess.restype=W.HANDLE
kernel.ReadProcessMemory.argtypes=(W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t));kernel.ReadProcessMemory.restype=W.BOOL
kernel.CloseHandle.argtypes=(W.HANDLE,);kernel.CloseHandle.restype=W.BOOL


class Reader:
    def __init__(self,pid):
        self.handle=kernel.OpenProcess(0x10,False,pid)
        if not self.handle:raise C.WinError(C.get_last_error())
    def read(self,address,size):
        if not 0<size<=4096:raise ValueError('fixture reader max 4096')
        out=C.create_string_buffer(size);done=C.c_size_t()
        if not kernel.ReadProcessMemory(self.handle,address,out,size,C.byref(done)) or done.value!=size:raise C.WinError(C.get_last_error())
        return out.raw
    def close(self):kernel.CloseHandle(self.handle)


def assets(out):
    image=bytearray(payload.build(BASE,MODULE))
    struct.pack_into('<5I',image,payload.HOLD_ACTIVE,1,1,TREE,GRAPH,0)
    for offset,emit in ((0x1800,lambda c:payload.release(c,BASE,MODULE)),
                        (0x9000,lambda c:payload.generation(c,BASE,MODULE)),(0xA000,lambda c:payload.adopt(c,BASE))):
        c=payload.Code(offset);emit(c);c.emit('c3');blob=c.finish(BASE)
        assert len(blob)<=4096,(offset,len(blob));image[offset:offset+len(blob)]=blob
    (out/'payload.bin').write_bytes(image)
    data=bytearray(0x10000)
    def words(address,*values):struct.pack_into('<'+'I'*len(values),data,address-DATA,*values)
    words(RESOURCE+8,0,0xFFFFFFFF);words(RESOURCE+0x1C,13,MANAGER)
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0)))
    words(MANAGER,TREE,GRAPH,*xyz,GOAL);words(MANAGER+0x48,0)
    words(GRAPH,DATA+0x8000,3,CLUSTERS,3,4,PORTALS);words(GRAPH+0x28,1,WEIGHTS)
    words(FRAME,START,RESOURCE,0,STACK-4,0,0,RESOURCE)
    words(STACK+8,MODULE+0x4834C);words(STACK+0x28,MODULE+0xB3457)
    words(START+20,0xFFFF0000);words(GOAL+20,0xFFFF0002)
    clusters=b''.join(struct.pack('<IIHHHBB',i,1,first,degree,0,1,0xCD) for i,(first,degree) in enumerate(((0,1),(1,2),(3,1))))
    portals=b''.join(struct.pack('<3fHHI',x,0,0,dst,0xCDCD,poly) for x,dst,poly in ((0,1,10),(0,0,10),(10,2,20),(10,1,20)))
    weights=struct.pack('<f',10)
    for address,raw in ((CLUSTERS,clusters),(PORTALS,portals),(WEIGHTS,weights)):data[address-DATA:address-DATA+len(raw)]=raw
    (out/'data.bin').write_bytes(data)
    graph=out/'graph.bin';graph.write_bytes(struct.pack('<8s4IQ',b'CASTAR01',3,4,1,0,7)+clusters+portals+weights)
    snapshot=dict(entry=dict(counts=dict(cluster_polygons=3,clusters=3,portals=4,weights=1),
        pointers=dict(cluster_polygons=DATA+0x8000,clusters=CLUSTERS,portals=PORTALS,weights=WEIGHTS)),
        raw=dict(clusters=clusters,portals=portals,weights=weights))
    return graph,snapshot,xyz


def native_fixture(out):
    graph,snapshot,xyz=assets(out)
    process=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin')],
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    reader=worker=None
    def reply():
        line=process.stdout.readline()
        if not line:raise RuntimeError('native fixture ended: '+process.stderr.read())
        return json.loads(line)
    def command(value):process.stdin.write(value+'\n');process.stdin.flush();return reply()
    def setword(address,value):command(f'SET {address} {value}')
    def slot():return b''.join(reader.read(BASE+payload.SLOTS+i,min(4096,payload.SLOT_STRIDE-i)) for i in range(0,payload.SLOT_STRIDE,4096))
    cases={};ticket=3;batch=0
    try:
        meta=reply();reader=Reader(meta['pid'])
        worker=service.Service(HERE.parent/'ai-worker-goal-terminal-20261024/cluster_worker.exe',graph,2,7,service.Clock())
        def ready():
            nonlocal ticket
            command(f'READY {ticket}')
            r=dict(request_id=ticket-2,generation=ticket-2,resource=RESOURCE,tid=meta['tid'],owner=13,manager=MANAGER,
                   graph=GRAPH,tree=TREE,start=0,goal=2,xyz_bits=xyz,selector=0,max_iterations=0,max_depth=0xFFFFFFFF,
                   ready_sequence=ticket,start_pointer=START,goal_pointer=GOAL,
                   ready_event=dict(w2=3,w3=CLUSTERS))
            ticket+=2;return r
        def solve(r):
            nonlocal batch
            observed=dynamic_overlay.read(reader,BASE,r);r.update(input_revision=observed['input_revision'],enabled_overlay=observed['enabled_overlay'])
            batch+=1;worker.submit(batch,[r]);until=time.monotonic()+5
            while time.monotonic()<until:
                values=worker.drain()
                if values:return values[0]['result']['results'][0]
                time.sleep(.001)
            raise TimeoutError('fixture worker reply')
        def pack(r,a):return mailbox.pack(r,a,snapshot,reader,BASE,0,batch)
        def adopt(packet,label):
            path=out/(label+'.bin');path.write_bytes(packet);command('PACKET '+str(path));result=command('ADOPT');proof=slot();(out/(label+'-proof.bin')).write_bytes(proof)
            return result,mailbox.decode(proof)
        # Initial owner publication and normal result adoption.
        r=ready();a=solve(r);assert r['enabled_overlay']==[1,1,1] and a['cluster_path']==[0,1,2]
        result,d=adopt(pack(r,a),'normal');assert result==dict(adopted=1,raw=2) and d['adopted']==1
        cases['owner_ready_capture_and_adopt']=True
        # Different nonzero raw bytes have the same enabled truth value.
        r=ready();a=solve(r);packet=pack(r,a);setword(CLUSTERS+12,0xCD020000)
        result,d=adopt(packet,'truthy');assert result['adopted']==1 and d['refresh_revision']==1
        cases['enabled_1_to_2_no_false_refresh']=True
        setword(CLUSTERS+12,0xCD010000)
        # Ignored firstpoly/npoly and padding do not invalidate used fields.
        r=ready();a=solve(r);packet=pack(r,a)
        setword(CLUSTERS,0x12345678);setword(CLUSTERS+4,0x87654321);setword(CLUSTERS+12,0x12010000)
        setword(PORTALS+12,0x12340001)
        result,d=adopt(packet,'padding');assert result['adopted']==1
        cases['unused_fields_and_padding_ignored']=True
        setword(CLUSTERS,0);setword(CLUSTERS+4,1);setword(CLUSTERS+12,0xCD010000);setword(PORTALS+12,0xCDCD0001)
        # Boolean content changes are refreshed in the original owner, keeping raw1.
        r=ready();a=solve(r);old=pack(r,a);setword(CLUSTERS+12,0xCD000000)
        result,d=adopt(old,'refresh')
        assert result==dict(adopted=0,raw=1) and d['reject_reason']==20 and d['reject_stage']==12
        assert (d['reject_address'],d['reject_expected'],d['reject_actual'],d['refresh_revision'])==(CLUSTERS+12,1,0,2)
        fresh=dynamic_overlay.read(reader,BASE,r);assert fresh['input_revision']==2 and fresh['enabled_overlay']==[0,1,1]
        result,stale=adopt(old,'stale');assert result['raw']==1 and stale['reject_reason']==21 and stale['refresh_revision']==2
        assert dynamic_overlay.read(reader,BASE,r)==fresh
        a=solve(r);assert a['status']=='found' and a['input_revision']==2
        result,d=adopt(pack(r,a),'fresh');assert result['adopted']==1 and d['input_revision']==2
        cases['bool_change_refresh_then_same_generation_adopt']=True;cases['stale_revision_21_no_extra_refresh']=True
        setword(CLUSTERS+12,0xCD010000)
        # Actual structure/edge costs remain guarded and never request refresh.
        for label,address,value,stage in [('degree',CLUSTERS+8,0x00020000,10),('firstcost',CLUSTERS+12,0xCD010001,11),('portal_xyz',PORTALS,0x3F800000,10)]:
            r=ready();a=solve(r);packet=pack(r,a);original=struct.unpack('<I',reader.read(address,4))[0];setword(address,value)
            result,d=adopt(packet,label);assert result['raw']==1 and not result['adopted'] and d['reject_reason']==1 and d['reject_stage']==stage,(label,d)
            assert (d['reject_address'],d['reject_actual'])==(address,mailbox.projection(value,0 if stage==10 else payload.CHECK_LOW16))
            assert dynamic_overlay.read(reader,BASE,r)['input_revision']==1
            setword(address,original);cases[label+'_immutable_rejected']=True
        r=ready();a=solve(r);packet=bytearray(pack(r,a));struct.pack_into('<I',packet,payload.CHECK_FORMAT_OFFSET,1)
        result,d=adopt(bytes(packet),'old_format');assert not result['adopted'] and d['reject_reason']==1 and d['reject_stage']==5
        cases['old_format_rejected']=True
        r=ready();a=solve(r);packet=bytearray(pack(r,a))
        struct.pack_into('<I',packet,260,struct.unpack_from('<I',packet,260)[0]|0xC0000000)
        result,d=adopt(bytes(packet),'unknown_projection');assert not result['adopted'] and d['reject_reason']==1 and d['reject_stage']==6
        cases['unknown_projection_rejected']=True
        # A disabled goal is a separate terminal kind: no nodes/fake head,
        # untouched native result/counter/containers, normal owner release.
        setword(CLUSTERS+2*16+12,0xCD000000)
        r=ready();a=solve(r);assert a['status']=='disabled_goal' and not a['nodes']
        setword(RESOURCE+0x44,0xEAD0C0DE);setword(RESOURCE+0x28,0x0BAD0028);setword(RESOURCE+0x2C,0x0BAD002C)
        packet=pack(r,a);assert mailbox.decode(packet)['result_kind']==1 and not any(packet[payload.NODES:])
        result,d=adopt(packet,'terminal');assert result==dict(adopted=1,raw=3)
        assert d['node_count']==d['tail']==d['consumed']==0 and d['result_before']==0xEAD0C0DE
        assert struct.unpack('<I',reader.read(RESOURCE+0x10,4))[0]==0
        assert struct.unpack('<II',reader.read(RESOURCE+0x28,8))==(0x0BAD0028,0x0BAD002C)
        command('RELEASE 14');assert mailbox.decode(slot())['released']==0
        command('RELEASE 13');d=mailbox.decode(slot())
        assert d['state']==4 and d['released']==1 and d['terminal_consumed']==1 and d['terminal_observed_raw']==3
        assert d['release_return_pc']==MODULE+0xB3488 and d['result_after']==d['result_before']==0xEAD0C0DE
        mailbox.verify(slot(),a);cases['disabled_goal_raw3_native_fields_untouched_and_matched_release']=True
        cases['terminal_wrong_release_owner_keeps_slot']=True
        # A later enabled goal must refresh/recompute before a successful path.
        r=ready();a=solve(r);packet=pack(r,a);setword(CLUSTERS+2*16+12,0xCD010000)
        result,d=adopt(packet,'terminal_reopened');assert result==dict(adopted=0,raw=1) and d['reject_reason']==20
        assert d['refresh_revision']==2 and d['reject_expected']==0 and d['reject_actual']==1
        a=solve(r);assert a['status']=='found' and a['input_revision']==2
        result,d=adopt(pack(r,a),'terminal_reopened_success');assert result==dict(adopted=1,raw=2)
        cases['terminal_goal_reopened_refresh_then_success']=True
        setword(CLUSTERS+2*16+12,0xCD000000)
        # Reject malicious kind/status/shape/endpoint packets in machine code.
        for label,offset,value in [('terminal_kind',payload.RESULT_KIND,2),('terminal_status',payload.TERMINAL_STATUS,2),
                                   ('terminal_nodes',44,1),('terminal_tail',60,BASE+payload.SLOTS+payload.NODES),
                                   ('terminal_same_endpoint',48,2)]:
            r=ready();a=solve(r);packet=bytearray(pack(r,a));struct.pack_into('<I',packet,offset,value)
            result,d=adopt(bytes(packet),label);assert not result['adopted'] and result['raw']==1 and d['reject_reason']==1,(label,d)
            cases[label+'_rejected']=True
        r=ready();a=solve(r);packet=pack(r,a);setword(RESOURCE+0x1C,14)
        result,d=adopt(packet,'terminal_wrong_owner');assert not result['adopted'] and result['raw']==1 and d['reject_reason']==1
        setword(RESOURCE+0x1C,13);cases['terminal_wrong_owner_rejected']=True
        r=ready();a=solve(r);packet=pack(r,a);command('GENCLEAR')
        result,d=adopt(packet,'terminal_cancelled_generation');assert not result['adopted'] and result['raw']==1 and d['reject_reason']==1
        cases['terminal_cancelled_generation_rejected']=True
        # A newly registered request at the same addresses rejects old packet.
        r=ready();a=solve(r);packet=pack(r,a);ready()
        result,d=adopt(packet,'terminal_new_generation');assert not result['adopted'] and result['raw']==1 and d['reject_reason']==1
        cases['terminal_new_generation_rejected']=True
        setword(CLUSTERS+2*16+12,0xCD010000)
        # Reader rejects another owner, a concurrent revision and non-normalized bytes.
        r=ready();pointer=dynamic_overlay.address(BASE,r['ready_sequence'])
        header=reader.read(pointer,64);body=reader.read(pointer+64,3)
        class SavedReader:
            def __init__(self,drift=False,invalid=False):self.calls=0;self.drift=drift;self.invalid=invalid
            def read(self,address,size):
                if address==pointer:
                    self.calls+=1;value=bytearray(header)
                    if self.drift and self.calls>1:struct.pack_into('<I',value,0x28,2)
                    return bytes(value)
                assert (address,size)==(pointer+64,3)
                return bytes([2,1,1]) if self.invalid else body
        for label,source,request in [('wrong_owner',SavedReader(),dict(r,owner=14)),
                                      ('concurrent_revision',SavedReader(drift=True),r),
                                      ('non_normalized',SavedReader(invalid=True),r)]:
            try:dynamic_overlay.read(source,BASE,request);raise AssertionError(label)
            except ValueError:cases['reader_'+label+'_rejected']=True
        setword(GRAPH+0xC,payload.OVERLAY_MAX+1);r=ready()
        pointer=dynamic_overlay.address(BASE,r['ready_sequence'])
        assert struct.unpack('<I',reader.read(pointer,4))[0]==0
        assert struct.unpack('<I',reader.read(BASE+payload.HOLD_FAULT,4))[0]==2
        cases['owner_over_capacity_uncommitted_and_faulted']=True
        worker.finish()
        return dict(passed=True,cases=cases,native_x86=True,actual_worker=True,
            scope='Controlled x86 owner executes generated generation/adopt code; no game engine or BF2 process.',
            worker=worker.metrics(),fixture_pid=meta['pid'])
    finally:
        if worker is not None and not worker.closed:worker.abort()
        if reader is not None:reader.close()
        if process.poll() is None:
            process.stdin.write('QUIT\n');process.stdin.flush();process.wait(timeout=5)
        if process.returncode:raise RuntimeError('fixture owner exit: '+process.stderr.read())


if __name__=='__main__':
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=native_fixture(out)
    result['identity']=qualification.identity()
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(result,ensure_ascii=False,indent=2));print(out)
