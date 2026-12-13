"""Execute changed integer owner branches in an isolated x86 Windows process."""
import ctypes as C
import hashlib
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import time
import payload
import terminal_mailbox as mailbox
import qualification
HERE=Path(__file__).resolve().parent
BASE,DATA,MODULE=0x30000000,0x20000000,0x10000000
R,M,T,COST=DATA,DATA+0x100,DATA+0x200,DATA+0x300
FRAME,STACK,START,GOAL=DATA+0x400,DATA+0x600,DATA+0x800,DATA+0x900
POLYS,VECTOR,RECORD=DATA+0x1000,DATA+0x2000,DATA+0x3000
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
    words(T+0x68,3);words(T+0x80,POLYS)
    words(COST,0,VECTOR,VECTOR+8,VECTOR+8);words(VECTOR,RECORD,RECORD+4);words(RECORD,0xBF800000,0x3F800000)
    words(FRAME,START,R,0,STACK-4,0,0,R)
    words(STACK+8,MODULE+0x481F3);words(STACK+0x28,MODULE+0x46D26);words(STACK+0x60,MODULE+0xB43C8)
    words(START+0x10,0);words(START+0x20,*xyz[:3]);words(GOAL+0x10,2);words(GOAL+0x20,*xyz[3:])
    words(POLYS+2*20,3) # material0, degree3
    (out/'data.bin').write_bytes(data)
    original=HERE.parents[2]/'releases/published/V022/AIDLL.dll'
    assert hashlib.sha256(original.read_bytes()).hexdigest().upper()=='E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81'
    child=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin'),str(original)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    reader=None
    def reply():
        line=child.stdout.readline()
        if not line:raise RuntimeError('fixture died: '+child.stderr.read())
        return json.loads(line)
    def command(value):child.stdin.write(value+'\n');child.stdin.flush();return reply()
    def setword(address,value):command(f'SET {address} {value}')
    def slot():return reader.read(BASE+payload.SLOTS,65536)
    ticket=3;cases={}
    try:
        meta=reply();reader=Reader(meta['pid'])
        for label,bits,want in (('negative',0xBF800000,4),('negative_min',0x80000001,4),('positive',0x3F800000,0),('zero',0,0),('negative_zero',0x80000000,0)):
            result=command('COSTGATE '+str(bits));assert result['category']==want,(label,result)
            cases['original_D944F_gate_'+label]=True
        setword(RECORD,0xBF800000)
        def ready():
            nonlocal ticket
            command(f'READY {ticket}')
            r=dict(request_id=ticket-2,generation=ticket-2,resource=R,owner=13,manager=M,tree=T,cost_object=COST,
                   start=0,goal=2,xyz_bits=xyz,config2c=0,config30=0,flag34=1,slope_mode=1,
                   ready_event=dict(tid=meta['tid'],sequence=ticket))
            a=dict(status='negative_goal',terminal_reason='negative_goal',terminal_polygon=2,goal_material=0,
                   goal_cost_bits=0xBF800000,cost=-1,polygon_path=[],portal_steps=[],**{key:r[key] for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode')})
            ticket+=2;return r,a
        def packet(r,a):return mailbox.pack_terminal(r,a,reader,BASE)
        def adopt(blob,label):
            p=out/(label+'.bin');p.write_bytes(blob);command('PACKET '+str(p));result=command('ADOPT')
            assert result.pop('gp_error')==0 and result.pop('fp_preserved'),(label,result)
            proof=slot();(out/(label+'-proof.bin')).write_bytes(proof);return result,mailbox.decode_terminal(proof)
        r,a=ready();result,d=adopt(packet(r,a),'normal');assert result==dict(adopted=1,raw=3),d
        assert reader.read(R+0x44,4)==struct.pack('<I',0xEAD0C0DE)
        command('RELEASE 13');d=mailbox.verify_terminal(slot(),a);assert d['terminal_consumed']==1
        assert reader.read(M+0x20,8)==struct.pack('<2I',DATA+0x4000,DATA+0x4010)
        cases['owner_negative_goal_raw3_original_release_boundary']=True
        r,a=ready();blob=packet(r,a);setword(RECORD,0x3F800000)
        result,d=adopt(blob,'cost_reopen');assert result==dict(adopted=0,raw=1) and d['reject_reason']==12,d
        setword(RECORD,0xBF800000);cases['cost_reopened_no_terminal']=True
        r,a=ready();blob=packet(r,a);setword(POLYS+40,0x103)
        result,d=adopt(blob,'material_reopen');assert result['adopted']==0 and result['raw']==1 and d['reject_reason']==12,d
        setword(POLYS+40,3);cases['material_changed_no_terminal']=True
        for name,address,value,reason in (('advanced',R+0x10,1,3),('config',M+0x2C,0x20005000,4),('generation',BASE+0xB000+8,0,2),('goal_id',GOAL+0x10,1,1)):
            r,a=ready();blob=packet(r,a)
            if address>=BASE:command('GENCLEAR')
            else:setword(address,value)
            result,d=adopt(blob,name);assert result['adopted']==0 and result['raw']==1 and d['reject_reason']==reason,(name,d)
            if address<BASE:setword(address,0 if name in ('advanced','config') else 2)
            cases[name+'_rejected']=True
        r,a=ready();blob=packet(r,a);setword(STACK+0x60,0);command(f'READY {r["ready_event"]["sequence"]}')
        result,d=adopt(blob,'unknown_caller');assert result['adopted']==0 and result['raw']==1 and d['reject_reason']==14,d
        setword(STACK+0x60,MODULE+0xB43C8);cases['unknown_request_caller_no_terminal']=True
        for name,bits in (('minus_zero',0x80000000),('zero',0),('nan',0xFFC00001),('minus_inf',0xFF800000),('positive',0x3F800000)):
            r,a=ready();a['goal_cost_bits']=bits
            try:packet(r,a)
            except ValueError:pass
            else:raise AssertionError(name+' pack admitted')
            cases[name+'_not_certificate']=True
        # Injected packet cannot bypass the native finite/strict negativity test.
        for name,bits in (('native_minus_zero',0x80000000),('native_nan',0xFFC00001),('native_minus_inf',0xFF800000)):
            r,a=ready();blob=bytearray(packet(r,a));struct.pack_into('<I',blob,payload.TERMINAL_DATA+4,bits);setword(RECORD,bits)
            result,d=adopt(blob,name);assert result['adopted']==0 and result['raw']==1 and d['reject_reason']==12,d
            setword(RECORD,0xBF800000);cases[name+'_rejected']=True
        cases['all_owner_branches_preserve_nonreturn_gp_x87_xmm_mxcsr']=True
        child.stdin.write('QUIT\n');child.stdin.flush();child.wait(5);assert child.returncode==0
        result=dict(passed=True,identity=qualification.identity(),case_count=len(cases),cases=cases,
            scope='Actual x86 owner payload in isolated Win32 process; same-generation current negative-goal fail-fast policy, original 16-case consumer receipt reused.',
            limitations=['Not gameplay acceptance','No future material waiting or frontier/FPU equivalence','No local pending hold/no generic disconnected adoption'])
        (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');return result
    finally:
        if reader:reader.close()
        if child.poll() is None:child.kill();child.wait()
if __name__=='__main__':
    result=run(HERE/'fixture-results'/str(time.time_ns()));print(json.dumps(dict(passed=result['passed'],case_count=result['case_count'])))
