"""Finite projection, freshness, rejection, and actual Windows RPM accounting."""
import copy
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from fixtures import HERE,RUN,load,new,old,samples,write_image

def pack(module,s,reader):return module.pack_plan(s['plan'],s['request'],reader,s['allocation'],s['slot'])
def rejected(fn):
    try:fn()
    except (ValueError,RuntimeError,OSError,TypeError):return True
    raise AssertionError('expected rejection')

def main():
    source=samples();rows=[];boundaries=[]
    for s in source:
        r=s['reader'];r.trace.clear();reference=pack(old,s,r);before=list(r.trace);r.trace.clear()
        actual=pack(new,s,r);after=list(r.trace)
        assert actual==reference==s['packet']
        pairs=[struct.unpack_from('<2I',actual,0x4100+i*8) for i in range(struct.unpack_from('<I',actual,56)[0])]
        assert all(struct.unpack('<I',r.read(p,4))[0]==v for p,v in pairs)
        assert all(struct.unpack('<I',r.read(p,4))[0]==v for p,v in old.decode_checks(actual))
        # Apart from the ordered record phase the source read stages stay
        # exact. Every selected geometry word remains in the unchanged packet.
        assert before[:-len(pairs)]==after[:-1]
        rows.append(dict(request_id=s['rid'],nodes=struct.unpack_from('<I',actual,48)[0],reference_reader_calls=len(before),batched_reader_calls=len(after),reference_reader_bytes=sum(n for a,n in before),batched_reader_bytes=sum(n for a,n in after),full_packet_equal=True,all_projected_words_equal=True))
    s=source[0];packet=s['packet'];d=old.decode(packet);costptr=struct.unpack_from('<I',packet,0x4100)[0]
    def model():
        r=copy.deepcopy(s['reader']);r.fixture_readable=lambda a,n,r=r:a>>12==(a+n-1)>>12 and a>>12 in r.pages;r.trace=[];return r
    r=model();value=r.read(costptr,4);pack(new,s,r);r.write(costptr,struct.pack('<I',struct.unpack('<I',value)[0]^1));rejected(lambda:pack(new,s,r));boundaries.append('same_reader_next_packet_cost_mutation_rejected')
    r=model();base_read=r.read
    def mid_read(address,size):
        raw=base_read(address,size)
        if address==d['cost_begin']:r.write(costptr,struct.pack('<I',struct.unpack('<I',value)[0]^1))
        return raw
    r.read=mid_read;rejected(lambda:pack(new,s,r));boundaries.append('cost_mutation_after_vector_read_rejected')
    r=model();r.fixture_readable=lambda a,n:False;rejected(lambda:pack(new,s,r));boundaries.append('unreadable_merge_is_rejected_without_read')
    r=model();r.fixture_readable=lambda a,n:(_ for _ in ()).throw(RuntimeError('query fixture failure'));rejected(lambda:pack(new,s,r));boundaries.append('query_exception_propagated')
    r=model();read=r.read;first_cost=min(struct.unpack_from('<I',packet,0x4100+i*8)[0] for i in range(d['cost_count']));r.read=lambda a,n:bytes(n-1) if a==first_cost else read(a,n);rejected(lambda:pack(new,s,r));boundaries.append('short_merged_read_rejected')
    r=model();r.write(s['allocation']+old.GENERATION+8,struct.pack('<I',d['ready_sequence']+1));rejected(lambda:pack(new,s,r));boundaries.append('generation_drift_freshly_rejected')
    r=model();word_address,word_value=old.decode_checks(packet)[-1];r.write(word_address,struct.pack('<I',word_value^1));rejected(lambda:pack(new,s,r));boundaries.append('selected_geometry_mutation_still_rejected')
    p=copy.deepcopy(s['plan']);r=model();p['full_cost_bits'][1]=p['full_cost_bits'][0];r.write(d['cost_begin']+4,struct.pack('<I',costptr));altered=dict(s,plan=p)
    assert pack(new,altered,r)==pack(old,altered,r);boundaries.append('duplicate_cost_pointer_preserves_ordered_packet')
    def relocated(pointers,label):
        r=model()
        for index,pointer in enumerate(pointers):
            r.write(d['cost_begin']+index*4,struct.pack('<I',pointer));r.write(pointer,struct.pack('<I',s['plan']['full_cost_bits'][index]))
        assert pack(new,s,r)==pack(old,s,r)
        r.trace=[];pack(new,s,r)
        assert all(address>>12==(address+size-1)>>12 for address,size in r.trace)
        boundaries.append(label)
    relocated((0x60000ffc,0x60001000),'cost_records_across_page_boundary_not_merged')
    relocated((0x62000000,0x62000080),'cost_gap_above_64_bytes_not_merged')
    windows=load('batch_fixture_windows_reader',HERE.parent/'ai-minimal-producer-20261020/windows_reader.py')
    class MeasuredReader(windows.ProcessReader):
        def __init__(self,pid):super().__init__(pid);self.rpm_calls=0;self.rpm_bytes=0;self.trigger=None
        def read(self,address,size):
            self.rpm_calls+=1;self.rpm_bytes+=size
            raw=super().read(address,size)
            if self.trigger:self.trigger(address,size)
            return raw
    actual=[]
    with tempfile.TemporaryDirectory(prefix='local-read-batch-') as temporary:
        for i,s in enumerate(source):
            image=Path(temporary)/f'image-{i}.bin';write_image(image,s['reader'])
            child=subprocess.Popen([str(HERE/'fixture_memory.exe'),str(image)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            reader=None
            try:
                line=child.stdout.readline().strip()
                if not line.startswith('READY '):raise RuntimeError('fixture did not start: '+line+' '+child.stderr.read())
                reader=MeasuredReader(int(line.split()[1]));metrics=[]
                for module in (old,new):
                    reader.rpm_calls=reader.rpm_bytes=0;before=new.metrics()
                    assert pack(module,s,reader)==s['packet'];after=new.metrics()
                    metrics.append(dict(rpm_calls=reader.rpm_calls,rpm_requested_bytes=reader.rpm_bytes,virtual_query_ex_calls=after['virtual_query_ex_calls']-before['virtual_query_ex_calls'],query_handle_open_calls=after['query_handle_open_calls']-before['query_handle_open_calls'],query_identity_api_calls=after['query_identity_api_calls']-before['query_identity_api_calls']))
                actual.append(dict(request_id=s['rid'],reference=metrics[0],batched=metrics[1],exact_packet_equal=True))
                if i==0:
                    def command(op,address,value):
                        child.stdin.write(f'{op} {address} {value}\n');child.stdin.flush();assert child.stdout.readline().strip()=='DONE'
                    pointer=struct.unpack_from('<I',s['packet'],0x4100)[0];bits=struct.unpack_from('<I',s['packet'],0x4104)[0]
                    command('W',pointer,bits^1);rejected(lambda:pack(new,s,reader));command('W',pointer,bits);boundaries.append('actual_rpm_changed_cost_rejected')
                    command('P',pointer,0x104);before=new.metrics()['virtual_query_ex_calls'];rejected(lambda:pack(new,s,reader));assert new.metrics()['virtual_query_ex_calls']==before+1;command('P',pointer,4);boundaries.append('actual_virtualquery_guard_page_rejected')
            finally:
                if reader:new.close(reader);reader.close()
                if child.poll() is None:
                    child.stdin.write('Q\n');child.stdin.flush();child.wait(timeout=5)
                if child.returncode!=0:raise RuntimeError(f'fixture exit {child.returncode}: '+child.stderr.read())
    from qualification import identity
    baseline_calls=sum(r['reference']['rpm_calls'] for r in actual);new_calls=sum(r['batched']['rpm_calls'] for r in actual);queries=sum(r['batched']['virtual_query_ex_calls'] for r in actual)
    result=dict(passed=True,scope='FINITE_SAVED_GAME_PACKET_MODEL_AND_REAL_READPROCESSMEMORY_ON_OWNED_FIXTURE_NOT_GAME',source=str(RUN),saved_projection=rows,boundaries=boundaries,real_rpm=dict(samples=actual,reference_rpm_calls=baseline_calls,batched_rpm_calls=new_calls,virtual_query_ex_calls=queries,steady_state_read_and_query_calls_saved=baseline_calls-new_calls-queries,reference_requested_bytes=sum(r['reference']['rpm_requested_bytes'] for r in actual),batched_requested_bytes=sum(r['batched']['rpm_requested_bytes'] for r in actual),limitation='Actual API counters on a private x86 fixture. Formal generation is RPM here but shared memory in game. One-time query-handle/identity calls shown separately. No game CPU, latency, or FPS claim.'),metrics=new.metrics(),identity=identity())
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(result,ensure_ascii=False,indent=2))

if __name__=='__main__':main()
