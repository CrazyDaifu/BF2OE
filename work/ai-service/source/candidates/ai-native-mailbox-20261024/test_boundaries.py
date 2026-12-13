"""Only changed native packing boundaries; no game/native plan replay."""
import copy
import json
import struct
from types import SimpleNamespace
from fixtures import HERE,ROOT,components,records,saved_reader

def main():
    old,plan_module,new=components()
    folder=ROOT/'temp/runs/ai-joint-pipeline-20261024/1792779327666268700/round-1/local'
    slot,cookie,rid,packet=next(records(folder/'PACKETS.bin'));d=old.decode(packet)
    requests={r['request_id']:r for r in json.loads((folder/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))}
    request=requests[rid];base=d['result_node']-(d['node_count']-1)*44;allocation=base-old.NODES-old.SLOTS-slot*old.SIZE
    original=plan_module.build_plan(request,request['reply'],plan_module.load_geometry(folder/'before'),base,request['map_generation'])
    original_helper_old=old._PLAN_HELPER;original_helper_new=new._PLAN_HELPER;results=[]
    def execute(label,mutate=None,*,reject=True):
        p=copy.deepcopy(original);r=copy.deepcopy(request);reader=saved_reader(packet,old,allocation);state=dict(allocation=allocation,slot=slot)
        old._PLAN_HELPER=original_helper_old;new._PLAN_HELPER=original_helper_new
        if mutate:mutate(p,r,reader,state)
        observed=[];outputs=[]
        for module in (old,new):
            try:outputs.append(module.pack_plan(p,r,reader,state['allocation'],state['slot']));observed.append(None)
            except (ValueError,RuntimeError) as exc:observed.append((type(exc).__name__,str(exc)))
        if reject:assert observed[0] is not None and observed[1] is not None,(label,observed)
        else:assert observed==[None,None] and outputs[0]==outputs[1],(label,observed)
        results.append(dict(case=label,rejected=reject,errors=observed))
    execute('saved_high_address',reject=False)
    def rebase_config(p,r,reader,s):
        s['allocation']=0x10000000;newbase=old.slot_address(s['allocation'],slot)+old.NODES
        raw=bytearray.fromhex(p['node_bytes_hex'])
        for i in range(p['node_count']):
            parent=0 if i==0 else newbase+(i-1)*44;struct.pack_into('<2I',raw,i*44+8,parent,parent)
        p.update(nodes_base=newbase,result_node=newbase+(p['node_count']-1)*44,node_bytes_hex=raw.hex())
        reader.write(s['allocation']+old.GENERATION,reader.read(allocation+old.GENERATION,old.GEN_COUNT*old.GEN_STRIDE))
        p['request_echo'].update(config2c=0x600000,config30=0x610000,alternate_goals=[3,5,7],allowed_regions=[0,65535])
    execute('low_address_and_valid_configuration',rebase_config,reject=False)
    def helper_spans(spans):
        helper=SimpleNamespace(validation_spans=lambda p:dict(spans=spans))
        old._PLAN_HELPER=helper;new._PLAN_HELPER=helper
    def conflicting(p,r,reader,s):
        spans=original_helper_old.validation_spans(p)['spans'];x=spans[0];raw=bytearray.fromhex(x['expected_hex']);raw[0]^=1
        helper_spans(spans+[dict(x,expected_hex=raw.hex())])
    execute('conflicting_selected_words',conflicting)
    execute('word_capacity',lambda p,r,reader,s:helper_spans([dict(address=0x90000000,expected_hex=bytes(4097*4).hex())]))
    execute('encoded_range_byte_capacity',lambda p,r,reader,s:helper_spans([dict(address=0x90000000+i*8,expected_hex='01000000') for i in range(1366)]))
    execute('generation_drift',lambda p,r,reader,s:reader.write(allocation+old.GENERATION+8,struct.pack('<I',d['ready_sequence']+1)))
    def bad_node(p,r,reader,s):
        raw=bytearray.fromhex(p['node_bytes_hex']);struct.pack_into('<I',raw,20,0x7fc00000);p['node_bytes_hex']=raw.hex()
    execute('nonfinite_node',bad_node)
    costptr=struct.unpack_from('<I',packet,old.COSTS)[0]
    execute('cost_record_changed',lambda p,r,reader,s:reader.write(costptr,struct.pack('<I',p['full_cost_bits'][0]^1)))
    execute('cost_vector_bounds',lambda p,r,reader,s:reader.write(d['cost_object']+12,struct.pack('<I',d['cost_end']-4)))
    execute('unsorted_configuration',lambda p,r,reader,s:p['request_echo'].update(config2c=0x600000,alternate_goals=[7,3]))
    def failed_read(p,r,reader,s):
        def fail(address,size):raise RuntimeError('fixture reader failure retained')
        reader.read=fail
    execute('reader_exception_exposed',failed_read)
    def short_read(p,r,reader,s):reader.read=lambda address,size:bytes(size-1)
    execute('short_reader_exposed',short_read)
    old._PLAN_HELPER=original_helper_old;new._PLAN_HELPER=original_helper_new
    from qualification import identity
    result=dict(passed=True,scope='CONTROLLED_PACKING_BOUNDARIES_NOT_LIVE_MEMORY',cases=len(results),results=results,
        high_allocation=allocation,identity=identity())
    (HERE/'BOUNDARY_RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(result,indent=2))

if __name__=='__main__':main()
