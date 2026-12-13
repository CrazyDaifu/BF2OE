"""Focused real x86 mapping / x64 named-mutex tests; no game or owner replay."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import threading
import time
import publisher_connection as publisher
import qualification

HERE=Path(__file__).resolve().parent
mapping=publisher.shared
ACTIVE_SLOT_SIZE=0x10000

def packet(cookie,resource,body=b'input',slot_size=None):
    size=ACTIVE_SLOT_SIZE if slot_size is None else slot_size
    raw=bytearray(size);struct.pack_into('<3I',raw,0,1,cookie,resource)
    raw[0x100:0x100+len(body)]=body;raw[-32:]=bytes(range(32));return bytes(raw)

def state(raw,value):
    raw=bytearray(raw);struct.pack_into('<I',raw,0,value);return bytes(raw)

def pub(slot,cookie,resource=None,slot_size=None):
    return dict(op=1,slot=slot,cookie=cookie,packet=packet(cookie,resource or cookie+100000,slot_size=slot_size))

class Target:
    def __init__(self,variant=26):
        self.process=subprocess.Popen([str(HERE/'fixture_mapping.exe'),str(variant)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
            text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        self.allocation=json.loads(self.process.stdout.readline());self.variant=variant;self.slot_size=mapping.slot_size(variant)
        self.view=mapping.SharedView(self.allocation,write=True)
        assert self.allocation['allocation_base']>=0x80000000
        assert self.view.address!=self.allocation['allocation_base']-4096
        self.temporary=tempfile.TemporaryDirectory(prefix='shared-batch-lock-');self.counter=0;self.terminated=False
    def command(self,text):
        self.process.stdin.write(text+'\n');self.process.stdin.flush();return self.process.stdout.readline().strip()
    def load(self,slot,raw):
        self.counter+=1;p=Path(self.temporary.name)/f'{self.counter}.bin';p.write_bytes(raw)
        assert self.command(f'LOAD {slot} "{p.as_posix()}"')=='DONE'
    def check(self,slot,raw):assert self.view.read(self.address(slot),self.slot_size)==raw
    def address(self,slot=0):return self.view.base+0x410000+slot*self.slot_size
    def control(self,offset,value):assert self.command(f'CONTROL {offset} {value}')=='DONE'
    def close(self):
        if self.process.poll() is None:_,error=self.process.communicate('EXIT\n',timeout=4)
        else:error=self.process.stderr.read()
        assert self.process.returncode==0 or self.terminated,(self.process.returncode,error)
        self.view.close();self.temporary.cleanup()

def external_probe(name):
    """Probe from a distinct OS thread, because named mutexes are recursive."""
    result=[]
    def work():
        handle=mapping.kernel.CreateMutexW(None,False,name)
        assert handle
        status=mapping.kernel.WaitForSingleObject(handle,0);result.append(status)
        if status in (0,0x80):assert mapping.kernel.ReleaseMutex(handle)
        assert mapping.kernel.CloseHandle(handle)
    thread=threading.Thread(target=work);thread.start();thread.join(2);assert not thread.is_alive()
    assert len(result)==1
    return result[0]

def lock_delta(after,before):
    return {k:after[k]-before[k] for k in after if k.startswith('operation_mutex_')}

def batch_test(variant,out):
    global ACTIVE_SLOT_SIZE
    previous_slot_size=ACTIVE_SLOT_SIZE;ACTIVE_SLOT_SIZE=mapping.slot_size(variant)
    t=Target(variant);c=None;checks=[];deltas=[]
    try:
        c=publisher.Connection(t.allocation,out/f'lane-{variant}',variant=variant)
        assert c.metrics['operation_mutex_handles_created']==1
        assert c.metrics['operation_mutex_acquired']==c.metrics['operation_mutex_released']==1
        handle=c.operation_lock.handle
        try:publisher.Connection(t.allocation,out/f'duplicate-{variant}',variant=variant)
        except RuntimeError as exc:assert 'another publisher' in str(exc)
        else:raise AssertionError('duplicate publisher accepted')
        checks.append('exclusive_mapping_publisher_lease_preserved')
        # Complete envelope validation remains outside the lock and executes nothing.
        before=dict(c.metrics)
        try:c.call_many([pub(0,1),dict(op=1,slot=1,cookie=2,packet=b'bad')])
        except ValueError:pass
        else:raise AssertionError('malformed batch accepted')
        assert c.metrics==before;checks.append('malformed_batch_no_wait_or_execution')
        c.call_many([pub(i,100+i) for i in range(8)])
        for i in range(8):
            raw=bytearray(state(packet(100+i,100100+i),4))
            # Full proof must retain every page, including unknown reserved tail.
            for page in range(16):raw[page*4096+0x220]^=(i+1)
            t.load(i,bytes(raw))
        expected=[t.view.read(t.address(i),t.slot_size) for i in range(8)]
        operations=[]
        for i in range(8):operations.extend([dict(op=2,slot=i,cookie=100+i),pub(i,200+i)])
        before=dict(c.metrics);responses=c.call_many(operations);delta=lock_delta(c.metrics,before)
        assert delta['operation_mutex_wait_calls']==delta['operation_mutex_acquired']==delta['operation_mutex_released']==1
        assert delta['operation_mutex_create_calls']==delta['operation_mutex_close_calls']==0
        assert len(responses)==16 and [r['index'] for r in responses]==list(range(16))
        for i in range(8):
            assert responses[2*i]['proof']==expected[i]
            assert responses[2*i]['copy_io']['proof_copy_bytes']==t.slot_size
            t.check(i,state(packet(200+i,100200+i),2))
        deltas.append(dict(operation_count=16,mutex=delta));checks.append('sixteen_ordered_ops_one_lock_full_actual_proofs_and_sparse_exact_targets')
        for i in range(8):t.load(i,state(packet(200+i,100200+i),4))
        c.call_many([dict(op=2,slot=i,cookie=200+i) for i in range(8)])
        # Keep lock held between native operations; a distinct thread must not enter.
        original=publisher.operation;probes=[]
        def intercept(*args):
            original(*args)
            probes.append(external_probe(c.lock_name))
        publisher.operation=intercept
        try:
            before=dict(c.metrics)
            responses=c.call_many([pub(0,300,777),pub(1,301,777),pub(2,302,778)],raise_on_error=False)
        finally:publisher.operation=original
        assert [r['ok'] for r in responses]==[True,False,True]
        assert probes==[0x102]*3 and external_probe(c.lock_name)==0
        assert c.metrics['operation_mutex_acquired']-before['operation_mutex_acquired']==1
        assert c.operation_lock.handle==handle
        checks.append('same_named_mutex_excludes_other_thread_across_semantic_refusal_and_following_success')
        for slot,cookie,resource in ((0,300,777),(2,302,778)):
            t.load(slot,state(packet(cookie,resource),4));c.call(2,slot,cookie)
        # Mutating metadata between actual DLL calls proves fresh per-op identity gates.
        original=publisher.operation;count=0
        def mutate_nonce(*args):
            nonlocal count
            count+=1
            if count==2:
                args=list(args);args[4]+=1
            original(*args)
        publisher.operation=mutate_nonce
        try:responses=c.call_many([pub(0,400),pub(1,401),pub(2,402)],raise_on_error=False)
        finally:publisher.operation=original
        assert count==3 and [r['ok'] for r in responses]==[True,False,True]
        assert responses[1]['shared_io']['write_calls']==0
        assert t.view.word(t.address(1))==0
        checks.append('each_op_rechecks_native_nonce_and_preserves_zero_write_refusal')
        try:c.call(1,1,450,packet(450,100400))
        except publisher.BatchOperationError as exc:
            assert exc.failed_indexes==(0,) and not exc.responses[0]['ok']
        else:raise AssertionError('semantic rejection not surfaced')
        assert not c.broken and external_probe(c.lock_name)==0
        checks.append('raised_semantic_rejection_releases_mutex_and_connection_remains_usable')
        for slot,cookie in ((0,400),(2,402)):
            t.load(slot,state(packet(cookie,cookie+100000),4));c.call(2,slot,cookie)
        c.call(4);t.control(0x4C,1)
        bad=c.call(1,0,500,packet(500,100500),allow_stop_rejection=True)
        assert not bad['ok'] and bad['shared_io']['write_calls']==0
        c.finish();assert t.view.word(t.view.base+0x48)==0
        assert c.metrics['operation_mutex_handles_created']==c.metrics['operation_mutex_handles_closed']==1
        assert c.metrics['operation_mutex_acquired']==c.metrics['operation_mutex_released']==c.metrics['batches']+1
        assert mapping.kernel.WaitForSingleObject(handle,0)==0xFFFFFFFF and C.get_last_error()==6
        assert external_probe(c.lock_name)==0
        old=dict(c.metrics);c=None;checks.append('STOP_DONE_PIN_and_single_handle_close')
        t.control(0x48,1);t.control(0x4C,0);t.control(0x54,0)
        c=publisher.Connection(t.allocation,out/f'fresh-{variant}',variant=variant)
        assert c.metrics['operation_mutex_handles_created']==1 and not c._shadows
        c.finish();c=None;checks.append('fresh_connection_owns_new_handle_and_no_shadow')
        return dict(passed=True,variant=variant,boundaries=checks,batch_deltas=deltas,metrics=old)
    finally:
        if c is not None and not c.closed:c.abort_transport()
        t.close()
        ACTIVE_SLOT_SIZE=previous_slot_size

def contention_test(out,timeout=False):
    t=Target();c=None;release=threading.Event();held=threading.Event();errors=[]
    thread=None
    try:
        c=publisher.Connection(t.allocation,out/('timeout' if timeout else 'contention'),variant=26)
        def holder():
            try:
                with mapping.NamedMutex(c.lock_name):held.set();assert release.wait(3)
            except BaseException as exc:errors.append(repr(exc));held.set()
        thread=threading.Thread(target=holder);thread.start();assert held.wait(2) and not errors
        if timeout:
            c.operation_lock.timeout=20
            try:c.call_many([pub(0,600),pub(1,601)])
            except publisher.BatchTransportError as exc:assert exc.responses==() and exc.unknown_from==0
            else:raise AssertionError('lock timeout accepted')
            assert c.broken and c.metrics['operation_mutex_timeouts']==1
            assert t.view.word(t.address())==0 and t.view.word(t.view.base+0x48)==1
        else:
            started=threading.Event();done=threading.Event();result=[]
            def caller():
                started.set()
                try:result.extend(c.call_many([pub(0,600),pub(1,601)]))
                except BaseException as exc:errors.append(repr(exc))
                finally:done.set()
            call_thread=threading.Thread(target=caller);before=dict(c.metrics);call_thread.start()
            assert started.wait(2) and not done.wait(.05) and t.view.word(t.address())==0
            release.set();call_thread.join(3);assert done.is_set() and not errors and len(result)==2
            assert c.metrics['operation_mutex_acquired']-before['operation_mutex_acquired']==1
        release.set();thread.join(3);assert not thread.is_alive() and not errors
        assert external_probe(c.lock_name)==0
        c.abort_transport();metrics=dict(c.metrics);c=None
        assert metrics['operation_mutex_handles_created']==metrics['operation_mutex_handles_closed']==1
        return dict(passed=True,mode='timeout' if timeout else 'wait_then_batch',metrics=metrics)
    finally:
        release.set()
        if thread:thread.join(3)
        if c is not None and not c.closed:c.abort_transport()
        t.close()

def abandon_test(out):
    t=Target();c=None;handles=[];errors=[]
    try:
        c=publisher.Connection(t.allocation,out/'abandoned',variant=26)
        def abandon():
            try:
                h=mapping.kernel.CreateMutexW(None,False,c.lock_name);assert h
                handles.append(h);assert mapping.kernel.WaitForSingleObject(h,0)==0
                # Deliberately return without ReleaseMutex: actual OS thread death.
            except BaseException as exc:errors.append(repr(exc))
        th=threading.Thread(target=abandon);th.start();th.join(2);assert not th.is_alive() and not errors
        response=c.call(4);assert response['ok'] and c.metrics['operation_mutex_abandoned']==1
        for h in handles:assert mapping.kernel.CloseHandle(h)
        handles.clear();assert external_probe(c.lock_name)==0
        c.finish();metrics=dict(c.metrics);c=None
        return dict(passed=True,mode='actual_OS_thread_abandonment_reacquired_then_fresh_native_gate',metrics=metrics)
    finally:
        for h in handles:mapping.kernel.CloseHandle(h)
        if c is not None and not c.closed:c.abort_transport()
        t.close()

def partial_test(out,death=False):
    t=Target();c=None;protected=None;original=publisher.operation;native_calls=0
    k=C.WinDLL('kernel32',use_last_error=True)
    k.VirtualProtect.argtypes=[C.c_void_p,C.c_size_t,W.DWORD,C.POINTER(W.DWORD)];k.VirtualProtect.restype=W.BOOL
    try:
        c=publisher.Connection(t.allocation,out/('process-death' if death else 'proof-fault'),variant=26)
        if not death:
            t.load(1,state(packet(701,100701),4));pointer=c.view.pointer(t.address(1)+0xC000,4096);old=W.DWORD()
            assert k.VirtualProtect(pointer,4096,1,C.byref(old));protected=(pointer,old.value)
        def intercept(*args):
            nonlocal native_calls
            native_calls+=1;original(*args)
            if death and native_calls==1:
                t.terminated=True;t.process.terminate();t.process.wait(3)
        publisher.operation=intercept
        ops=[pub(0,700),pub(1,701),pub(2,702)] if death else [pub(0,700),dict(op=2,slot=1,cookie=701),pub(2,702)]
        before=dict(c.metrics)
        try:c.call_many(ops)
        except publisher.BatchTransportError as exc:caught=exc
        else:raise AssertionError('uncertain operation accepted')
        finally:publisher.operation=original
        if protected:
            oldp=W.DWORD();assert k.VirtualProtect(protected[0],4096,protected[1],C.byref(oldp));protected=None
        assert c.broken and caught.unknown_from==1 and len(caught.responses)==(1 if death else 2)
        assert native_calls==(1 if death else 2)
        assert t.view.word(t.address(0))==2 and t.view.word(t.address(2))==0 and t.view.word(t.view.base+0x48)==1
        if not death:
            assert t.view.word(t.address(1))==4 and caught.responses[-1]['copy_io']['fault_code']==0xC0000005
        assert external_probe(c.lock_name)==0
        assert c.metrics['operation_mutex_acquired']-before['operation_mutex_acquired']==1
        assert c.metrics['operation_mutex_released']-before['operation_mutex_released']==1
        c.abort_transport();metrics=dict(c.metrics);c=None
        assert metrics['operation_mutex_handles_created']==metrics['operation_mutex_handles_closed']==1
        return dict(passed=True,mode='actual_target_process_exit_between_ops' if death else 'actual_host_view_proof_read_AV',
            known_response_count=len(caught.responses),unknown_from=caught.unknown_from,native_calls=native_calls,
            later_op_not_executed=True,PIN_retained=True,metrics=metrics)
    finally:
        publisher.operation=original
        if protected:
            oldp=W.DWORD();assert k.VirtualProtect(protected[0],4096,protected[1],C.byref(oldp))
        if c is not None and not c.closed:c.abort_transport()
        t.close()

def constructor_test(out):
    t=Target();c=None
    try:
        t.control(0x48,0);c=publisher.Connection.__new__(publisher.Connection)
        try:c.__init__(t.allocation,out/'constructor-failure',variant=26)
        except RuntimeError as exc:assert 'not pinned' in str(exc)
        else:raise AssertionError('unqualified constructor accepted')
        assert c.closed and c.view is None and c.lease is None and c.operation_lock is None
        assert c.metrics['operation_mutex_handles_created']==c.metrics['operation_mutex_handles_closed']==1
        assert c.metrics['operation_mutex_acquired']==c.metrics['operation_mutex_released']==1
        failed=dict(c.metrics);t.control(0x48,1)
        c=publisher.Connection(t.allocation,out/'after-constructor-failure',variant=26);c.finish();c=None
        return dict(passed=True,mode='failed_attach_releases_operation_handle_and_publisher_lease',metrics=failed)
    finally:
        if c is not None and not c.closed:c.abort_transport()
        t.close()

if __name__=='__main__':
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=dict(passed=True,scope='ACTUAL_OWNED_X86_MAPPING_X64_BATCH_LOCK_NOT_GAME_OR_OWNER_ALGORITHM',
        identity=qualification.identity(),lanes=[batch_test(v,out) for v in (26,30)],
        contention=[contention_test(out),contention_test(out,True)],abandoned=abandon_test(out),
        partial=[partial_test(out),partial_test(out,True)],constructor=constructor_test(out),
        limitations=['One connection still has one synchronous caller; arbitrary concurrent close/call is outside this API.',
            'The named operation lock is not an engine lock and does not pause original-owner progress.',
            'Every operation still checks target liveness and native identity/control/state gates; full proof copy/validation remains.',
            'WAIT_ABANDONED reacquires exactly as the baseline did, then uses fresh gates; no repair or native-state rollback is implied.',
            'Kernel API counters establish fewer calls, not lower game CPU or higher FPS.'])
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(passed=True,identity=result['identity'],receipt=str(out/'RESULT.json'),scope=result['scope']),ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out),lanes=len(result['lanes']),focused_cases=8),ensure_ascii=False))
