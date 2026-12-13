"""Small exact saved-packet models. No live game access."""
import importlib.util
import json
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
RUN=ROOT/'temp/runs/ai-joint-terminal-20261024/1792787124641069900/round-1/local'

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

base=load('local_batch_fixture_reference',HERE.parent/'ai-native-mailbox-20261024/fixtures.py')
old=load('local_batch_reference_mailbox',HERE.parent/'ai-native-mailbox-20261024/mailbox.py')
plan_module=load('local_batch_plan',HERE.parent/'ai-native-plan-20261024/plan.py')
new=load('local_read_batch_mailbox',HERE/'mailbox.py')
old._PLAN_HELPER=plan_module;new._PLAN_HELPER=plan_module

def samples():
    requests={r['request_id']:r for r in json.loads((RUN/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))}
    snapshot=json.loads((RUN/'before/SNAPSHOT.json').read_text(encoding='utf-8-sig'))
    geometries={(e['tree'],e['cost_object']):plan_module.load_geometry(RUN/'before',i) for i,e in enumerate(snapshot['maps'])}
    records=list(base.records(RUN/'PACKETS.bin'))
    # Four distinct path shapes, including the longest saved path. Selection
    # is metadata-only; this is deliberately not a many-thousand packet replay.
    indices=sorted(set((0,len(records)//2,len(records)-1,max(range(len(records)),key=lambda i:struct.unpack_from('<I',records[i][3],48)[0]))))
    result=[]
    for index in indices:
        slot,cookie,rid,packet=records[index];d=old.decode(packet)
        nodes=d['result_node']-(d['node_count']-1)*44;allocation=nodes-old.NODES-old.SLOTS-slot*old.SIZE
        request=requests[rid]
        plan=plan_module.build_plan(request,request['reply'],geometries[request['tree'],request['cost_object']],nodes,request['map_generation'])
        reader=base.saved_reader(packet,old,allocation)
        reader.fixture_readable=lambda address,size,r=reader:address>>12==(address+size-1)>>12 and address>>12 in r.pages
        result.append(dict(index=index,slot=slot,rid=rid,packet=packet,plan=plan,request=request,allocation=allocation,reader=reader))
    return result

def write_image(path,reader):
    with Path(path).open('wb') as f:
        f.write(struct.pack('<8sI',b'LRBFIX01',len(reader.pages)))
        for page,data in sorted(reader.pages.items()):f.write(struct.pack('<I',page<<12));f.write(data)
