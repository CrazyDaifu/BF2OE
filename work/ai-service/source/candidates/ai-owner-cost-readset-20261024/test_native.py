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


COST=DATA+0x8000 # Keep each cost layer on a separate protectable data page.
layout=module('cost_witness_test_layout',HERE/'layout.py')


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
    words(R+0x1C,13,M);words(M,T,GOAL);words(M+0x34,1,COST);words(M+0x20,DATA+0x4000,DATA+0x4010)
    for off,value in ((0x68,3),(0x70,4),(0x74,4),(0x78,4),(0x80,POLYS),(0x88,VERTICES),(0x8C,INDICES),(0x90,NEIGHBORS)):words(T+off,value)
    words(COST,0,VECTOR,VECTOR+8,VECTOR+8);words(VECTOR,RECORD,RECORD+4);words(RECORD,0x3F800000,0x40000000)
    words(FRAME,START,R,0,STACK-4,0,0,R)
    words(STACK+8,MODULE+0x481F3);words(STACK+0x28,MODULE+0x46D26);words(STACK+0x60,MODULE+0xB43C8)
    words(START+0x10,0);words(START+0x20,*xyz[:3]);words(GOAL+0x10,2);words(GOAL+0x20,*xyz[3:]);words(POLYS+40,3)
    (out/'data.bin').write_bytes(data)
    original=HERE.parents[2]/'releases/published/V022/AIDLL.dll'
    child=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin'),str(original)],
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    reader=None;cases={};ticket=3
    def reply():
        line=child.stdout.readline()
        if not line:
            errors=child.stderr.read();child.wait(5);raise RuntimeError('fixture died '+str(child.returncode)+': '+errors)
        return json.loads(line)
    def command(value):child.stdin.write(value+'\n');child.stdin.flush();return reply()
    def setword(address,value):return command(f'SET {address} {value}')
    def slot():return reader.read(BASE+payload.SLOTS,65536)
    def cost_proof(blob):
        return {k:struct.unpack_from('<I',blob,v)[0] for k,v in layout.COST_FIELDS.items()}
    def restore_cost():
        for address,value in ((M+0x38,COST),(COST+4,VECTOR),(COST+8,VECTOR+8),(COST+12,VECTOR+8),(VECTOR,RECORD),(VECTOR+4,RECORD+4),(RECORD,0x3F800000),(RECORD+4,0x40000000)):
            setword(address,value)
    try:
        meta=reply();reader=Reader(meta['pid']);expected={}
        for address,size in ((POLYS,60),(VERTICES,48),(INDICES,16),(NEIGHBORS,16),
              (T+0x68,4),(T+0x70,12),(T+0x80,4),(T+0x88,12),(START+0x10,4),(START+0x20,12),(GOAL+0x10,4),(GOAL+0x20,12)):
            for off in range(0,size,4):expected[address+off]=struct.unpack_from('<I',data,address-DATA+off)[0]
        def packet(changes=None,records=None,capacity=None):
            nonlocal ticket
            command(f'READY {ticket}');p=bytearray(65536)
            values=dict(state=1,cookie=ticket-2,resource=R,tid=meta['tid'],ready_sequence=ticket,owner=13,
                manager=M,tree=T,cost_object=COST,polygon_count=3,polygon_pointer=POLYS,neighbor_pointer=NEIGHBORS,
                node_count=2,word_count=len(expected),cost_count=2,flag34=1,result_node=BASE+payload.SLOTS+0x442C,
                cost_begin=VECTOR,cost_end=VECTOR+8,start_pointer=START,goal_pointer=GOAL,start=0,goal=2)
            values.update(changes or {});stream=mailbox.encode_checks(expected);values.update(word_count=len(expected),check_bytes=len(stream))
            for key,value in values.items():struct.pack_into('<I',p,mailbox.FIELDS[key],value)
            p[0x100:0x100+len(stream)]=stream
            for i,(pointer,bits) in enumerate(records or ((RECORD,0x3F800000),(RECORD+4,0x40000000))):struct.pack_into('<2I',p,0x4100+8*i,pointer,bits)
            struct.pack_into('<8I',p,0xD040,3,4,4,4,POLYS,VERTICES,INDICES,NEIGHBORS)
            struct.pack_into('<I',p,layout.COST_EXPECTED_CAPACITY,capacity if capacity is not None else values['cost_end'])
            for i,poly in enumerate((0,2)):
                prev=BASE+payload.SLOTS+0x4400 if i else 0
                struct.pack_into('<11I',p,0x4400+i*44,0,0,prev,prev,poly,0x3F800000,0x40000000,i,*xyz[i*3:i*3+3])
            ticket+=2;return bytes(p)
        def adopt(p,label,want,status,reason):
            path=out/(label+'.bin');path.write_bytes(p);command('PACKET '+str(path));result=command('ADOPT')
            assert result['gp_error']==0 and all(result[k] for k in ('fp_preserved','fs_chain_preserved','stack_preserved')),(label,result)
            proof=slot();(out/(label+'-proof.bin')).write_bytes(proof);d=mailbox.decode(proof);cp=cost_proof(proof)
            assert result['adopted']==want and result['raw']==(2 if want else 1),(label,result,d,cp)
            assert d['reject_reason']==reason and cp['status']==status,(label,d,cp)
            assert cp['complete']==want and cp['seh_active']==0,(label,cp)
            assert struct.unpack('<I',reader.read(R+0x44,4))[0]==(d['result_node'] if want else 0xEAD0C0DE),(label,'result modified on rejection')
            if cp['magic']:
                assert (cp['magic'],cp['version'])==(layout.COST_MAGIC,1)
                for field in ('cookie','resource','tid','ready_sequence','owner','manager','cost_object'):
                    assert cp[field]==d[field],(label,field,cp,d)
                assert cp['count']==d['cost_count']
            if want:
                assert cp['phase']==4 and cp['captured']==cp['count']
                for field in ('fault_code','fault_address','fault_eip','bad_index','expected_pointer','actual_pointer','expected_bits','actual_bits'):
                    assert cp[field]==0,(label,cp)
                pairs=proof[layout.COST_ACTUAL:layout.COST_ACTUAL+cp['count']*8]
                assert pairs==p[0x4100:0x4100+cp['count']*8],(label,pairs.hex())
                assert struct.unpack_from('<I',proof,layout.FIELDS['complete'])[0]==1
            else:assert struct.unpack_from('<I',proof,layout.FIELDS['complete'])[0]==0
            cases[label]=dict(owner=result,cost_witness=cp,reject_reason=reason)
            return proof,cp
        proof,cp=adopt(packet(),'cost_success',1,1,0);assert (cp['begin'],cp['end'],cp['capacity'])==(VECTOR,VECTOR+8,VECTOR+8)
        command('STOP 1');command('RELEASE 13');assert cost_proof(slot())['complete']==1
        cases['stop_and_release_preserve_cost_witness']=True;command('STOP 0')
        # The shared handler still routes the unchanged geometry safe EIP.
        p=packet();command(f'PROTECT {VERTICES} 1')
        proof,cp=adopt(p,'geometry_fault_before_cost',0,0,15)
        assert not any(cp.values()) and struct.unpack_from('<I',proof,layout.FIELDS['fault_eip'])[0]==BASE+layout.SAFE_READ
        command(f'PROTECT {VERTICES} 4');adopt(packet(),'geometry_fault_then_cost_reuse',1,1,0);command('RELEASE 13')
        setword(COST+12,VECTOR+256);_,cp=adopt(packet(),'capacity_growth_allowed',1,1,0);assert cp['capacity']==VECTOR+256
        command('RELEASE 13');restore_cost()
        p=packet();setword(RECORD,0x3F800001);_,cp=adopt(p,'record_bits_changed',0,2,6);assert cp['captured']==1 and cp['expected_bits']==0x3F800000 and cp['actual_bits']==0x3F800001;restore_cost()
        p=packet();setword(VECTOR,RECORD+4);_,cp=adopt(p,'record_pointer_changed',0,2,6);assert cp['phase']==2 and cp['captured']==0;restore_cost()
        p=packet();setword(COST+4,VECTOR+4);adopt(p,'begin_changed',0,2,6);restore_cost()
        p=packet();setword(COST+8,VECTOR+12);adopt(p,'end_changed',0,2,6);restore_cost()
        for label,changes,cap,mutation in (
            ('count_zero',{'cost_count':0},None,None),('count_65',{'cost_count':65},None,None),
            ('bad_prepared_capacity',{},VECTOR+4,None),('capacity_below_end',{},None,(COST+12,VECTOR+4)),
            ('capacity_unaligned',{},None,(COST+12,VECTOR+10)),
            ('vector_unaligned',{'cost_begin':VECTOR+1,'cost_end':VECTOR+9},VECTOR+12,(COST+4,VECTOR+1)),
            ('record_unaligned',{},None,(VECTOR,RECORD+1))):
            restore_cost()
            if mutation:setword(*mutation)
            records=((RECORD+1,0x3F800000),(RECORD+4,0x40000000)) if label=='record_unaligned' else None
            if label=='vector_unaligned':setword(COST+8,VECTOR+9);setword(COST+12,VECTOR+12)
            adopt(packet(changes,records,cap),label,0,4,6)
        restore_cost();setword(COST+4,0xFFFFFFFC);setword(COST+8,0x10000);setword(COST+12,0x10000)
        adopt(packet({'cost_begin':0xFFFFFFFC,'cost_end':0x10000},capacity=0x10000),'vector_add_overflow',0,4,6);restore_cost()
        setword(M+0x38,COST+1);adopt(packet({'cost_object':COST+1}),'object_unaligned',0,4,6);restore_cost()
        # Every actual cost layer can fault at the one cost EIP, then safely reuse.
        for layer,address,phase,offset in (('object',COST,1,4),('vector',VECTOR,2,0),('record',RECORD,3,0)):
            for label,protection,code in (('noaccess',1,0xC0000005),('guard',0x104,0x80000001)):
                p=packet();command(f'PROTECT {address} {protection}')
                _,cp=adopt(p,layer+'_'+label,0,3,15)
                assert (cp['fault_code'],cp['fault_address'],cp['fault_eip'],cp['phase'])==(code,address+offset,BASE+layout.COST_SAFE_READ,phase),cp
                command(f'PROTECT {address} 4');adopt(packet(),layer+'_'+label+'_then_reuse',1,1,0);command('RELEASE 13')
        unmapped=0x21000000
        for layer,phase in (('object',1),('vector',2),('record',3)):
            restore_cost();changes={};records=None
            if layer=='object':setword(M+0x38,unmapped);changes={'cost_object':unmapped}
            elif layer=='vector':
                for address,value in ((COST+4,unmapped),(COST+8,unmapped+8),(COST+12,unmapped+8)):setword(address,value)
                changes={'cost_begin':unmapped,'cost_end':unmapped+8}
            else:setword(VECTOR,unmapped);records=((unmapped,0x3F800000),(RECORD+4,0x40000000))
            _,cp=adopt(packet(changes,records),layer+'_unmapped',0,3,15)
            assert cp['phase']==phase and cp['fault_address']==unmapped+(4 if layer=='object' else 0)
            restore_cost();adopt(packet(),layer+'_unmapped_then_reuse',1,1,0);command('RELEASE 13')
        # Preserve ordered duplicate records, and test the finite maximum.
        setword(VECTOR+4,RECORD);adopt(packet(records=((RECORD,0x3F800000),(RECORD,0x3F800000))),'duplicate_record_order',1,1,0);command('RELEASE 13');restore_cost()
        for i in range(64):setword(VECTOR+4*i,RECORD+4*i);setword(RECORD+4*i,0x3F800000+i)
        setword(COST+8,VECTOR+256);setword(COST+12,VECTOR+256)
        _,cp=adopt(packet({'cost_count':64,'cost_end':VECTOR+256},records=[(RECORD+4*i,0x3F800000+i) for i in range(64)]),'maximum_64_records',1,1,0)
        assert cp['captured']==64;command('RELEASE 13');restore_cost()
        # Later native gates cannot publish a completed cost witness.
        p=bytearray(packet());struct.pack_into('<I',p,0x442C+8,0);_,cp=adopt(bytes(p),'later_node_reject',0,0,7);assert cp['phase']==4 and cp['captured']==2
        p=packet();command('GENCLEAR');adopt(p,'cancel_before_cost_stage',0,0,2)
        p=packet();command('STOP 1');adopt(p,'stop_before_cost_stage',0,0,8);command('STOP 0')
        p=packet();path=out/'unused.bin';path.write_bytes(p);command('PACKET '+str(path));command('RELEASE 13')
        cp=cost_proof(slot());assert not any(cp.values());cases['unused_never_produces_cost']=True
        adopt(packet(),'reuse_after_stop_cancel_unused',1,1,0);command('RELEASE 13')
        # Cost-specific dispatch remains exact-PC, first-chance read only.
        for label,code,eip,flags,kind,want in (
            ('av',0xC0000005,BASE+layout.COST_SAFE_READ,0,0,0),('in_page',0xC0000006,BASE+layout.COST_SAFE_READ,0,0,0),
            ('guard',0x80000001,BASE+layout.COST_SAFE_READ,0,0,0),('unknown_code',0xE0001234,BASE+layout.COST_SAFE_READ,0,0,1),
            ('wrong_eip',0xC0000005,BASE+layout.COST_SAFE_READ+1,0,0,1),
            *[(f'flags_{f:02x}',0xC0000005,BASE+layout.COST_SAFE_READ,f,0,1) for f in (1,2,4,8,16,32,64,128)],
            ('write',0xC0000005,BASE+layout.COST_SAFE_READ,0,1,1),('execute',0xC0000005,BASE+layout.COST_SAFE_READ,0,8,1)):
            result=command(f'SEHTEST {code} {eip} {flags} {kind}')
            assert result['disposition']==want and result['esp_recovered']==(want==0),(label,result)
            assert result['eip']==(BASE+layout.COST_FAULT_EPILOGUE if want==0 else eip),(label,result)
            cases['synthetic_cost_handler_'+label]=result
        child.stdin.write('QUIT\n');child.stdin.flush();child.wait(5);assert child.returncode==0
        result=dict(passed=True,identity=qualification.identity(),case_count=len(cases),cases=cases,
            scope='ACTUAL_X86_GUARDED_OWNER_COST_TRAVERSAL_AND_SAME_LOAD_WITNESS_IN_PRIVATE_PROCESS',
            fixture_policy='NXCOMPAT:NO/default SafeSEH; fresh actual DEP flags0 runtime gate required; no policy mutation',
            limitations=['Not game acceptance, epoch or CPU/FPS evidence','IN_PAGE only synthetic dispatcher, not actual storage fault','Existing geometry matrix reused, not rerun'])
        (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8');return result
    finally:
        if reader:reader.close()
        if child.poll() is None:child.kill();child.wait()


if __name__=='__main__':
    result=run(HERE/'fixture-results'/str(time.time_ns()));print(json.dumps(dict(passed=result['passed'],case_count=result['case_count'])))


