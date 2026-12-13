"""Finite host packing and proof protocol checks; never drives a game."""
import copy
import ctypes
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import mailbox

HERE=Path(__file__).resolve().parent
def load(name,path):
    s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
fixture=load('owner_readset_host_saved_fixtures',HERE.parent/'ai-local-read-batch-20261024/fixtures.py')
mailbox._PLAN_HELPER=fixture.plan_module

def rejected(fn,text=None):
    try:fn()
    except (ValueError,RuntimeError,OSError) as exc:
        if text:assert text in str(exc),(text,str(exc))
        return str(exc)
    raise AssertionError('expected explicit rejection')

def model_proof(packet,reader):
    """Protocol-only model: actual words come from source.read, not expected.

    This is not native owner execution or its exception handler validation.
    Those are a separate producer/joint qualification responsibility.
    """
    p=bytearray(packet);words=mailbox.decode_checks(packet);d=mailbox.decode(packet)
    values=[struct.unpack('<I',reader.read(address,4))[0] for address,expected in words]
    struct.pack_into('<'+'I'*len(values),p,mailbox.SNAPSHOT_VALUES,*values)
    fields=(mailbox.SNAPSHOT_MAGIC,1,len(words),1,d['cookie'],d['resource'],d['tid'],d['ready_sequence'],
        d['owner'],d['manager'],d['tree'],d['check_bytes'],0,0,0,1)
    struct.pack_into('<16I',p,mailbox.SNAPSHOT_METADATA,*fields)
    struct.pack_into('<I',p,0xD06C,len(words))
    struct.pack_into('<I',p,mailbox.FIELDS['adopt_committed'],1)
    struct.pack_into('<I',p,0,4)
    return bytes(p)

def main():
    samples=fixture.samples();results=[];boundaries=[]
    for s in samples:
        reader=s['reader'];reader.trace.clear();before=mailbox.metrics()
        packet=mailbox.pack_plan(s['plan'],s['request'],reader,s['allocation'],s['slot'])
        expected=bytearray(s['packet']);expected[0xD040:0xD060]=mailbox._map_descriptor(s['plan'])
        assert packet==bytes(expected),'new packet changed an old field or original comparison stream'
        assert packet[:256]==s['packet'][:256]
        prepared=mailbox.prepare(s['plan'],s['request'],packet)
        checks=mailbox.decode_checks(packet);d=mailbox.decode(packet)
        allowed={(s['allocation']+mailbox.GENERATION,2048),(d['cost_object'],16),(d['cost_begin'],d['cost_count']*4)}
        cost_pointers=[struct.unpack_from('<I',packet,mailbox.COSTS+i*8)[0] for i in range(d['cost_count'])]
        allowed.add((min(cost_pointers),max(cost_pointers)+4-min(cost_pointers)))
        trace=list(reader.trace);assert len(trace)==4 and set(trace)==allowed,trace
        proof=model_proof(packet,reader);verified=mailbox.verify_snapshot(proof,prepared)
        assert verified['verified'] and verified['word_count']==len(checks)
        after=mailbox.metrics();stage={k:after[k]-before[k] for k in ('reader_calls','reader_bytes','generation_read_calls','generation_read_bytes',
            'cost_object_read_calls','cost_object_read_bytes','cost_pointer_read_calls','cost_pointer_read_bytes','cost_record_read_calls','cost_record_read_bytes','virtual_query_ex_calls')}
        assert stage['reader_calls']==4 and stage['generation_read_calls']==stage['cost_object_read_calls']==stage['cost_pointer_read_calls']==stage['cost_record_read_calls']==1
        assert after['unclassified_read_calls']==after['unclassified_read_bytes']==after['geometry_read_calls']==0
        results.append(dict(request_id=s['rid'],node_count=d['node_count'],word_count=len(checks),old_packet_bytes_equal_except_new_32byte_descriptor=True,
            first_256_bytes_equal=True,read_trace=trace,stage_metrics=stage,derived_old_geometry_page_reads=len({address>>12 for address,value in checks})))
    s=samples[0];packet=mailbox.pack_plan(s['plan'],s['request'],s['reader'],s['allocation'],s['slot']);prepared=mailbox.prepare(s['plan'],s['request'],packet)
    proof=model_proof(packet,s['reader'])
    # Every adopted metadata DWORD and every descriptor DWORD is bound, not
    # merely the complete bit or an aggregate checksum.
    for offset in list(range(0xD000,0xD040,4))+list(range(0xD040,0xD074,4)):
        bad=bytearray(proof);struct.pack_into('<I',bad,offset,struct.unpack_from('<I',bad,offset)[0]^1)
        rejected(lambda b=bytes(bad):mailbox.verify_snapshot(b,prepared))
    boundaries.append('adopted_metadata_input_descriptor_and_diagnostic_dword_mutations_rejected')
    for offset in (4,0xC,0x10,0x14,0x18,0x54,0x58,0x9000,0x9000+(prepared['word_count']-1)*4):
        bad=bytearray(proof);struct.pack_into('<I',bad,offset,struct.unpack_from('<I',bad,offset)[0]^1)
        rejected(lambda b=bytes(bad):mailbox.verify_snapshot(b,prepared))
    boundaries.append('adopted_cookie_identity_and_first_last_actual_mutations_rejected')
    bad=bytearray(proof);bad[0x100:0x104],bad[0x104:0x108]=bad[0x104:0x108],bad[0x100:0x104]
    rejected(lambda:mailbox.verify_snapshot(bytes(bad),prepared),'stream changed');boundaries.append('comparison_stream_order_mutation_rejected')
    bad=bytearray(packet);struct.pack_into('<I',bad,0,5)
    result=mailbox.verify_snapshot(bytes(bad),prepared);assert not result['adopted'] and not result['verified'] and result['status']=='not_attempted'
    boundaries.append('unadopted_empty_snapshot_is_not_verified')
    for status in (2,3,4,5):
        bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.FIELDS['adopt_committed'],0);struct.pack_into('<I',bad,0xD00C,0);struct.pack_into('<I',bad,0xD03C,status)
        if status==2:struct.pack_into('<3I',bad,0xD060,0,prepared['words'][0][1],prepared['words'][0][1]^1)
        if status==3:struct.pack_into('<3I',bad,0xD030,0xC0000005,prepared['words'][0][0],0x70000000)
        result=mailbox.verify_snapshot(bytes(bad),prepared);assert not result['verified'] and not result['complete']
        wrong_identity=bytearray(bad);struct.pack_into('<I',wrong_identity,0xD01C,dict(prepared['identity'])['ready_sequence']^1)
        rejected(lambda b=bytes(wrong_identity):mailbox.verify_snapshot(b,prepared),'identity changed')
    boundaries.append('unadopted_mismatch_fault_unsafe_descriptor_diagnostics_are_not_verified')
    boundaries.append('unadopted_diagnostics_bind_the_original_generation')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.FIELDS['adopt_committed'],0);struct.pack_into('<I',bad,0xD00C,0);struct.pack_into('<I',bad,0xD03C,0)
    result=mailbox.verify_snapshot(bytes(bad),prepared);assert result['attempted'] and result['status']=='incomplete' and not result['verified']
    boundaries.append('copied_words_followed_by_later_owner_gate_rejection_are_incomplete')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.FIELDS['adopt_committed'],0)
    rejected(lambda:mailbox.verify_snapshot(bytes(bad),prepared),'non-adopted');boundaries.append('unadopted_cannot_claim_complete_snapshot')
    rejected(lambda:mailbox.prepare(s['plan'],s['request'],proof),'identity');boundaries.append('actual_proof_cannot_be_reused_as_expected_input_packet')
    fresh=fixture.base.saved_reader(s['packet'],fixture.old,s['allocation']);fresh.fixture_readable=lambda a,n:True
    gen=s['allocation']+mailbox.GENERATION;table=bytearray(fresh.read(gen,2048))
    for off in range(0,2048,32):
        if struct.unpack_from('<I',table,off)[0]==s['request']['resource']:struct.pack_into('<I',table,off+8,s['request']['ready_event']['sequence']^1)
    fresh.write(gen,table)
    rejected(lambda:mailbox.pack_plan(s['plan'],s['request'],fresh,s['allocation'],s['slot']),'generation changed')
    boundaries.append('generation_is_fresh_on_every_packet')
    fresh=fixture.base.saved_reader(s['packet'],fixture.old,s['allocation']);fresh.fixture_readable=lambda a,n:True
    record=struct.unpack_from('<I',s['packet'],mailbox.COSTS)[0];original=fresh.read(record,4);fresh.write(record,struct.pack('<I',struct.unpack('<I',original)[0]^1))
    rejected(lambda:mailbox.pack_plan(s['plan'],s['request'],fresh,s['allocation'],s['slot']),'cost record changed')
    boundaries.append('full_cost_stays_fresh_and_enabled')
    fresh=fixture.base.saved_reader(s['packet'],fixture.old,s['allocation']);fresh.fixture_readable=lambda a,n:False
    rejected(lambda:mailbox.pack_plan(s['plan'],s['request'],fresh,s['allocation'],s['slot']),'not committed readable')
    boundaries.append('unreadable_cost_batch_rejected')
    fresh=fixture.base.saved_reader(s['packet'],fixture.old,s['allocation']);fresh.read=lambda a,n:(_ for _ in ()).throw(RuntimeError('original source error'))
    rejected(lambda:mailbox.pack_plan(s['plan'],s['request'],fresh,s['allocation'],s['slot']),'original source error')
    boundaries.append('original_reader_exception_is_preserved')
    windows=load('owner_readset_private_fixture_reader',HERE.parent/'ai-minimal-producer-20261020/windows_reader.py')
    class Measured(windows.ProcessReader):
        def __init__(self,pid):super().__init__(pid);self.calls=0;self.bytes=0
        def read(self,address,size):self.calls+=1;self.bytes+=size;return super().read(address,size)
    actual=[]
    with tempfile.TemporaryDirectory(prefix='owner-readset-host-') as temporary:
        for i,s in enumerate(samples):
            path=Path(temporary)/f'{i}.bin';fixture.write_image(path,s['reader'])
            child=subprocess.Popen([str(HERE.parent/'ai-local-read-batch-20261024/fixture_memory.exe'),str(path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            reader=None
            try:
                line=child.stdout.readline().strip()
                if not line.startswith('READY '):raise RuntimeError('private fixture failed '+line+' '+child.stderr.read())
                reader=Measured(int(line.split()[1]));before=mailbox.metrics()
                packet=mailbox.pack_plan(s['plan'],s['request'],reader,s['allocation'],s['slot']);after=mailbox.metrics()
                expected=bytearray(s['packet']);expected[0xD040:0xD060]=mailbox._map_descriptor(s['plan']);assert packet==bytes(expected)
                assert reader.calls==4 and after['virtual_query_ex_calls']-before['virtual_query_ex_calls']==1
                actual.append(dict(request_id=s['rid'],actual_rpm_calls=reader.calls,actual_rpm_requested_bytes=reader.bytes,actual_virtual_query_ex_calls=1,
                    generation_read_is_fixture_rpm_not_formal_shared=True,geometry_read_calls=0,cost_read_calls=3))
            finally:
                if reader:mailbox.close(reader);reader.close()
                if child.poll() is None:child.stdin.write('Q\n');child.stdin.flush();child.wait(timeout=5)
                if child.returncode:raise RuntimeError('private fixture exit '+str(child.returncode)+' '+child.stderr.read())
    from qualification import identity
    result=dict(passed=True,scope='FINITE_SAVED_PACKETS_HOST_PROTOCOL_MODEL_AND_ACTUAL_RPM_PRIVATE_X86_FIXTURE_NOT_NATIVE_OWNER_OR_GAME',
        samples=results,boundaries=boundaries,actual_rpm=actual,identity=identity(),
        limitations=['Protocol proof model reads actual values from owned source; it does not execute the owner or SEH.',
            'Original owner producer and joint qualification must validate pre-adoption compares and faults.',
            'Formal GEN is shared; private-fixture GEN is RPM. No old pack/oracle replay, game, CPU or FPS claim.'])
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,samples=len(results),boundaries=len(boundaries),actual_rpm=actual),ensure_ascii=False))

if __name__=='__main__':main()
