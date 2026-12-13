"""Actual isolated x86 owner pending tests, no BF2 discovery or access."""
import ctypes as C
from ctypes import wintypes as W
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import payload
import hold_state
import return_mailbox
import qualification

HERE=Path(__file__).resolve().parent
BASE,DATA,MODULE=0x30000000,0x20000000,0x10000000
R,M,T,COST=DATA,DATA+0x100,DATA+0x200,DATA+0x8000
FRAME,STACK,START,GOAL=DATA+0x400,DATA+0x600,DATA+0x800,DATA+0x900
POLYS,VECTOR,RECORD=DATA+0x1000,DATA+0x2000,DATA+0x3000
VERTICES,INDICES,NEIGHBORS=DATA+0x5000,DATA+0x6000,DATA+0x7000
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
mailbox=load('_pending_private_mailbox',HERE.parent/'ai-owner-readset-host-20261024/mailbox.py')
terminal=load('_pending_private_terminal',HERE.parent/'ai-local-terminal-20261024/terminal_mailbox.py')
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
        if not k.GetProcessDEPPolicy(self.h,C.byref(flags),C.byref(permanent)) or flags.value:
            raise RuntimeError('fixture DEP policy must already be disabled; never modify policy')
    def read(self,a,n):
        out=C.create_string_buffer(n);done=C.c_size_t()
        if not k.ReadProcessMemory(self.h,a,out,n,C.byref(done)) or done.value!=n:raise C.WinError(C.get_last_error())
        return out.raw
    def close(self):k.CloseHandle(self.h)
def word(data,off=0):return struct.unpack_from('<I',data,off)[0]
def put(data,off,value):struct.pack_into('<I',data,off,value)

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True);print('Results:',out,flush=True)
    image=bytearray(payload.build(BASE,MODULE));put(image,12,1);put(image,0x44,2)
    hold_state.configure_hold(image,[(T,COST,3,POLYS,NEIGHBORS)])
    # One synthetic ready stack invokes the unchanged generation registration
    # and our new hold admission. The full real logger body is used for every
    # ADVANCE, including original SUB/FSTP and its skip continuation.
    for off,emit in ((0x1A00,lambda c:payload.release_maintenance(c,BASE,MODULE)),
                     (0x9000,lambda c:(payload.ready_generation(c,BASE,MODULE),payload._HOLD['ready'](c,BASE))),
                     (0xA000,lambda c:payload.adopt(c,BASE))):
        c=payload.Code(off);emit(c);c.emit('c3');blob=c.finish(BASE);assert len(blob)<4096
        if off==0x1A00:
            assert payload.MODE_OFFSET+32<=payload._TIMING['HELPER_LIMIT']<=off
            assert off+len(blob)<=0x2000
            assert image[off:off+len(blob)]==bytes(len(blob))
        image[off:off+len(blob)]=blob
    data=bytearray(65536)
    def words(a,*v):struct.pack_into('<'+'I'*len(v),data,a-DATA,*v)
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0)))
    words(R+8,0,0xFFFFFFFF,0);words(R+0x1C,13,M)
    words(M,T,GOAL);words(M+0x34,1,COST);words(M+0x20,DATA+0x4000,DATA+0x4010)
    for off,value in ((0x68,3),(0x70,4),(0x74,4),(0x78,4),(0x80,POLYS),(0x88,VERTICES),(0x8C,INDICES),(0x90,NEIGHBORS)):words(T+off,value)
    words(COST,0,VECTOR,VECTOR+8,VECTOR+8);words(VECTOR,RECORD,RECORD+4);words(RECORD,0x3F800000,0x40000000)
    words(FRAME,START,R,0,STACK-4,0,0,R)
    words(STACK+8,MODULE+0x481F3);words(STACK+0x28,MODULE+0x46D26);words(STACK+0x60,MODULE+0xB43C8)
    words(START+0x10,0);words(START+0x20,*xyz[:3]);words(GOAL+0x10,2);words(GOAL+0x20,*xyz[3:]);words(POLYS+40,3)
    initial_data=out/'data.bin';initial_image=out/'payload.bin';initial_data.write_bytes(data);initial_image.write_bytes(image)
    child=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(initial_image),str(initial_data),str(HERE.parents[2]/'releases/published/V022/AIDLL.dll')],
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    reader=None;ticket=3;cases={}
    def reply():
        line=child.stdout.readline()
        if not line:raise RuntimeError('private host exited '+str(child.poll())+': '+child.stderr.read())
        return json.loads(line)
    def cmd(s):child.stdin.write(s+'\n');child.stdin.flush();return reply()
    def setword(a,v):cmd(f'SET {a} {v}')
    def reset(name,im=image):
        f=out/(name+'-image.bin');f.write_bytes(im);cmd('IMAGE '+str(f));cmd('LOAD '+str(initial_data))
    def ready():
        nonlocal ticket
        current=ticket;ticket+=2;cmd(f'READY {current}');return current
    def advance(label,native=0,raw=1):
        r=cmd('ADVANCE');assert r['native_calls']==native and r['raw']==raw,(label,r)
        assert all(r[n] for n in ('gp_preserved','fp_preserved','fs_preserved','esp_preserved')),(label,r)
        cases[label]=dict(result=r,header=hold_state.read_header(reader,BASE));return r
    def held(seq):
        r=dict(resource=R,owner=13,manager=M,ready_event=dict(tid=meta['tid'],sequence=seq))
        return hold_state.read_state(reader,BASE,r)['held']
    def success_packet(seq):
        expected={}
        for address,size in ((POLYS,60),(VERTICES,48),(INDICES,16),(NEIGHBORS,16),(T+0x68,4),(T+0x70,12),(T+0x80,4),(T+0x88,12),(START+0x10,4),(START+0x20,12),(GOAL+0x10,4),(GOAL+0x20,12)):
            expected.update({address+i:word(data,address-DATA+i) for i in range(0,size,4)})
        p=bytearray(65536);values=dict(state=1,cookie=seq,resource=R,tid=meta['tid'],ready_sequence=seq,owner=13,
            manager=M,tree=T,cost_object=COST,polygon_count=3,polygon_pointer=POLYS,neighbor_pointer=NEIGHBORS,
            node_count=2,word_count=len(expected),cost_count=2,flag34=1,result_node=BASE+payload.SLOTS+0x442C,
            cost_begin=VECTOR,cost_end=VECTOR+8,start_pointer=START,goal_pointer=GOAL,start=0,goal=2)
        stream=mailbox.encode_checks(expected);values['check_bytes']=len(stream)
        for key,value in values.items():put(p,mailbox.FIELDS[key],value)
        p[0x100:0x100+len(stream)]=stream
        for i,(pointer,bits) in enumerate(((RECORD,0x3F800000),(RECORD+4,0x40000000))):struct.pack_into('<2I',p,0x4100+8*i,pointer,bits)
        struct.pack_into('<8I',p,0xD040,3,4,4,4,POLYS,VERTICES,INDICES,NEIGHBORS)
        put(p,payload._LAYOUT['COST_EXPECTED_CAPACITY'],VECTOR+8)
        for i,poly in enumerate((0,2)):
            previous=BASE+payload.SLOTS+0x4400 if i else 0
            struct.pack_into('<11I',p,0x4400+i*44,0,0,previous,previous,poly,0x3F800000,0x40000000,i,*xyz[i*3:i*3+3])
        return p
    def terminal_packet(seq):
        p=bytearray(65536);values=dict(state=1,cookie=seq,resource=R,tid=meta['tid'],ready_sequence=seq,owner=13,
            manager=M,tree=T,cost_object=COST,polygon_count=3,polygon_pointer=POLYS,node_count=0,result_node=0,
            flag34=1,config2c=0,config30=0,cost_begin=VECTOR,cost_end=VECTOR+8,cost_count=2,
            start_pointer=START,goal_pointer=GOAL,start=0,goal=2,terminal_tag=payload.TERMINAL_MAGIC,
            terminal_protocol=payload.TERMINAL_VERSION,goal_material=0,goal_cost_bits=0xBF800000,
            goal_cost_record=RECORD,terminal_goal_row=POLYS+40)
        for key,value in values.items():put(p,terminal.FIELDS[key],value)
        struct.pack_into('<6I',p,0x64,*xyz);return p
    def publish(p,label):
        f=out/(label+'.bin');f.write_bytes(p);cmd('PACKET '+str(f))
    try:
        meta=reply();reader=Reader(meta['pid'])
        for mode in range(6):
            reset('fp_'+str(mode));cmd(f'FP {mode}');seq=ready();assert held(seq)
            for n in range(3):advance(f'delayed_reply_fp{mode}_{n}')
            assert word(reader.read(R+0x10,4))==0 and word(reader.read(R+0x44,4))==0xEAD0C0DE
            publish(success_packet(seq),'found_fp'+str(mode));advance('found_adoption_fp'+str(mode),raw=2)
            assert not held(seq)
            proof=reader.read(BASE+payload.SLOTS,65536);assert word(proof,0xCC)==1
            assert word(proof,payload.FIELDS['complete'])==word(proof,payload.COST_FIELDS['complete'])==1
            (out/f'found_fp{mode}-proof.bin').write_bytes(proof)
        reset('negative');seq=ready();setword(RECORD,0xBF800000);advance('negative_waits_before_reply')
        publish(terminal_packet(seq),'negative');advance('negative_adoption',raw=3);assert not held(seq)
        cmd('RELEASE 12');assert word(reader.read(BASE+payload.SLOTS,4))==3
        cmd('RELEASE 13');proof=reader.read(BASE+payload.SLOTS,65536);assert word(proof,0)==4 and word(proof,0xDC)==1
        (out/'negative-release-proof.bin').write_bytes(proof);cases['negative_matched_release']=True
        reset('cancel');seq=ready();cmd('RELEASE 12');assert held(seq)
        cmd('RELEASE 13');assert not held(seq);cases['wrong_owner_preserves_matched_cancel_clears']=True
        for name,offset,value in (('caller1',8,MODULE+0x481F4),('caller2',0x28,MODULE+0x46D27),('caller3',0x60,MODULE+0xB43C9)):
            reset(name);setword(STACK+offset,value);seq=ready();assert not held(seq);advance(name,native=1)
        for name,address,value in (('unowned_tree',T+0x80,POLYS+4),('finite_iterations',R+8,100),('finite_depth',R+12,100)):
            reset(name);setword(address,value);seq=ready();assert not held(seq);advance(name,native=1)
        reset('ready_stop');cmd('STOP 1');seq=ready();assert not held(seq);cases['no_new_hold_after_stop']=True
        for name,address,value,reason in (('changed_owner',R+0x1C,14,1),('changed_manager',R+0x20,M+4,1),
            ('changed_iteration',R+0x10,1,3),('changed_limits',R+8,1,7),('changed_depth',R+12,1,7),
            ('changed_map',T+0x80,POLYS+4,6)):
            reset(name);seq=ready();setword(address,value);advance(name,raw=1)
            h=hold_state.read_header(reader,BASE);assert h['fault']==1 and h['fault_reason']==reason,(name,h)
        reset('unexpected_raw');seq=ready();setword(R,2);advance('unexpected_raw',raw=2)
        assert hold_state.read_header(reader,BASE)['fault_reason']==2
        reset('changed_generation');seq=ready();cmd('GENCLEAR');advance('changed_generation');assert hold_state.read_header(reader,BASE)['fault_reason']==1
        for name,address,value,reason in (('reply_after_iteration_changed',R+0x10,1,3),('reply_after_limits_changed',R+8,100,7)):
            reset(name);seq=ready();publish(success_packet(seq),name);setword(address,value);advance(name)
            assert word(reader.read(R+0x44,4))==0xEAD0C0DE and hold_state.read_header(reader,BASE)['fault_reason']==reason
        for name,kind,address,value,reason in (
            ('final_success_iteration','success',R+0x10,1,3),('final_success_limits','success',R+8,1,7),
            ('final_terminal_limits','terminal',R+12,1,7)):
            # This saved private image changes one owner value immediately
            # before the complete final held verifier, after the earlier
            # original owner readset/cost/GEN gates. It is never deployed.
            off=payload.ADOPT_HELPER if kind=='success' else payload.TERMINAL_HELPER
            c=payload.Code(off)
            if kind=='success':payload.owner_success_adopt(c,BASE)
            else:payload.terminal_adopt(c,BASE,MODULE)
            entry=c.labels['hold_'+kind+'_final_entry']
            seam=bytearray(image);saved=bytes(seam[entry:entry+8]);assert saved[:3]==bytes.fromhex('6089db')
            t=payload.Code(0x1400);t.emit('9c60c705');t.u32(address);t.u32(value);t.emit('619d');t.data.extend(saved);t.branch('e9',BASE+entry+8)
            code=t.finish(BASE);seam[0x1400:0x1400+len(code)]=code;seam[entry:entry+8]=b'\xe9'+struct.pack('<I',(0x1400-entry-5)&0xFFFFFFFF)+bytes.fromhex('909090')
            reset(name,seam);seq=ready()
            if kind=='terminal':setword(RECORD,0xBF800000);publish(terminal_packet(seq),name)
            else:publish(success_packet(seq),name)
            advance(name);proof=reader.read(BASE+payload.SLOTS,65536)
            assert word(proof,0)==5 and not word(proof,0xCC) and hold_state.read_header(reader,BASE)['fault_reason']==reason
            assert word(reader.read(R+0x44,4))==0xEAD0C0DE
            (out/(name+'-proof.bin')).write_bytes(proof)
        reset('reuse');oldseq=ready();old=success_packet(oldseq);newseq=ready();assert held(newseq)
        publish(old,'reuse-old');advance('old_reply_rejected_no_fallback');assert word(reader.read(BASE+payload.SLOTS,4))==5
        assert held(newseq);cases['generation_reuse_old_reply_rejected']=True
        # A forced branch is limited to this saved fixture image. The complete
        # real no-FXSAVE path, pending helper and original FSTP are executed.
        nofx=bytearray(image);pattern=bytes.fromhex('8d8424e0fdffff643b0508000000');start=nofx.index(pattern,0x4000,0x5000)+len(pattern)
        assert nofx[start:start+2]==bytes.fromhex('0f82');target=start+6+struct.unpack_from('<i',nofx,start+2)[0]
        nofx[start:start+6]=b'\xe9'+struct.pack('<I',(target-start-5)&0xFFFFFFFF)+b'\x90'
        reset('held_nofx',nofx);seq=ready();advance('held_nofx');h=hold_state.read_header(reader,BASE);assert h['fault_reason']==4 and h['skip_count']==1
        # Real x86 owner-thread return: generation tombstone and late results.
        return_packets={}
        def return_packet(seq):
            if seq not in return_packets:
                registration=hold_state.read_state(reader,BASE,dict(resource=R,owner=13,manager=M,ready_event=dict(tid=meta['tid'],sequence=seq)))
                request=dict(request_id=seq,generation=1,resource=R,start=0,goal=2,async_held=True,
                    ready_event=dict(tid=meta['tid'],sequence=seq),input_event=dict(w1=13,w2=M),pending_registration=registration)
                answer=dict(status='disconnected',request_id=seq,generation=1,start=0,goal=2,polygon_path=[],portal_steps=[])
                return_packets[seq]=return_mailbox.pack(request,answer)
                for bad in (dict(answer,status='negative_goal'),dict(answer,polygon_path=[0,2]),dict(answer,request_id=seq+1)):
                    try:return_mailbox.pack(request,bad)
                    except ValueError:pass
                    else:raise AssertionError('unsafe native return packet accepted')
            return bytearray(return_packets[seq])
        def receipt(reason):
            q=reader.read(BASE+payload.SLOTS,65536)
            assert word(q)==5 and word(q,0x9C)==reason,(word(q),word(q,0x9C))
            return_mailbox.verify_header(q[:256],return_packet(seq))
            return q
        def generation_state():return word(reader.read(BASE+0xB000+28,4))
        for mode in range(6):
            reset('return_fp'+str(mode));cmd(f'FP {mode}');seq=ready()
            publish(return_packet(seq),'return_fp'+str(mode));advance('return_fp'+str(mode),native=1)
            receipt(payload._RETURN['ACCEPTED']);assert generation_state()==2 and not held(seq)
            publish(return_packet(seq),'duplicate_fp'+str(mode));advance('duplicate_fp'+str(mode),native=1)
            receipt(payload._RETURN['DUPLICATE']);assert generation_state()==2
            publish(success_packet(seq),'late_success_fp'+str(mode));advance('late_success_fp'+str(mode),native=1)
            assert word(reader.read(BASE+payload.SLOTS,4))==5 and generation_state()==2
            setword(RECORD,0xBF800000);publish(terminal_packet(seq),'late_terminal_fp'+str(mode));advance('late_terminal_fp'+str(mode),native=1)
            assert word(reader.read(BASE+payload.SLOTS,4))==5 and generation_state()==2
            assert word(reader.read(R+0x44,4))==0xEAD0C0DE
        reset('return_cancel');seq=ready();publish(return_packet(seq),'return_cancel');cmd('RELEASE 13')
        advance('return_cancel',native=1);assert word(reader.read(BASE+0xB000+8,4))==0
        reset('return_reuse');oldseq=ready();old=return_packet(oldseq);newseq=ready()
        publish(old,'return_reuse');advance('return_reuse');assert held(newseq) and generation_state()==1
        reset('return_then_reuse');oldseq=ready();old=return_packet(oldseq);publish(old,'return_before_reuse');advance('return_before_reuse',native=1)
        newseq=ready();publish(old,'return_after_reuse');advance('return_after_reuse');assert held(newseq) and generation_state()==1
        reset('return_stop');seq=ready();publish(return_packet(seq),'return_stop');cmd('STOP 1')
        advance('return_stop');receipt(payload._RETURN['REJECTED']);assert held(seq) and generation_state()==1
        for label,off,value in (('wrong_owner',20,14),('wrong_start',0x54,START+4),('wrong_goal',0x58,GOAL+4),('wrong_manager',24,M+4),('wrong_version',0xC8,2)):
            reset('return_'+label);seq=ready();q=return_packet(seq);put(q,off,value);publish(q,'return_'+label)
            advance('return_'+label);q=reader.read(BASE+payload.SLOTS,65536);assert word(q)==5 and word(q,0x9C) in (payload._RETURN['REJECTED'],11);assert held(seq) and generation_state()==1
        reset('release_before_return');seq=ready();q=return_packet(seq);cmd('RELEASE 13');publish(q,'release_before_return')
        advance('release_before_return',native=1);assert word(reader.read(BASE+0xB000+8,4))==0
        assert word(reader.read(BASE+payload.SLOTS,4))==5
        reset('return_then_cancel');seq=ready();q=return_packet(seq);publish(q,'return_then_cancel');advance('return_then_cancel',native=1)
        cmd('RELEASE 13');publish(q,'return_after_cancel');advance('return_after_cancel',native=1)
        assert word(reader.read(BASE+0xB000+8,4))==0 and word(reader.read(BASE+payload.SLOTS,4))==5
        reset('full_stop_before_return');seq=ready();q=return_packet(seq);publish(q,'full_stop_before_return');cmd('STOP 2')
        advance('full_stop_before_return',native=1);assert generation_state()==1
        # During global owner STOP the whole logger is disabled; no per-request
        # receipt can be invented. Existing owner drain/pin cleanup owns it.
        assert word(reader.read(BASE+payload.SLOTS,4))==2
        reset('wrong_thread_return');seq=ready();q=return_packet(seq);put(q,12,meta['tid']+1);publish(q,'wrong_thread_return')
        advance('wrong_thread_return');assert held(seq) and generation_state()==1
        assert word(reader.read(BASE+payload.SLOTS,4))==5 # stale GEN is swept
        reset('return_no_fx',nofx);seq=ready();publish(return_packet(seq),'return_no_fx');advance('return_no_fx')
        assert generation_state()==1 and held(seq) and hold_state.read_header(reader,BASE)['fault_reason']==4
        reset('return_after_success');seq=ready();publish(success_packet(seq),'adopt_before_return');advance('adopt_before_return',raw=2)
        # Model the publisher exclusivity rule: a state3 adopted slot cannot be
        # replaced, so a return command must not be published for this resource.
        assert word(reader.read(BASE+payload.SLOTS,4))==3
        cases['already_adopted_publish_requires_existing_owner_guard']=True
        # Protocol helpers must distinguish empty allocation from bad metadata.
        class Empty:
            def read(self,a,n):return bytes(n)
        assert not hold_state.read_header(Empty(),BASE)['installed']
        result=dict(passed=True,identity=qualification.identity(),cases=cases,case_count=len(cases),
            scope='DIAGNOSTIC ONLY; no publisher integration or game validation. Private x86 complete local advance logger plus unchanged success/negative owner verifiers; native search/consumer are bounded fixture continuations, not game/FPS acceptance.')
        (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
        print(json.dumps(dict(passed=True,case_count=len(cases),out=str(out))))
    finally:
        if reader:reader.close()
        if child.poll() is None:
            try:cmd('QUIT');child.wait(timeout=5)
            except BaseException:child.terminate();child.wait(timeout=5)

if __name__=='__main__':main()
