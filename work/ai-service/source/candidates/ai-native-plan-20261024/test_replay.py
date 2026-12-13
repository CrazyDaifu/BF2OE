"""Bounded offline comparison against the latest saved game publication set."""
import importlib.util
import json
from pathlib import Path
import statistics
import struct
import time

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
RUN=ROOT/'temp/runs/ai-joint-batch-20261024/1792773893517712900/round-1/local'

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

def main():
    old=load('reference_plan',HERE.parent/'ai-path-expanded-20261023/plan.py')
    new=load('native_plan',HERE/'plan.py')
    mailbox=load('reference_mailbox',HERE.parent/'ai-path-expanded-20261023/mailbox.py')
    requests={r['request_id']:r for r in json.loads((RUN/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))}
    geometry_old=old.load_geometry(RUN/'before');geometry_new=new.load_geometry(RUN/'before')
    packed=(RUN/'PACKETS.bin').read_bytes();record=struct.Struct('<IIQ');size=record.size+0x10000
    assert len(packed)%size==0
    samples=[];old_ns=[];new_ns=[];nodes=0;words=0
    for at in range(0,len(packed),size):
        slot,cookie,rid=record.unpack_from(packed,at);packet=packed[at+record.size:at+size]
        r=requests[rid];answer=r['reply'];base=struct.unpack_from('<I',packet,mailbox.FIELDS['result_node'])[0]-(len(answer['polygon_path'])-1)*44
        start=time.perf_counter_ns();expected=old.build_plan(r,answer,geometry_old,base,r['map_generation']);old_ns.append(time.perf_counter_ns()-start)
        start=time.perf_counter_ns();got=new.build_plan(r,answer,geometry_new,base,r['map_generation']);new_ns.append(time.perf_counter_ns()-start)
        if got!=expected:
            difference={k:dict(old=expected[k],new=got[k]) for k in expected if got[k]!=expected[k]}
            (HERE/'REPLAY_DIFFERENCE.json').write_text(json.dumps(dict(request_id=rid,difference=difference),indent=2))
            raise AssertionError(f'plan difference request {rid}')
        assert new.validation_spans(got)==old.validation_spans(expected)
        count=got['node_count'];raw=bytes.fromhex(got['node_bytes_hex']);assert raw==packet[mailbox.NODES:mailbox.NODES+count*44]
        selected=dict(mailbox.decode_checks(packet))
        for span in new.validation_spans(got)['spans']:
            data=bytes.fromhex(span['expected_hex'])
            for i in range(0,len(data),4):assert selected[span['address']+i]==struct.unpack_from('<I',data,i)[0]
        words+=len(selected);nodes+=count;samples.append((r,answer,base))
    # Warm rounds exclude first geometry creation and interleaving effects.
    warm={}
    for name,module,geometry in (('reference',old,geometry_old),('native',new,geometry_new)):
        values=[]
        for repeat in range(3):
            start=time.perf_counter_ns()
            for r,answer,base in samples:
                plan=module.build_plan(r,answer,geometry,base,r['map_generation']);module.validation_spans(plan)
            values.append(time.perf_counter_ns()-start)
        warm[name]=values
    result=dict(passed=True,source_run=str(RUN),publications=len(samples),nodes=nodes,selected_wordchecks=words,
        all_plan_fields_equal=True,original_packet_nodes_equal=True,selected_wordchecks_equal=True,
        interleaved_ns=dict(reference_total=sum(old_ns),native_total=sum(new_ns),reference_median=statistics.median(old_ns),native_median=statistics.median(new_ns)),
        warm_build_plus_spans_ns=warm,warm_median_ratio=statistics.median(warm['native'])/statistics.median(warm['reference']),
        metrics=new.metrics(),scope='OFFLINE_SAVED_INPUT_REPLAY_NOT_GAME_PERFORMANCE')
    from qualification import identity
    result['identity']=identity()
    new.close([geometry_new]);(HERE/'REPLAY_RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(result,indent=2))

if __name__=='__main__':main()
