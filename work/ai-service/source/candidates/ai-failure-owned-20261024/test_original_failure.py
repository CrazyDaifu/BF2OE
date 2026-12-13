"""Bounded x86 original-byte terminal/consumer checks; never opens a game PID.

Runs with the installed Python containing pefile/capstone/unicorn. Helpers named
in EXPECTATION.json are synthetic. This is not native game execution or proof
that a model worker's blocked/disconnected answer equals original search.
"""
import hashlib
import json
import struct
from pathlib import Path

import capstone
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT/'research/ai-failure-owned-20261024'
DLL = ROOT/'releases/published/V022/AIDLL.dll'
EXPECTED = 'E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81'
BASE, DATA, STACK, STOP, STUB = 0x10000000, 0x20000000, 0x30000000, 0x40000000, 0x40001000
R, M, NODE = DATA, DATA+0x1000, DATA+0x2000
ENGINE, ARRAY, PRIMARY = DATA+0x3000, DATA+0x4000, DATA+0x5000
VT, ACTOR, AVT, OWNER = DATA+0x6000, DATA+0x7000, DATA+0x8000, DATA+0x9000
HEAD, NEW, PENDING, TIMER, TVT = DATA+0xA000, DATA+0xA100, DATA+0xB000, DATA+0xC000, DATA+0xD000
SENTINEL = 0xEAD0C0DE  # intentionally unmapped; no result-chain dereference permitted
IMAGE = None


class Machine:
    def __init__(self):
        self.u = Uc(UC_ARCH_X86, UC_MODE_32)
        self.u.mem_map(BASE, (len(IMAGE)+4095)&~4095)
        self.u.mem_write(BASE, IMAGE)
        self.u.mem_map(DATA, 0x10000)
        self.u.mem_map(STACK, 0x10000)
        self.u.mem_map(STOP, 0x3000)
        self.u.mem_write(STOP, b'\x90')
        self.calls, self.handlers, self.visited = [], {}, []
        self.u.hook_add(UC_HOOK_CODE, self.on_code)
        self.s = STACK+0x8000
        for reg, val in ((UC_X86_REG_EBX,0x11),(UC_X86_REG_ESI,0x22),(UC_X86_REG_EDI,0x33),(UC_X86_REG_EBP,0x44)):
            self.u.reg_write(reg,val)
        self.u.reg_write(UC_X86_REG_FPCW,0x37F)

    def w(self,p,*v): self.u.mem_write(p,struct.pack('<'+'I'*len(v),*v))
    def rd(self,p): return struct.unpack('<I',self.u.mem_read(p,4))[0]
    def stub(self,address,name,pop=0,result=0,body=None):
        self.handlers[address] = name, pop, result, body
    def on_code(self,u,addr,size,unused):
        if addr==STOP: u.emu_stop(); return
        if BASE <= addr < BASE+len(IMAGE): self.visited.append(addr-BASE)
        if addr not in self.handlers: return
        name,pop,result,body=self.handlers[addr]
        self.calls.append(name)
        if body: body(self)
        if result is not None: u.reg_write(UC_X86_REG_EAX,result)
        sp=u.reg_read(UC_X86_REG_ESP)
        u.reg_write(UC_X86_REG_EIP,self.rd(sp));u.reg_write(UC_X86_REG_ESP,sp+4+pop)
    def run(self,rva,args=(),ecx=None,start_sp=None):
        sp=self.s if start_sp is None else start_sp
        if start_sp is None: self.w(sp,STOP,*args)
        self.u.reg_write(UC_X86_REG_ESP,sp)
        if ecx is not None: self.u.reg_write(UC_X86_REG_ECX,ecx)
        self.u.emu_start(BASE+rva,STOP+1,count=10000)
        assert self.u.reg_read(UC_X86_REG_EIP)==STOP, 'unexpected/nonterminating original branch'
        return self.u.reg_read(UC_X86_REG_EAX),self.u.reg_read(UC_X86_REG_ESP)
    def setup_resource(self,status=1,owner=0x55):
        self.w(R,status);self.w(R+8,0,0xFFFFFFFF,0);self.w(R+0x1C,owner,M)
        self.w(R+0x44,SENTINEL);self.w(ENGINE+4,ARRAY);self.w(ARRAY,R)
        self.w(PRIMARY,VT);self.w(PRIMARY+0x34,ENGINE)
        self.w(VT+0x98,BASE+0x48380)
        self.w(M+0x2C,0x1234);self.w(M+0x34,0xFFFFFE01)
        self.w(ENGINE+0x14,HEAD);self.w(HEAD,HEAD,HEAD,HEAD);self.w(NEW,HEAD,HEAD,0)
        self.w(ENGINE+0x24,1)
        self.stub(BASE+0x44D40,'list_insert',12,NEW)
        self.stub(BASE+0xEF3E0,'list_count_add',4,0,
            lambda m:m.w(m.u.reg_read(UC_X86_REG_ECX)+8,m.rd(m.u.reg_read(UC_X86_REG_ECX)+8)+1))
        self.stub(BASE+0x46660,'inflight_erase',4,0,lambda m:m.w(ENGINE+0x24,0))
    def evidence(self,**extra):
        return dict(**extra,calls=self.calls,raw_status=self.rd(R),iteration=self.rd(R+0x10),
                    result_unchanged=self.rd(R+0x44)==SENTINEL,passed=True)


def advance_cases():
    rows=[]
    cases=[('frontier_empty',0,0xFFFFFFFF,0,0,0),
           ('iteration_equal',1,0xFFFFFFFF,0,2,1),
           ('depth_equal',0,7,0,7,1),
           ('zero_iteration_not_zero_work',0,0xFFFFFFFF,0,2,1),
           ('iteration_already_past_limit',3,0xFFFFFFFF,7,2,1),
           ('deadline_first',0,0xFFFFFFFF,0,2,0)]
    for name,limit,maxdepth,initial,depth,pops in cases:
        m=Machine();m.setup_resource()
        m.w(R+8,limit,maxdepth,initial);m.w(NODE+0x1C,depth)
        m.w(BASE+0x160E50,TIMER);m.w(TIMER,TVT);m.w(TVT+0xC,STUB)
        # Timer deliberately moves from zero to two; absolute deadline is one.
        timer_count=[0]
        def timer(x):
            value=2 if name=='deadline_first' or timer_count[0] else 0
            timer_count[0]+=1
            # A synthetic timer with an x87 result. Execute a tiny FLD/RET stub.
            x.u.mem_write(STUB+0x100,struct.pack('<d',value))
        m.u.mem_write(STUB,b'\xDD\x05'+struct.pack('<I',STUB+0x100)+b'\xC3')
        # This one is executed rather than emulated as a Python integer return.
        def timer_hook(u,addr,size,unused):
            if addr==STUB: timer(m);m.calls.append('timer_f64')
        m.u.hook_add(UC_HOOK_CODE,timer_hook)
        m.stub(BASE+0x4B140,'frontier_pop',0,NODE if pops else 0)
        m.stub(BASE+0xDACA0,'enumerate_no_neighbor',12,0)
        m.stub(BASE+0x45110,'close_node',4,0)
        eax,sp=m.run(0x4B4E0,struct.unpack('<2I',struct.pack('<d',1.0)),R)
        expected_status=3 if name in ('frontier_empty','iteration_equal','depth_equal') else 1
        expected_iter=initial+(1 if pops else 0)
        assert m.rd(R)==expected_status and m.rd(R+0x10)==expected_iter
        assert m.rd(R+0x44)==SENTINEL and sp==m.s+12
        if name=='deadline_first': assert 'frontier_pop' not in m.calls
        rows.append(m.evidence(case=name,limit=limit,max_depth=maxdepth,depth=depth,initial_iteration=initial,
                               expected_status=expected_status,stack_balanced=True))
    return rows


def wrapper_cases():
    rows=[]
    for status in (1,3,4):
        m=Machine();m.setup_resource(status)
        eax,sp=m.run(0x46C70,[0]*9,PRIMARY)
        assert eax==status and sp==m.s+40
        assert not m.calls and 0x48120 not in m.visited and 0xD9740 not in m.visited
        rows.append(m.evidence(case='wrapper_raw'+str(status),returned_status=eax,no_inner_search=True,stack_balanced=True))
    # Status four may be an EAX validation result without writing resource raw4.
    m=Machine();m.setup_resource(0)
    m.w(BASE+0x160E80,TIMER);m.w(TIMER,TVT);m.w(TVT+0xB0,STUB)
    m.stub(STUB,'cost_selection',4,0)
    args=[0]*9;args[2]=0xFFFFFFFF
    eax,sp=m.run(0x46C70,args,PRIMARY)
    assert eax==4 and m.rd(R)==0 and sp==m.s+40
    rows.append(m.evidence(case='wrapper_invalid_polygon',returned_status=eax,resource_raw4_written=False,stack_balanced=True))
    return rows


def consumer_cases():
    rows=[]
    for status in (1,3,4,5):
        m=Machine();m.setup_resource(status)
        m.w(OWNER,ACTOR);m.w(ACTOR,AVT);m.w(AVT+0xE4,STUB)
        m.stub(STUB,'actor_owner_token',0,0x55)
        m.w(OWNER+0x3C,PRIMARY);m.w(OWNER+0x4C,0);m.w(PENDING,0xA5A5A500)
        # Start immediately after real virtual query at B43C5. Original saved
        # frame and both eight-byte-cleaned arguments have their known layout.
        m.w(m.s,0x33,0x22,0x44,0x11,0,0,0,0,STOP,PENDING,0)
        m.u.reg_write(UC_X86_REG_EAX,status);m.u.reg_write(UC_X86_REG_ESI,OWNER)
        m.u.reg_write(UC_X86_REG_EDI,OWNER+0x4C)
        eax,sp=m.run(0xB43C8,start_sp=m.s)
        assert sp==m.s+44 and m.rd(OWNER+0x38)==status
        assert (eax&255)==(1 if status in (1,5) else 0)
        assert m.rd(PENDING)==(0xA5A5A501 if status in (1,5) else 0xA5A5A500)
        if status==1:
            assert m.rd(OWNER+0x4C)==0 and m.rd(R)==1 and not m.calls
        else:
            assert m.rd(OWNER+0x4C)==0xFFFFFFFF and m.rd(R)==0 and m.rd(R+0x1C)==0xFFFFFFFF
            assert m.rd(R+8)==0 and m.rd(R+0xC)==0xFFFFFFFF
            assert m.rd(M+0x2C)==0 and m.rd(M+0x34)==0xFFFFFE00
            assert m.rd(ENGINE+0x18)==1 and m.rd(ENGINE+0x24)==0
        assert m.rd(R+0x44)==SENTINEL
        rows.append(m.evidence(case='consumer_raw'+str(status),returned_al=eax&255,
            caller_slot=m.rd(OWNER+0x4C),pending_byte=m.rd(PENDING)&255,
            original_release_body=0x47DE0 in m.visited,original_config_reset=0xD8A50 in m.visited,stack_balanced=True))
    for key in (0x55,0x56):
        m=Machine();m.setup_resource(3);m.w(PENDING,0)
        before=bytes(m.u.mem_read(R,0x48))
        eax,sp=m.run(0x47DE0,[PENDING,key],ENGINE)
        assert sp==m.s+12 and m.rd(R+0x44)==SENTINEL
        if key==0x56: assert bytes(m.u.mem_read(R,0x48))==before and m.rd(PENDING)==0 and not m.calls
        else: assert m.rd(R)==0 and m.rd(PENDING)==0xFFFFFFFF
        rows.append(m.evidence(case='release_match' if key==0x55 else 'release_mismatch',stack_balanced=True))
    return rows


def main():
    global IMAGE
    digest=hashlib.sha256(DLL.read_bytes()).hexdigest().upper()
    assert digest==EXPECTED
    p=pefile.PE(str(DLL));assert p.FILE_HEADER.Machine==0x14C and p.OPTIONAL_HEADER.ImageBase==BASE
    IMAGE=p.get_memory_mapped_image()
    cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
    ranges=[(0x4B4E0,0x4B6DC),(0x46C70,0x46D42),(0xB43C8,0xB4410),(0xB4509,0xB452E),
            (0x47DE0,0x47E6E),(0x48380,0x48388),(0xD8A50,0xD8A59)]
    lines=[]
    for a,z in ranges:
        lines.append(f'RVA {a:06X}..{z:06X}')
        lines.extend(f'{i.address-BASE:06X} {i.bytes.hex():24} {i.mnemonic} {i.op_str}' for i in cs.disasm(IMAGE[a:z],BASE+a))
    (OUT/'ORIGINAL_excerpt.txt').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    rows=advance_cases()+wrapper_cases()+consumer_cases()
    result=dict(passed=True,case_count=len(rows),binary=str(DLL),sha256=digest,
        script_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        evidence='Original x86 bytes executed in Unicorn; named service/container helpers are synthetic, not gameplay/native OS execution',
        cases=rows,limitations=['No worker blocked/disconnected failure adoption',
          'No native frontier ordering, geometry epoch, complete allocator, unknown consumer, cancellation dispatch or FPS conclusion'])
    (OUT/'ORIGINAL_FIXTURE.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(passed=True,case_count=len(rows),result=str(OUT/'ORIGINAL_FIXTURE.json'))))

if __name__=='__main__':main()
