"""Only a new owned synthetic target; no game or old snapshot replay."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time

HERE=Path(__file__).resolve().parent

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    process=subprocess.Popen([str(HERE/'snapshot.exe'),'--fixture'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
        text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    cases=[]
    def command(value):
        process.stdin.write(value+'\n');process.stdin.flush();return json.loads(process.stdout.readline())
    try:
        m=json.loads(process.stdout.readline());base=[m[k] for k in ('tree','expectedpolygoncount','expectedpolyptr','expectedneighborptr','costobj')]
        spec=importlib.util.spec_from_file_location('cost_snapshot_fixture_reader',HERE.parent/'ai-minimal-producer-20261020/windows_reader.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with module.ProcessReader(m['pid']) as reader:
            obj=reader.read(m['costobj'],16);begin,end,capacity=struct.unpack_from('<3I',obj,4)
            pointers=struct.unpack('<9I',reader.read(begin,36))
        heartbeat=command('ping')['heartbeat']
        def run(name,success,values=None):
            nonlocal heartbeat
            folder=out/name;path=out/(name+'.spec.bin');path.write_bytes(struct.pack('<8sI5I',b'BF2NAVS1',1,*(values or base)))
            result=subprocess.run([str(HERE/'snapshot.exe'),'--snapshot',str(m['pid']),str(m['creation_ticks']),str(path),str(folder)],
                capture_output=True,text=True,timeout=15,creationflags=subprocess.CREATE_NO_WINDOW)
            assert (result.returncode==0)==success,(name,result.stderr)
            time.sleep(.02);now=command('ping')['heartbeat'];assert now>heartbeat;heartbeat=now
            record=dict(name=name,expected_success=success,exit_code=result.returncode,heartbeat=now,stderr=result.stderr)
            if success:
                data=json.loads((folder/'SNAPSHOT.json').read_text(encoding='utf-8'));entry=data['maps'][0];desc=entry['owned_cost_descriptor']
                assert data['threads_resumed'] and data['suspended_threads']>=2
                assert (desc['schema'],desc['object'],desc['begin'],desc['end'],desc['capacity'])==('BF2_OWNED_COST_V1',m['costobj'],begin,end,capacity)
                assert data['snapshot_read_calls']==18 and data['snapshot_read_requested_bytes']==412
                assert data['owned_bytes']==240
                bits=struct.unpack('<9I',(folder/entry['files']['costs']).read_bytes());assert len(desc['record_pointers'])==9
                record.update(descriptor=desc,cost_bits=bits,actual_snapshot_RPM=data['snapshot_read_calls'],actual_snapshot_requested_bytes=data['snapshot_read_requested_bytes'],
                    expected_read_shape='tree1+arrays6+cost_object1+pointer_vector1+ordered_records9; descriptor adds zero reads')
            else:assert not (folder/'SNAPSHOT.json').exists()
            cases.append(record);return record
        first=run('valid',True);assert first['descriptor']['record_pointers']==list(pointers)
        command('duplicate_record');dup=run('duplicate_ordered_pointer',True)
        assert dup['descriptor']['record_pointers'][1]==dup['descriptor']['record_pointers'][2] and dup['cost_bits'][1]==dup['cost_bits'][2]
        command('bad_record_alignment');run('unaligned_record_rejected_and_threads_resumed',False);command('good_record')
        command('bad_cost');run('bad_vector_end_rejected_and_threads_resumed',False);command('good_cost')
        wrong=list(base);wrong[4]+=1;run('unaligned_cost_object_rejected',False,wrong)
        from qualification import identity
        result=dict(passed=True,identity=identity(),scope='ACTUAL_OWNED_X86_FROZEN_SNAPSHOT_COST_DESCRIPTOR_AND_THREAD_RESUME_NOT_GAME',cases=cases,
            limitations=['Preparation still suspends only the explicitly owned synthetic process in this fixture.',
                'Saved descriptor is preparation-time identity, not request freshness, live pin or content epoch.'])
        (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
        (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(passed=True,identity=result['identity'],receipt=str(out/'RESULT.json'),scope=result['scope']),indent=2),encoding='utf-8')
        print(json.dumps(dict(passed=True,receipt=str(out/'RESULT.json'),cases=len(cases),normal_RPM=18,normal_requested_bytes=412)))
    finally:
        if process.poll() is None:process.communicate('quit\n',timeout=5)
        assert process.returncode==0

if __name__=='__main__':main()
