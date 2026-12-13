"""Real x86 mapping / x64 publisher tests; no game or owner algorithm replay."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import time
import publisher_connection as publisher
import qualification

HERE=Path(__file__).resolve().parent
SOURCE=HERE.parents[2]/'temp/runs/ai-joint-snapshot-20261024/1792802104603451700/round-1/local'
mapping=publisher.shared

def packet(cookie,resource,*,body=b'input'):
    raw=bytearray(65536);struct.pack_into('<3I',raw,0,1,cookie,resource)
    raw[0x100:0x100+len(body)]=body;raw[0x4400:0x4420]=bytes(range(32));return bytes(raw)

def state(raw,value):
    result=bytearray(raw);struct.pack_into('<I',result,0,value);return bytes(result)

def saved_pairs():
    meta=json.loads((SOURCE/'PUBLISHER.json').read_text(encoding='utf-8-sig'))
    rows=meta['publications'];proof_index={p['request_id']:i for i,p in enumerate(meta['proofs'])}
    previous={};pairs=[]
    for i,row in enumerate(rows):
        if row['slot'] in previous:pairs.append((previous[row['slot']],(i,row)))
        previous[row['slot']]=(i,row)
    chosen=[]
    for a,b in (('found','found'),('negative_goal','found'),('found','negative_goal')):
        pair=next(p for p in pairs if p[0][1]['kind']==a and p[1][1]['kind']==b)
        if pair not in chosen:chosen.append(pair)
    longest=max(pairs,key=lambda p:p[0][1]['node_count'])
    if longest not in chosen:chosen.append(longest)
    result=[]
    with (SOURCE/'PACKETS.bin').open('rb') as pf,(SOURCE/'PROOFS.bin').open('rb') as ff:
        def read(file,index,rid):
            file.seek(index*65552);header=file.read(16);raw=file.read(65536)
            assert struct.unpack('<IIQ',header)[2]==rid and len(raw)==65536
            return raw
        for (i,a),(j,b) in chosen:
            old=read(pf,i,a['request_id']);proof=read(ff,proof_index[a['request_id']],a['request_id']);new=read(pf,j,b['request_id'])
            result.append(dict(previous=a['request_id'],next=b['request_id'],kind=a['kind']+'->'+b['kind'],
                old_nodes=a['node_count'],new_nodes=b['node_count'],packet=old,proof=proof,next_packet=new))
    return result

class Target:
    def __init__(self,variant):
        self.process=subprocess.Popen([str(HERE/'fixture_mapping.exe'),str(variant)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
            text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        self.allocation=json.loads(self.process.stdout.readline());self.variant=variant
        self.view=mapping.SharedView(self.allocation,write=True)
        assert self.allocation['allocation_base']>=0x80000000 and self.view.address!=self.allocation['allocation_base']-4096
        self.temporary=tempfile.TemporaryDirectory(prefix='shared-slices-');self.counter=0
    def command(self,text):
        self.process.stdin.write(text+'\n');self.process.stdin.flush();return self.process.stdout.readline().strip()
    def file_command(self,command,slot,raw):
        self.counter+=1;p=Path(self.temporary.name)/f'{self.counter}.bin';p.write_bytes(raw)
        result=self.command(f'{command} {slot} "{p.as_posix()}"')
        assert result==('EQUAL' if command=='CHECK' else 'DONE'),result
    def load(self,slot,raw):self.file_command('LOAD',slot,raw)
    def check(self,slot,raw):self.file_command('CHECK',slot,raw)
    def word(self,slot,offset,value):assert self.command(f'WORD {slot} {offset} {value}')=='DONE'
    def control(self,offset,value):assert self.command(f'CONTROL {offset} {value}')=='DONE'
    def address(self,slot=0):return self.view.base+0x410000+slot*65536
    def close(self):
        if self.process.poll() is None:_,error=self.process.communicate('EXIT\n',timeout=4)
        else:error=self.process.stderr.read()
        assert self.process.returncode==0,(self.process.returncode,error)
        self.view.close();self.temporary.cleanup()

def call_publish(connection,raw,slot=0):return connection.call(1,slot,struct.unpack_from('<I',raw,4)[0],raw)
def retire(target,connection,raw,slot=0):
    proof=state(raw,4);target.load(slot,proof);result=connection.call(2,slot,struct.unpack_from('<I',raw,4)[0])
    assert result['proof']==proof and result['copy_io']['proof_copy_bytes']==65536
    return proof

def lane_test(variant,out,pairs):
    t=Target(variant);c=None;boundaries=[];pair_results=[]
    try:
        c=publisher.Connection(t.allocation,out/f'lane-{variant}',variant=variant)
        try:publisher.Connection(t.allocation,out/f'duplicate-{variant}',variant=variant)
        except RuntimeError as exc:assert 'another publisher' in str(exc)
        else:raise AssertionError('duplicate publisher accepted')
        boundaries.append('same_mapping_duplicate_publisher_rejected')
        dirty=bytearray(b'\xA5'*65536);struct.pack_into('<I',dirty,0,0);t.load(0,dirty)
        first=packet(10001,90001);result=call_publish(c,first)
        assert result['copy_io']['full_publish'] and result['copy_io']['packet_copy_bytes']==65532
        t.check(0,state(first,2));boundaries.append('cold_dirty_full_slot_exact')
        # All 16 pages, including unknown reserved tail bytes, are really read.
        actual=bytearray(state(first,4))
        for page in range(16):actual[page*4096+0x220]^=0x7F
        t.load(0,bytes(actual));harvest=c.call(2,0,10001)
        assert harvest['proof']==bytes(actual) and harvest['copy_io']['proof_copy_bytes']==65536
        boundaries.append('full_proof_keeps_every_page_header_checks_nodes_ORS1_terminal_and_unknown_tail')
        second=packet(10002,90002)
        replies=c.call_many([dict(op=1,slot=0,cookie=10002,packet=second)])
        t.check(0,state(second,2));assert replies[0]['copy_io']['copied_pages']==16
        retire(t,c,second);boundaries.append('all_pages_changed_uses_full_copy_and_clears_old_actuals')
        if variant==26:
            for item in pairs:
                old,proof,new=(item[k] for k in ('packet','proof','next_packet'))
                call_publish(c,old);t.check(0,state(old,2));t.load(0,proof)
                cookie=struct.unpack_from('<I',old,4)[0]
                replies=c.call_many([dict(op=2,slot=0,cookie=cookie),dict(op=1,slot=0,cookie=struct.unpack_from('<I',new,4)[0],packet=new)])
                assert replies[0]['proof']==proof;t.check(0,state(new,2))
                previous=state(proof,0);expected_pages=[p for p in range(16) if previous[p*4096+(4 if p==0 else 0):(p+1)*4096]!=new[p*4096+(4 if p==0 else 0):(p+1)*4096]]
                expected_bytes=sum(4096-(4 if p==0 else 0) for p in expected_pages)
                io=replies[1]['copy_io'];assert io['shadow_hit'] and io['copied_pages']==len(expected_pages) and io['packet_copy_bytes']==expected_bytes
                pair_results.append(dict(previous=item['previous'],next=item['next'],kind=item['kind'],old_nodes=item['old_nodes'],new_nodes=item['new_nodes'],dirty_pages=expected_pages,
                    actual_payload_write_bytes=io['packet_copy_bytes'],original_payload_bytes=65532,full_target_bytes_equal=True,full_proof_equal=True))
                retire(t,c,new)
            boundaries.append('saved_game_same_slot_found_terminal_and_long_path_pairs_exact')
        # The shadow came from full actual proof, adjusted only recycle state.
        raw=packet(11001,91001);result=call_publish(c,raw);t.check(0,state(raw,2));retire(t,c,raw)
        t.word(0,4,123456);new=packet(11002,91002);result=call_publish(c,new)
        assert result['copy_io']['shadow_rejected'] and result['copy_io']['full_publish'];t.check(0,state(new,2));retire(t,c,new)
        boundaries.append('changed_empty_cookie_invalidates_shadow_and_forces_full_copy')
        t.word(0,0xF0,0xABCDEF01);new=packet(11003,91003);result=call_publish(c,new)
        assert result['copy_io']['shadow_rejected'] and result['copy_io']['full_publish'];t.check(0,state(new,2));retire(t,c,new)
        boundaries.append('changed_empty_header_invalidates_shadow_and_forces_full_copy')
        replies=c.call_many([dict(op=1,slot=0,cookie=12001,packet=packet(12001,92001)),
            dict(op=1,slot=1,cookie=12002,packet=packet(12002,92001)),dict(op=1,slot=2,cookie=12003,packet=packet(12003,92003))],raise_on_error=False)
        assert [x['ok'] for x in replies]==[True,False,True]
        retire(t,c,packet(12001,92001),0);retire(t,c,packet(12003,92003),2)
        boundaries.append('semantic_refusal_preserves_ordered_prefix_and_following_success')
        before=dict(c.metrics)
        try:c.call_many([dict(op=1,slot=0,cookie=13001,packet=packet(13001,93001)),dict(op=1,slot=1,cookie=13002,packet=b'short')])
        except ValueError:pass
        else:raise AssertionError('malformed envelope accepted')
        assert c.metrics==before and t.view.word(t.address())==0
        boundaries.append('malformed_batch_executes_nothing')
        # Mapping identity is still checked on every operation, not only attach.
        c.view.nonce+=1;bad=c.call_many([dict(op=1,slot=0,cookie=14001,packet=packet(14001,94001))],raise_on_error=False)[0];c.view.nonce-=1
        assert not bad['ok'] and bad['shared_io']['write_calls']==0 and not c._shadows
        boundaries.append('changed_mapping_nonce_refuses_zero_write_and_discards_all_shadows')
        c.call(4);t.control(0x4C,1)
        bad=c.call(1,0,15001,packet(15001,95001),allow_stop_rejection=True)
        assert not bad['ok'] and bad['state_changed'] is False and bad['shared_io']['write_calls']==0
        c.finish();assert t.view.word(t.view.base+0x48)==0
        old_metrics=dict(c.metrics);c=None;boundaries.append('fresh_STOP_zero_write_PIN_DONE_preserved')
        # A new Connection never inherits the preceding publisher's shadows.
        t.control(0x48,1);t.control(0x4C,0);t.control(0x54,0)
        c=publisher.Connection(t.allocation,out/f'new-connection-{variant}',variant=variant)
        new=packet(16001,96001);result=call_publish(c,new)
        assert result['copy_io']['full_publish'] and not result['copy_io']['shadow_hit'];t.check(0,state(new,2));retire(t,c,new)
        c.finish();c=None;boundaries.append('new_lease_is_cold_no_cross_session_shadow')
        assert old_metrics['remote_read_calls']==old_metrics['remote_write_calls']==0 and not old_metrics['copy_fault_bytes_unknown']
        assert old_metrics['full_proof_read_bytes']==old_metrics['proof_original_bytes']
        return dict(passed=True,variant=variant,different_host_and_target_VA=True,boundaries=boundaries,saved_pairs=pair_results,publisher_metrics=old_metrics)
    finally:
        if c is not None and not c.closed:c.abort_transport()
        t.close()

def fault_test(out,read_fault=False):
    t=Target(26);c=None;protected=None
    k=C.WinDLL('kernel32',use_last_error=True);k.VirtualProtect.argtypes=[C.c_void_p,C.c_size_t,W.DWORD,C.POINTER(W.DWORD)];k.VirtualProtect.restype=W.BOOL
    try:
        c=publisher.Connection(t.allocation,out/('read-fault' if read_fault else 'write-fault'),variant=26)
        old=packet(20001,99001);call_publish(c,old)
        if read_fault:t.load(0,state(old,4));page=0xC000
        else:retire(t,c,old);page=0x4000
        pointer=c.view.pointer(t.address()+page,4096);previous=W.DWORD()
        if not k.VirtualProtect(pointer,4096,1,C.byref(previous)):raise C.WinError(C.get_last_error())
        protected=(pointer,previous.value)
        caught=None
        try:
            if read_fault:c.call(2,0,20001)
            else:
                new=bytearray(packet(20002,99002,body=b'changed'));new[0x4400]^=0x7F
                call_publish(c,bytes(new))
        except publisher.BatchTransportError as exc:caught=exc
        assert caught and c.broken and len(caught.responses)==1
        response=caught.responses[0];io=response['copy_io'];assert io['fault_code']==0xC0000005 and not response['ok']
        oldp=W.DWORD();assert k.VirtualProtect(pointer,4096,previous.value,C.byref(oldp));protected=None
        assert t.view.word(t.address())==(4 if read_fault else 1) and t.view.word(t.view.base+0x48)==1
        if read_fault:assert io['proof_copy_bytes']==0 and io['proof_requested_bytes']==65536 and not io['partial_write_possible']
        else:assert io['partial_write_possible'] and io['copied_pages']==1 and io['packet_copy_bytes']==4092 and io['packet_requested_bytes']==8188
        before=dict(c.metrics)
        try:c.call(1,1,21001,packet(21001,99101))
        except RuntimeError:pass
        else:raise AssertionError('broken connection reused')
        assert c.metrics==before and not c._shadows
        metrics=dict(c.metrics);c.abort_transport();c=None
        return dict(passed=True,scope='Actual host-local VirtualProtect fault in owned x86 mapping; target protection unchanged',
            mode='full-proof-read' if read_fault else 'second-dirty-page-write',response={k:v for k,v in response.items() if k!='proof'},
            metrics=metrics,READY_not_published_or_retired_not_recycled=True,PIN_retained=True)
    finally:
        if protected:
            oldp=W.DWORD();assert k.VirtualProtect(protected[0],4096,protected[1],C.byref(oldp))
        if c is not None and not c.closed:c.abort_transport()
        t.close()

if __name__=='__main__':
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    pairs=saved_pairs();result=dict(passed=True,scope='ACTUAL_OWNED_X86_MAPPING_X64_PUBLISH_COPY_PROTOCOL_NOT_OWNER_ALGORITHM_OR_GAME',
        identity=qualification.identity(),lanes=[lane_test(v,out,pairs) for v in (26,29)],faults=[fault_test(out),fault_test(out,True)],
        limitations=['Only exclusive qualified EMPTY-slot ownership permits shadow reuse.',
            'Unknown out-of-contract tail writes after recycle are not detected by the header guard.',
            'Full proof reads and complete original 64KiB records remain; no layout guessing or proof reconstruction.',
            'Copy fault metrics are confirmed completed ranges plus attempted bytes; current faulting range may be partial and unknown.'])
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(passed=True,identity=result['identity'],receipt=str(out/'RESULT.json'),scope=result['scope']),ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out),lanes=[dict(variant=l['variant'],boundaries=len(l['boundaries']),saved_pairs=l['saved_pairs']) for l in result['lanes']],faults=len(result['faults'])),ensure_ascii=False))
