"""Exact saved-game packet oracle with synthesized read-only snapshots."""
import json
from pathlib import Path
import statistics
import struct
import time
from fixtures import HERE,ROOT,components,records,saved_reader

RUNS=[ROOT/'temp/runs/ai-joint-pipeline-20261024/1792779327666268700/round-1/local']

def main():
    old,plan_module,new=components();samples=[];runs=[];total_reads=total_nodes=total_words=0
    for folder in RUNS:
        requests={r['request_id']:r for r in json.loads((folder/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))}
        snapshot=json.loads((folder/'before/SNAPSHOT.json').read_text(encoding='utf-8-sig'))
        geometries={(e['tree'],e['cost_object']):plan_module.load_geometry(folder/'before',i) for i,e in enumerate(snapshot['maps'])}
        count=0
        for slot,cookie,rid,packet in records(folder/'PACKETS.bin'):
            d=old.decode(packet);r=requests[rid];nodes_base=d['result_node']-(d['node_count']-1)*44
            allocation=nodes_base-old.NODES-old.SLOTS-slot*old.SIZE
            plan=plan_module.build_plan(r,r['reply'],geometries[r['tree'],r['cost_object']],nodes_base,r['map_generation'])
            reader=saved_reader(packet,old,allocation)
            expected=old.pack_plan(plan,r,reader,allocation,slot);trace=list(reader.trace);reader.trace.clear()
            got=new.pack_plan(plan,r,reader,allocation,slot)
            assert got==expected==packet,(folder,rid)
            assert reader.trace==trace,('read contract differs',rid,reader.trace,trace)
            total_reads+=len(trace);total_nodes+=d['node_count'];total_words+=d['word_count'];count+=1
            if count%32==1 and len(samples)<64:
                reader.record=False;samples.append((plan,r,reader,allocation,slot,packet))
        runs.append(dict(path=str(folder),packets=count))
    measured={}
    for name,module in (('reference',old),('native',new)):
        times=[]
        for repeat in range(3):
            start=time.perf_counter_ns()
            for plan,r,reader,allocation,slot,packet in samples:
                result=module.pack_plan(plan,r,reader,allocation,slot)
                assert result==packet
            times.append(time.perf_counter_ns()-start)
        measured[name]=times
    from qualification import identity
    result=dict(passed=True,scope='OFFLINE_CONTROLLED_SAVED_PACKET_REPLAY_NO_LIVE_READS',runs=runs,
        packets=sum(r['packets'] for r in runs),nodes=total_nodes,validation_words=total_words,
        full_64k_bytes_equal=True,reference_saved_generation_table_and_read_order_equal=True,read_calls=total_reads,
        benchmark=dict(samples=len(samples),three_round_total_ns=measured,
            native_to_reference_median_ratio=statistics.median(measured['native'])/statistics.median(measured['reference']),
            limitation='Controlled sparse in-memory reader excludes real RPM costs; no game CPU, latency or FPS claim.'),
        metrics=new.metrics(),identity=identity())
    (HERE/'REPLAY_RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(result,ensure_ascii=False,indent=2))

if __name__=='__main__':main()
