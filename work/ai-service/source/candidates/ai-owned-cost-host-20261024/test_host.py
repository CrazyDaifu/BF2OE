"""Focused saved-packet, cost witness model and real x86 GEN-only RPM checks."""
import copy
import ctypes
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import time

HERE=Path(__file__).resolve().parent
RUN=HERE.parents[2]/'temp/runs/ai-joint-session-20261024/1792806400319396300/round-1/local'

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m

mailbox=load('_owned_cost_host_test_mailbox',HERE/'mailbox.py')
saved=load('cost_host_source_reader',HERE.parent/'ai-native-mailbox-20261024/fixtures.py')

class Checks:
    @staticmethod
    def validation_spans(plan):return dict(spans=plan['_spans'])

mailbox._PLAN_HELPER=Checks

def expected_from_input(packet):
    """Minimal expected plan from an independently saved native input fixture."""
    d=mailbox.decode(packet);pairs=tuple(struct.iter_unpack('<2I',packet[mailbox.COSTS:mailbox.COSTS+d['cost_count']*8]))
    values=dict(mailbox.decode_checks(packet));keys=('polygons','vertices','vertex_indices','neighbors')
    descriptor=struct.unpack_from('<8I',packet,mailbox.SNAPSHOT_DESCRIPTOR)
    echo={k:d[k] for k in ('resource','tree','cost_object','owner','manager','start','goal','flag34','config2c','config30')}
    echo.update(request_id=d['cookie'],xyz_bits=[values[ptr+off] for ptr in (d['start_pointer'],d['goal_pointer']) for off in (0x20,0x24,0x28)])
    plan=dict(request_echo=echo,full_cost_bits=[b for p,b in pairs],map_descriptor=dict(counts=dict(zip(keys,descriptor[:4])),pointers=dict(zip(keys,descriptor[4:]))),
        owned_cost_descriptor=dict(schema='BF2_OWNED_COST_V1',object=d['cost_object'],begin=d['cost_begin'],end=d['cost_end'],capacity=struct.unpack_from('<I',packet,mailbox.COST_CAPACITY)[0],record_pointers=tuple(p for p,b in pairs)),
        _spans=[dict(address=a,expected_hex=struct.pack('<I',v).hex()) for a,v in values.items()])
    return plan,dict(ready_event=dict(tid=d['tid'],sequence=d['ready_sequence']))

def prepared_from_input(packet):
    plan,request=expected_from_input(packet)
    return mailbox.prepare(plan,request,packet)

def rejected(fn,text=None):
    try:fn()
    except (ValueError,RuntimeError,OSError) as exc:
        if text:assert text in str(exc),(text,str(exc))
        return str(exc)
    raise AssertionError('expected rejection')

def samples():
    rows=json.loads((RUN/'PUBLISHER.json').read_text(encoding='utf-8-sig'))['publications']
    indices=sorted({0,len(rows)-1,max(range(len(rows)),key=lambda i:rows[i]['node_count'])})
    result=[]
    with (RUN/'PACKETS.bin').open('rb') as f:
        for index in indices:
            f.seek(index*65552);slot,cookie,rid=struct.unpack('<IIQ',f.read(16));packet=f.read(65536)
            d=mailbox.decode(packet);count=d['cost_count'];pairs=tuple(struct.iter_unpack('<2I',packet[mailbox.COSTS:mailbox.COSTS+count*8]))
            allocation=d['result_node']-(d['node_count']-1)*44-mailbox.NODES-mailbox.SLOTS-slot*65536
            counts_and_pointers=struct.unpack_from('<8I',packet,mailbox.SNAPSHOT_DESCRIPTOR)
            keys=('polygons','vertices','vertex_indices','neighbors')
            desc=dict(tree=d['tree'],cost_object=d['cost_object'],counts=dict(zip(keys,counts_and_pointers[:4])),pointers=dict(zip(keys,counts_and_pointers[4:])),cost_count=count)
            echo={k:d[k] for k in ('resource','tree','cost_object','owner','manager','start','goal','flag34','config2c','config30')}
            echo.update(request_id=rid,xyz_bits=list(struct.unpack_from('<6I',packet,0x64)),
                alternate_goals=list(struct.unpack_from('<'+'I'*d['alternate_count'],packet,0x8000)),
                allowed_regions=list(struct.unpack_from('<'+'I'*d['region_count'],packet,0x8800)))
            nodes=packet[mailbox.NODES:mailbox.NODES+d['node_count']*44]
            plan=dict(request_echo=echo,map_descriptor=desc,node_count=d['node_count'],nodes_base=allocation+mailbox.SLOTS+slot*65536+mailbox.NODES,
                result_node=d['result_node'],node_bytes_hex=nodes.hex(),polygon_path=[struct.unpack_from('<I',nodes,i*44+16)[0] for i in range(d['node_count'])],
                full_cost_bits=[v for p,v in pairs],owned_cost_descriptor=dict(schema='BF2_OWNED_COST_V1',object=d['cost_object'],begin=d['cost_begin'],
                    end=d['cost_end'],capacity=d['cost_end']+64,record_pointers=tuple(p for p,v in pairs)),
                _spans=[dict(address=a,expected_hex=struct.pack('<I',v).hex()) for a,v in mailbox.decode_checks(packet)])
            request=dict(ready_event=dict(tid=d['tid'],sequence=d['ready_sequence']))
            reader=saved.saved_reader(packet,mailbox,allocation)
            result.append(dict(rid=rid,slot=slot,allocation=allocation,packet=packet,plan=plan,request=request,reader=reader))
    return result

def model_proof(packet,reader):
    """Actual values read from an owned byte source, not native owner execution."""
    p=bytearray(packet);d=mailbox.decode(packet);words=mailbox.decode_checks(packet)
    actual=[struct.unpack('<I',reader.read(a,4))[0] for a,v in words]
    struct.pack_into('<'+'I'*len(actual),p,mailbox.SNAPSHOT_VALUES,*actual)
    struct.pack_into('<16I',p,mailbox.SNAPSHOT_METADATA,mailbox.SNAPSHOT_MAGIC,1,len(actual),1,d['cookie'],d['resource'],d['tid'],d['ready_sequence'],d['owner'],d['manager'],d['tree'],d['check_bytes'],0,0,0,1)
    struct.pack_into('<I',p,0xD06C,len(actual));struct.pack_into('<I',p,mailbox.FIELDS['adopt_committed'],1);struct.pack_into('<I',p,0,4)
    begin,end,cap=struct.unpack_from('<3I',reader.read(d['cost_object'],16),4)
    pointers=struct.unpack('<'+'I'*d['cost_count'],reader.read(begin,d['cost_count']*4))
    pairs=[(a,struct.unpack('<I',reader.read(a,4))[0]) for a in pointers]
    fields=(mailbox.COST_MAGIC,1,len(pairs),1,d['cookie'],d['resource'],d['tid'],d['ready_sequence'],d['owner'],d['manager'],d['cost_object'],begin,end,cap,len(pairs),0,0,0,1,0,0,0,0,0,0,4)
    struct.pack_into('<26I',p,mailbox.COST_META,*fields)
    for i,pair in enumerate(pairs):struct.pack_into('<2I',p,mailbox.COST_ACTUAL+i*8,*pair)
    return bytes(p)

def write_image(path,reader):
    with path.open('wb') as f:
        f.write(struct.pack('<8sI',b'LRBFIX01',len(reader.pages)))
        for page,data in sorted(reader.pages.items()):f.write(struct.pack('<I',page<<12));f.write(data)

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    items=samples();results=[];boundaries=[]
    for s in items:
        r=s['reader'];r.trace.clear();before=mailbox.metrics()
        p=mailbox.pack_plan(s['plan'],s['request'],r,s['allocation'],s['slot'])
        expected=bytearray(s['packet']);struct.pack_into('<I',expected,mailbox.COST_CAPACITY,s['plan']['owned_cost_descriptor']['capacity'])
        assert p==bytes(expected),'old input bytes changed outside new expected_capacity'
        assert r.trace==[(s['allocation']+mailbox.GENERATION,2048)]
        prepared=mailbox.prepare(s['plan'],s['request'],p);proof=model_proof(p,r);v=mailbox.verify_snapshot(proof,prepared)
        assert v['verified'] and v['cost_verified'] and v['cost_status']=='complete'
        after=mailbox.metrics();stage={k:after[k]-before[k] for k in ('reader_calls','reader_bytes','generation_read_calls','cost_object_read_calls','cost_pointer_read_calls','cost_record_read_calls','virtual_query_ex_calls','query_handle_open_calls','query_handle_close_calls')}
        assert stage==dict(reader_calls=1,reader_bytes=2048,generation_read_calls=1,cost_object_read_calls=0,cost_pointer_read_calls=0,cost_record_read_calls=0,virtual_query_ex_calls=0,query_handle_open_calls=0,query_handle_close_calls=0)
        results.append(dict(request_id=s['rid'],nodes=s['plan']['node_count'],costs=len(s['plan']['full_cost_bits']),old_packet_equal_except_expected_capacity=True,stage_metrics=stage))
    s=items[0];r=s['reader'];p=mailbox.pack_plan(s['plan'],s['request'],r,s['allocation'],s['slot']);prepared=mailbox.prepare(s['plan'],s['request'],p);proof=model_proof(p,r)
    for offset in (mailbox.COST_CAPACITY,mailbox.COSTS,mailbox.COSTS+4,mailbox.COST_ACTUAL,mailbox.COST_ACTUAL+4,mailbox.COST_ACTUAL+(len(prepared['cost_pairs'])-1)*8):
        bad=bytearray(proof);struct.pack_into('<I',bad,offset,struct.unpack_from('<I',bad,offset)[0]^4)
        rejected(lambda b=bytes(bad):mailbox.verify_snapshot(b,prepared))
    boundaries.append('immutable_expected_capacity_table_and_actual_first_last_mutations_rejected')
    for field in ('magic','version','count','complete','cookie','resource','tid','ready_sequence','owner','manager','cost_object','begin','end','captured','fault_code','status','seh_active','phase'):
        bad=bytearray(proof);off=mailbox.COST_META+mailbox.COST_FIELDS.index(field)*4;struct.pack_into('<I',bad,off,struct.unpack_from('<I',bad,off)[0]^4)
        rejected(lambda b=bytes(bad):mailbox.verify_snapshot(b,prepared))
    boundaries.append('adopted_CST1_identity_completion_and_diagnostic_mutations_rejected')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.COST_META+13*4,prepared['cost_descriptor']['capacity']+64)
    assert mailbox.verify_snapshot(bytes(bad),prepared)['cost_verified']
    boundaries.append('legal_live_capacity_growth_preserves_original_end_le_capacity_semantics')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.COST_ACTUAL+len(prepared['cost_pairs'])*8,4)
    rejected(lambda:mailbox.verify_snapshot(bytes(bad),prepared));boundaries.append('unbound_actual_tail_rejected')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.COST_META+26*4,4)
    rejected(lambda:mailbox.verify_snapshot(bytes(bad),prepared));boundaries.append('metadata_reserved_tail_rejected')
    for status in (0,2,3,4):
        bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.FIELDS['adopt_committed'],0);struct.pack_into('<I',bad,0xD00C,0);struct.pack_into('<I',bad,0xD03C,0)
        struct.pack_into('<I',bad,mailbox.COST_META+3*4,0);struct.pack_into('<I',bad,mailbox.COST_META+18*4,status)
        if status==2:
            ptr,bits=prepared['cost_pairs'][0];struct.pack_into('<5I',bad,mailbox.COST_META+19*4,0,ptr,ptr,bits,bits^4)
            struct.pack_into('<I',bad,mailbox.COST_META+14*4,1);struct.pack_into('<I',bad,mailbox.COST_META+25*4,3)
        if status==3:
            struct.pack_into('<3I',bad,mailbox.COST_META+15*4,0xC0000005,prepared['cost_pairs'][0][0],0x70000000)
            struct.pack_into('<I',bad,mailbox.COST_META+25*4,3)
        v=mailbox.verify_snapshot(bytes(bad),prepared);assert not v['verified'] and not v['cost_verified'] and not v['cost_complete']
        assert v['fault_code']==0
    boundaries.append('unadopted_incomplete_mismatch_bounds_cost_fault_not_geometry_fault_or_verified')
    for field in ('begin','end'):
        bad=bytearray(proof)
        for off in (mailbox.FIELDS['adopt_committed'],0xD00C,0xD03C):struct.pack_into('<I',bad,off,0)
        meta=dict(zip(mailbox.COST_FIELDS,struct.unpack_from('<26I',bad,mailbox.COST_META)))
        meta.update(complete=0,status=2,phase=1,captured=0,expected_pointer=prepared['cost_descriptor'][field],actual_pointer=prepared['cost_descriptor'][field]+4)
        meta[field]=meta['actual_pointer']
        struct.pack_into('<26I',bad,mailbox.COST_META,*(meta[k] for k in mailbox.COST_FIELDS))
        assert mailbox.verify_snapshot(bytes(bad),prepared)['cost_status']=='mismatch'
    bad=bytearray(proof)
    for off in (mailbox.FIELDS['adopt_committed'],0xD00C,0xD03C):struct.pack_into('<I',bad,off,0)
    meta=dict(zip(mailbox.COST_FIELDS,struct.unpack_from('<26I',bad,mailbox.COST_META)))
    meta.update(complete=0,status=2,phase=2,captured=0,bad_index=0,expected_pointer=prepared['cost_pairs'][0][0],actual_pointer=prepared['cost_pairs'][0][0]+4)
    struct.pack_into('<26I',bad,mailbox.COST_META,*(meta[k] for k in mailbox.COST_FIELDS))
    assert mailbox.verify_snapshot(bytes(bad),prepared)['cost_status']=='mismatch'
    boundaries.append('header_relocation_pointer_relocation_and_bits_mismatch_use_distinct_phase_diagnostics')
    bad=bytearray(proof);struct.pack_into('<I',bad,mailbox.COST_META+3*4,0)
    rejected(lambda:mailbox.verify_snapshot(bytes(bad),prepared));boundaries.append('geometry_complete_alone_does_not_accept_missing_cost_completion')
    for mutation in ('missing','pointer_alignment','object_identity','count','pointer_conflict','capacity_bounds'):
        plan=copy.deepcopy(s['plan']);d=plan['owned_cost_descriptor']
        if mutation=='missing':plan.pop('owned_cost_descriptor')
        elif mutation=='pointer_alignment':d['record_pointers']=tuple([d['record_pointers'][0]+1,*d['record_pointers'][1:]])
        elif mutation=='object_identity':d['object']+=4
        elif mutation=='count':d['record_pointers']=d['record_pointers'][:-1]
        elif mutation=='pointer_conflict':d['record_pointers']=tuple([d['record_pointers'][1],*d['record_pointers'][1:]])
        else:d['capacity']=d['end']-4
        r.trace.clear();rejected(lambda:mailbox.pack_plan(plan,s['request'],r,s['allocation'],s['slot']))
        assert not r.trace
    boundaries.append('missing_misaligned_wrong_identity_count_conflict_and_bounds_descriptors_reject_before_GEN')
    for count in (1,64):
        plan=copy.deepcopy(s['plan']);d=plan['owned_cost_descriptor'];plan['full_cost_bits']=[0x3f800000]*count
        d.update(end=d['begin']+count*4,capacity=d['begin']+count*4+64,record_pointers=tuple(d['record_pointers'][0]+4*i for i in range(count)))
        packet=mailbox.pack_plan(plan,s['request'],r,s['allocation'],s['slot']);assert mailbox.decode(packet)['cost_count']==count
        assert tuple(struct.iter_unpack('<2I',packet[mailbox.COSTS:mailbox.COSTS+count*8]))==tuple(zip(d['record_pointers'],plan['full_cost_bits']))
    boundaries.append('cost_count_one_and_sixty_four_ordered_pointer_bits_preserved')
    plan=copy.deepcopy(s['plan']);d=plan['owned_cost_descriptor'];plan['full_cost_bits'][1]=plan['full_cost_bits'][0];d['record_pointers']=tuple([d['record_pointers'][0],d['record_pointers'][0],*d['record_pointers'][2:]])
    packet=mailbox.pack_plan(plan,s['request'],r,s['allocation'],s['slot']);assert packet[mailbox.COSTS:mailbox.COSTS+8]==packet[mailbox.COSTS+8:mailbox.COSTS+16]
    boundaries.append('duplicate_same_bits_pointer_is_preserved_by_index_not_deduplicated')
    gen=s['allocation']+mailbox.GENERATION;original=r.read(gen,2048);bad=bytearray(original);resource=s['plan']['request_echo']['resource']
    for off in range(0,2048,32):
        if struct.unpack_from('<I',bad,off)[0]==resource:struct.pack_into('<I',bad,off+8,0)
    r.write(gen,bad);rejected(lambda:mailbox.pack_plan(s['plan'],s['request'],r,s['allocation'],s['slot']),'generation changed');r.write(gen,original)
    boundaries.append('GEN_is_fresh_every_packet_and_not_replaced_by_owned_descriptor')
    pointer=prepared['cost_pairs'][0][0];old=r.read(pointer,4);r.write(pointer,struct.pack('<I',struct.unpack('<I',old)[0]^4))
    packet=mailbox.pack_plan(s['plan'],s['request'],r,s['allocation'],s['slot']);bad=model_proof(packet,r)
    rejected(lambda:mailbox.verify_snapshot(bad,mailbox.prepare(s['plan'],s['request'],packet)),'actual pointers/bits');r.write(pointer,old)
    boundaries.append('cost_mutation_is_deferred_to_actual_owner_witness_not_host_prefetch')
    windows=load('owned_cost_actual_windows_reader',HERE.parent/'ai-minimal-producer-20261020/windows_reader.py')
    class Measured(windows.ProcessReader):
        def __init__(self,pid):super().__init__(pid);self.calls=0;self.bytes=0
        def read(self,a,n):self.calls+=1;self.bytes+=n;return super().read(a,n)
    actual=[]
    with tempfile.TemporaryDirectory(prefix='owned-cost-host-') as temporary:
        for i,s in enumerate(items):
            path=Path(temporary)/f'{i}.bin';write_image(path,s['reader'])
            child=subprocess.Popen([str(HERE.parent/'ai-local-read-batch-20261024/fixture_memory.exe'),str(path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
            reader=None
            try:
                line=child.stdout.readline().strip();assert line.startswith('READY '),line
                reader=Measured(int(line.split()[1]));before=mailbox.metrics()
                packet=mailbox.pack_plan(s['plan'],s['request'],reader,s['allocation'],s['slot']);after=mailbox.metrics()
                assert reader.calls==1 and reader.bytes==2048 and after['virtual_query_ex_calls']==before['virtual_query_ex_calls']
                actual.append(dict(request_id=s['rid'],actual_rpm_calls=1,actual_rpm_requested_bytes=2048,actual_virtual_query_ex_calls=0,
                    generation_read_is_private_fixture_RPM_not_formal_shared=True,success_cost_RPM=0))
            finally:
                if reader:mailbox.close(reader);reader.close()
                if child.poll() is None:child.communicate('Q\n',timeout=5)
                assert child.returncode==0
    native_source=HERE.parent/'ai-owner-cost-readset-20261024/fixture-results/1792807855368159100'
    native_meta=json.loads((native_source/'RESULT.json').read_text(encoding='utf-8'));assert native_meta['passed']
    native_proofs=[]
    for name in ('cost_success','capacity_growth_allowed','begin_changed','end_changed','record_pointer_changed','record_bits_changed',
            'later_node_reject','object_noaccess','vector_guard','record_unmapped','geometry_fault_before_cost'):
        packet=(native_source/(name+'.bin')).read_bytes();proof=(native_source/(name+'-proof.bin')).read_bytes()
        prepared=prepared_from_input(packet);verified=mailbox.verify_snapshot(proof,prepared)
        adopted=bool(mailbox.decode(proof)['adopt_committed'])
        assert verified['cost_verified']==adopted
        native_proofs.append(dict(case=name,adopted=adopted,cost_status=verified['cost_status'],cost_verified=verified['cost_verified'],
            cost_phase=verified['cost_phase'],cost_fault_code=verified['cost_fault_code'],geometry_fault_code=verified.get('fault_code',0)))
    from qualification import identity
    result=dict(passed=True,identity=identity(),scope='FINITE_SAVED_PACKET_COST_DESCRIPTOR_HOST_CST1_WITH_ACTUAL_X86_GEN_RPM_AND_SAVED_NATIVE_OWNER_PROOFS_NOT_GAME',samples=results,boundaries=boundaries,actual_rpm=actual,
        native_saved_proofs=dict(source=str(native_source/'RESULT.json'),source_identity=native_meta['identity'],cases=native_proofs),
        limitations=['Saved descriptor pointers are reconstructed from old published packets for this fixture, not claimed as a historical frozen preparation.',
            'Protocol proof model reads source values; native cost safety and final adoption are producer/joint fixture responsibilities.',
            'Actual private target GEN uses one RPM; formal GEN remains shared. No FPS or native search equivalence claim.'])
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(passed=True,identity=result['identity'],receipt=str(out/'RESULT.json'),scope=result['scope']),indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,receipt=str(out/'RESULT.json'),samples=len(results),boundaries=len(boundaries),actual_rpm=actual)))

if __name__=='__main__':main()
