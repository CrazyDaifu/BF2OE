"""Actual isolated x86 owner witness and bounded exception handling checks."""
import ctypes as C
from ctypes import wintypes as W
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import payload
import qualification

HERE=Path(__file__).resolve().parent
BASE,DATA,MODULE=0x30000000,0x20000000,0x10000000
R,M,T,COST=DATA,DATA+0x100,DATA+0x200,DATA+0x300
FRAME,STACK,START,GOAL=DATA+0x400,DATA+0x600,DATA+0x800,DATA+0x900
POLYS,VECTOR,RECORD=DATA+0x1000,DATA+0x2000,DATA+0x3000
VERTICES,INDICES,NEIGHBORS=DATA+0x5000,DATA+0x6000,DATA+0x7000

def module(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
mailbox=module('owner_witness_test_host',HERE.parent/'ai-owner-readset-host-20261024/mailbox.py')
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=(W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t));k.ReadProcessMemory.restype=W.BOOL
k.CloseHandle.argtypes=(W.HANDLE,)
class Reader:
    def __init__(self,pid):
        self.h=k.OpenProcess(0x10,False,pid)
        if not self.h:raise C.WinError(C.get_last_error())
    def read(self,address,size):
        out=C.create_string_buffer(size);done=C.c_size_t()
        if not k.ReadProcessMemory(self.h,address,out,size,C.byref(done)) or done.value!=size:raise C.WinError(C.get_last_error())
        return out.raw
    def close(self):k.CloseHandle(self.h)

def run(out):
    out.mkdir(parents=True,exist_ok=True)
    binary=bytearray(payload.build(BASE,MODULE));struct.pack_into('<I',binary,12,1);struct.pack_into('<I',binary,0x44,2)
    for off,emit in ((0x1800,lambda c:payload.release_maintenance(c,BASE,MODULE)),
                     (0x9000,lambda c:payload.ready_generation(c,BASE,MODULE)),(0xA000,lambda c:payload.adopt(c,BASE))):
        c=payload.Code(off);emit(c);c.emit('c3');blob=c.finish(BASE);assert len(blob)<4096
        binary[off:off+len(blob)]=blob
    (out/'payload.bin').write_bytes(binary)
    data=bytearray(65536)
    def words(address,*v):struct.pack_into('<'+'I'*len(v),data,address-DATA,*v)
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0)))
    words(R+0x1C,13,M);words(M,T,GOAL);words(M+0x34,1,COST)
    words(M+0x20,DATA+0x4000,DATA+0x4010)
    for off,value in ((0x68,3),(0x70,4),(0x74,4),(0x78,4),(0x80,POLYS),(0x88,VERTICES),(0x8C,INDICES),(0x90,NEIGHBORS)):words(T+off,value)
    words(COST,0,VECTOR,VECTOR+8,VECTOR+8);words(VECTOR,RECORD,RECORD+4);words(RECORD,0x3F800000,0x40000000)
    words(FRAME,START,R,0,STACK-4,0,0,R)
    words(STACK+8,MODULE+0x481F3);words(STACK+0x28,MODULE+0x46D26);words(STACK+0x60,MODULE+0xB43C8)
    words(START+0x10,0);words(START+0x20,*xyz[:3]);words(GOAL+0x10,2);words(GOAL+0x20,*xyz[3:])
    words(POLYS+40,3)
    (out/'data.bin').write_bytes(data)
    original=HERE.parents[2]/'releases/published/V022/AIDLL.dll'
    child=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin'),str(original)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    reader=None;cases={};ticket=3
    def reply():
        line=child.stdout.readline()
        if not line:
            errors=child.stderr.read();child.wait(5)
            raise RuntimeError('fixture died '+str(child.returncode)+': '+errors)
        return json.loads(line)
    def command(value):child.stdin.write(value+'\n');child.stdin.flush();return reply()
    def setword(address,value):return command(f'SET {address} {value}')
    def slot():return reader.read(BASE+payload.SLOTS,65536)
    def read_word(address):return struct.unpack('<I',reader.read(address,4))[0]
    try:
        meta=reply();reader=Reader(meta['pid'])
        expected={}
        for address,size in ((POLYS,60),(VERTICES,48),(INDICES,16),(NEIGHBORS,16),
              (T+0x68,4),(T+0x70,12),(T+0x80,4),(T+0x88,12),
              (START+0x10,4),(START+0x20,12),(GOAL+0x10,4),(GOAL+0x20,12)):
            for off in range(0,size,4):expected[address+off]=struct.unpack_from('<I',data,address-DATA+off)[0]
        def packet(changes=None,check_words=None,descriptor=None):
            nonlocal ticket
            command(f'READY {ticket}')
            p=bytearray(65536);values=dict(state=1,cookie=ticket-2,resource=R,tid=meta['tid'],ready_sequence=ticket,owner=13,
                manager=M,tree=T,cost_object=COST,polygon_count=3,polygon_pointer=POLYS,neighbor_pointer=NEIGHBORS,
                node_count=2,word_count=len(expected),cost_count=2,flag34=1,result_node=BASE+payload.SLOTS+0x442C,
                cost_begin=VECTOR,cost_end=VECTOR+8,start_pointer=START,goal_pointer=GOAL,start=0,goal=2)
            values.update(changes or {})
            check_words=expected if check_words is None else check_words
            stream=mailbox.encode_checks(check_words);values.update(word_count=len(check_words),check_bytes=len(stream))
            for key,value in values.items():struct.pack_into('<I',p,mailbox.FIELDS[key],value)
            p[0x100:0x100+len(stream)]=stream;struct.pack_into('<4I',p,0x4100,RECORD,0x3F800000,RECORD+4,0x40000000)
            struct.pack_into('<8I',p,0xD040,*(descriptor or (3,4,4,4,POLYS,VERTICES,INDICES,NEIGHBORS)))
            for i,poly in enumerate((0,2)):
                prev=BASE+payload.SLOTS+0x4400 if i else 0
                struct.pack_into('<11I',p,0x4400+i*44,0,0,prev,prev,poly,0x3F800000,0x40000000,i,*xyz[i*3:i*3+3])
            ticket+=2;return bytes(p)
        def prepared(p):
            d=mailbox.decode(p);keys=('cookie','resource','tid','ready_sequence','owner','manager','tree')
            return dict(schema='BF2_OWNER_READSET_EXPECTED_V1',request_id=d['cookie'],identity=tuple((k,d[k]) for k in keys),
                word_count=d['word_count'],check_bytes=d['check_bytes'],words=tuple(mailbox.decode_checks(p)),
                stable_header=p[4:0x80],checks=p[0x100:0x100+d['check_bytes']],map_descriptor=p[0xD040:0xD060])
        def adopt(p,label,want,status,reason):
            path=out/(label+'.bin');path.write_bytes(p);command('PACKET '+str(path));result=command('ADOPT')
            assert result['gp_error']==0 and all(result[k] for k in ('fp_preserved','fs_chain_preserved','stack_preserved')),(label,result)
            proof=slot();(out/(label+'-proof.bin')).write_bytes(proof);d=mailbox.decode(proof);review=mailbox.verify_snapshot(proof,prepared(p))
            assert result['adopted']==want and result['raw']==(2 if want else 1),(label,result,d)
            assert d['reject_reason']==reason and review['status']==status,(label,d,review)
            assert read_word(R+0x44)==(d['result_node'] if want else 0xEAD0C0DE),(label,'result modified on reject')
            cases[label]=dict(owner=result,witness=review,reject_reason=reason)
            return proof,review
        p=packet();proof,review=adopt(p,'success',1,'complete',0)
        assert review['word_count']==len(expected)
        command('STOP 1');result=command('ADOPT')
        assert result['adopted']==0 and result['raw']==2 and all(result[k] for k in ('fp_preserved','fs_chain_preserved','stack_preserved'))
        assert slot()[0x9000:0xD074]==proof[0x9000:0xD074]
        command('STOP 0');cases['stop_after_commit_preserves_snapshot']=True
        command('RELEASE 13');retired=slot();assert struct.unpack_from('<I',retired,0)[0]==4
        assert retired[0x9000:0xD074]==proof[0x9000:0xD074]
        cases['release_preserves_committed_snapshot']=True
        p=packet();command('STOP 1');adopt(p,'stop_before_adopt',0,'not_attempted',8);command('STOP 0')
        p=packet();command('GENCLEAR');adopt(p,'cancelled_generation',0,'not_attempted',2)
        p=packet();path=out/'unused.bin';path.write_bytes(p);command('PACKET '+str(path));command('RELEASE 13')
        proof=slot();review=mailbox.verify_snapshot(proof,prepared(p))
        assert not review['attempted'] and not review['verified'] and mailbox.decode(proof)['reject_reason']==10
        cases['unused_release_never_publishes_snapshot']=True
        adopt(packet(),'reuse_after_stop_cancel_unused',1,'complete',0);command('RELEASE 13')
        p=packet();last=max(expected);setword(last,expected[last]^1)
        proof,review=adopt(p,'word_mismatch',0,'word_mismatch',5);assert review['first_bad_index']==len(expected)-1
        setword(last,expected[last])
        p=packet();setword(T+0x70,5);adopt(p,'descriptor_changed',0,'descriptor_mismatch',16);setword(T+0x70,4)
        words_bad=dict(expected);words_bad[DATA+0xF000]=0
        adopt(packet(check_words=words_bad),'unrelated_address',0,'unsafe_range',16)
        p=packet();setword(RECORD,0x3F800001);proof,review=adopt(p,'later_cost_gate',0,'incomplete',6)
        assert review['captured_count']==len(expected);setword(RECORD,0x3F800000)
        p=bytearray(packet());struct.pack_into('<I',p,0x442C+8,0)
        adopt(bytes(p),'later_node_gate',0,'incomplete',7)
        # These are actual CPU faults, delivered through the process FS chain.
        for label,protection,code in (('noaccess',1,0xC0000005),('guard',0x104,0x80000001)):
            p=packet();command(f'PROTECT {VERTICES} {protection}')
            proof,review=adopt(p,label,0,'guarded_read_fault',15)
            assert review['fault_code']==code and review['fault_address']==VERTICES and review['fault_eip']==BASE+0xF500
            command(f'PROTECT {VERTICES} 4')
            adopt(packet(),label+'_then_success',1,'complete',0);command('RELEASE 13')
        unmapped=0x21000000
        changed={((unmapped+a-VERTICES) if VERTICES<=a<VERTICES+48 else a):v for a,v in expected.items()}
        changed[T+0x88]=unmapped;setword(T+0x88,unmapped)
        p=packet(check_words=changed,descriptor=(3,4,4,4,POLYS,unmapped,INDICES,NEIGHBORS))
        proof,review=adopt(p,'unmapped',0,'guarded_read_fault',15)
        assert review['fault_address']==unmapped and review['fault_code']==0xC0000005
        setword(T+0x88,VERTICES);adopt(packet(),'unmapped_then_success',1,'complete',0);command('RELEASE 13')
        # Upper bound comes from the unchanged 16KiB encoded stream, whose
        # minimum header leaves 4094 DWORDs. Snapshot capacity itself is 4096.
        setword(T+0x70,1365)
        maximum={VERTICES+i*4:struct.unpack_from('<I',data,VERTICES-DATA+i*4)[0] for i in range(4094)}
        p=packet(check_words=maximum,descriptor=(3,1365,4,4,POLYS,VERTICES,INDICES,NEIGHBORS))
        proof,review=adopt(p,'max_encoded_readset',1,'complete',0);assert review['word_count']==4094
        command('RELEASE 13');setword(T+0x70,4)
        # Original header/count fences reject malformed streams before a load.
        p=bytearray(packet());struct.pack_into('<I',p,0x34,4097)
        path=out/'too_many.bin';path.write_bytes(p);command('PACKET '+str(path));result=command('ADOPT')
        proof=slot();assert result['adopted']==0 and result['fs_chain_preserved'] and result['stack_preserved']
        assert mailbox.decode(proof)['reject_reason']==5 and not any(proof[0x9000:0xD040])
        cases['count_overflow_rejected_before_foreign_load']=True
        # Synthetic exception records exercise contract dispatch; IN_PAGE is
        # not represented as an actual damaged-storage exception.
        for label,code,eip,flags,kind,want in (
            ('av',0xC0000005,BASE+0xF500,0,0,0),('in_page',0xC0000006,BASE+0xF500,0,0,0),
            ('guard',0x80000001,BASE+0xF500,0,0,0),('unknown_code',0xE0001234,BASE+0xF500,0,0,1),
            ('wrong_eip',0xC0000005,BASE+0xF501,0,0,1),('noncontinuable',0xC0000005,BASE+0xF500,1,0,1),
            *[(f'flags_{f:02x}',0xC0000005,BASE+0xF500,f,0,1) for f in (2,4,8,16,32,64,128)],
            ('write_exception',0xC0000005,BASE+0xF500,0,1,1),('execute_exception',0xC0000005,BASE+0xF500,0,8,1)):
            result=command(f'SEHTEST {code} {eip} {flags} {kind}')
            assert result['disposition']==want and result['esp_recovered']==(want==0),(label,result)
            assert result['eip']==(BASE+0xF400 if want==0 else eip),(label,result)
            cases['synthetic_handler_'+label]=result
        child.stdin.write('QUIT\n');child.stdin.flush();child.wait(5);assert child.returncode==0
        result=dict(passed=True,identity=qualification.identity(),case_count=len(cases),cases=cases,scope='ACTUAL_X86_OWNER_READSET_AND_LOCAL_FS_CHAIN_IN_PRIVATE_PROCESS',
            fixture_policy='NXCOMPAT:NO; default SafeSEH; no process/system policy mutation. Integration requires actual DEP flags==0.',
            limitations=['Not game acceptance or CPU/FPS evidence','IN_PAGE dispatch only uses a synthetic exception record, not an actual storage failure',
                'Ready frame is the finite fixture identity setup; unchanged actual B4150 caller chain has separate accepted evidence'])
        (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8');return result
    finally:
        if reader:reader.close()
        if child.poll() is None:child.kill();child.wait()
if __name__=='__main__':
    result=run(HERE/'fixture-results'/str(time.time_ns()));print(json.dumps(dict(passed=result['passed'],case_count=result['case_count'])))
