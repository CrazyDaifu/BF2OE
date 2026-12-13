"""Ten actual ready admissions, narrow mutations, three worker→plan/oracle cases."""
import copy
import importlib.util
import json
from pathlib import Path
import struct
import time

HERE=Path(__file__).resolve().parent
SOURCE=HERE.parents[2]/'temp/runs/ai-joint-cost-20261024/1792808970947920800/round-1/local'

def load(name,path):
    s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m

controller=load('_material_test_controller',HERE/'controller.py')
plan=load('_material_test_plan',HERE/'plan.py')
oracle=load('_material_test_oracle',HERE/'oracle_plan.py')
material=controller.material

def rejected(fn,text=None):
    try:fn()
    except (ValueError,RuntimeError,OSError) as exc:
        if text:assert text in str(exc),(text,str(exc))
        return str(exc)
    raise AssertionError('expected material rejection')

class NoLiveReads:
    def __init__(self):self.calls=[]
    def read(self,a,n):self.calls.append((a,n));raise AssertionError('new material handling read live memory')

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    geometry=plan.load_geometry(SOURCE/'before');entry=geometry['entry'];raw=geometry['raw'];key=entry['tree'],entry['cost_object']
    mapping=dict(entry=entry,generation=1,graph=SOURCE/'before/map-0-persistent.bin',
        rows=[struct.unpack_from('<BBHI',raw['polygons'],i) for i in range(0,len(raw['polygons']),20)],
        cost_bits=list(struct.unpack('<'+'I'*(len(raw['costs'])//4),raw['costs'])))
    requests=json.loads((SOURCE/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))
    rejected_rows=[r for r in requests if r.get('not_dispatched')=='endpoint_row_changed'];assert len(rejected_rows)==10
    reader=NoLiveReads();tracker=controller.Tracker({key:mapping},0,reader);sent={};stamp=0
    def now():
        nonlocal stamp
        stamp+=1;return dict(tsc=stamp,aux=0,host_ns=stamp)
    def submit(map_key,batch,jobs):
        assert map_key==key;sent[batch]=copy.deepcopy(jobs);return True
    admissions=[]
    for old in rejected_rows:
        tracker.process([old['input_event'],old['ready_event']],submit,now)
        r=tracker.requests[old['request_id']];patches=r['material_overrides'];assert len(patches)==1 and patches[0]==dict(polygon=3962,before=0,after=1)
        assert sent[r['batch_id']][0]['material_overrides']==patches
        view,patches=material.geometry_view(r,geometry,dict(material_overrides=patches))
        assert isinstance(view['raw']['polygons'],bytearray) and view is not geometry
        expected=bytearray(raw['polygons']);expected[3962*20+1]=1;assert view['raw']['polygons']==expected
        assert all(view['raw'][k] is raw[k] for k in raw if k!='polygons')
        role='start' if r['start']==3962 else 'goal'
        admissions.append(dict(request_id=r['request_id'],patches=patches,role=role,job_echo_saved=True,only_material_byte_changed=True))
    assert not reader.calls and sum(x['role']=='start' for x in admissions)==1
    boundaries=['ten_actual_ready_changes_admitted_without_live_reads_or_shared_geometry_mutation']
    r=copy.deepcopy(tracker.requests[rejected_rows[0]['request_id']]);event=r['ready_event'];before=copy.deepcopy(event)
    for name,field,mask in (('degree','w9',1),('region','w9',0x10000),('first','w10',1),('cost','w12',1),('tree','w1',4),('cost_object','w13',4)):
        changed=dict(event);changed[field]^=mask
        reason=controller.Tracker({key:mapping},0,reader)._compatible(copy.deepcopy(r),changed,mapping)
        assert reason is not None,name
    boundaries.append('degree_region_first_cost_tree_and_cost_object_changes_still_rejected')
    changed=dict(event);changed['w9']=(changed['w9']&~0xff00)|0xff00
    rejected(lambda:material.from_ready(r,changed,mapping),'outside_cost');boundaries.append('material_outside_owned_cost_table_rejected')
    patches=r['material_overrides']
    invalid=[None,patches*3,[dict(patches[0],before=1)],[dict(patches[0],after=0)],
        [dict(patches[0],polygon=0)],[dict(patches[0],after=True)],[dict(patches[0],extra=1)],patches*2]
    for value in invalid:rejected(lambda v=value:material.canonical(v,r['start'],r['goal'],mapping['rows'],len(mapping['cost_bits'])))
    boundaries.append('missing_oversize_wrong_before_noop_nonendpoint_bool_extra_duplicate_patches_rejected')
    rejected(lambda:material.geometry_view(dict(r,material_overrides=[]),geometry,dict(material_overrides=[])),'ready_binding')
    rejected(lambda:material.geometry_view(r,geometry,{}),'shape')
    rejected(lambda:material.geometry_view(r,geometry,dict(material_overrides=[dict(patches[0],after=2)])),'worker_material_echo')
    boundaries.append('request_and_reply_must_exactly_echo_ready_bound_patch_even_empty')
    # An unchanged request gets the original geometry object with no array copy.
    plain=copy.deepcopy(r);e=dict(event)
    for pid,rowkey,firstkey,costkey in ((r['start'],'w7','w8','w11'),(r['goal'],'w9','w10','w12')):
        degree,mat,region,first=mapping['rows'][pid];e[rowkey]=degree|mat<<8|region<<16;e[firstkey]=first;e[costkey]=mapping['cost_bits'][mat]
    plain['ready_event']=e;plain['material_overrides']=[]
    same,zero=material.geometry_view(plain,geometry,dict(material_overrides=[]));assert same is geometry and not zero
    boundaries.append('unchanged_endpoints_reuse_baseline_geometry_without_copy')
    # Both distinct endpoints may change; order remains polygon-sorted.
    both=copy.deepcopy(plain);e=dict(both['ready_event'])
    for pid,rowkey,costkey in ((r['start'],'w7','w11'),(r['goal'],'w9','w12')):
        previous=mapping['rows'][pid][1];after=1 if previous==0 else 0;e[rowkey]=(e[rowkey]&~0xff00)|(after<<8);e[costkey]=mapping['cost_bits'][after]
    both['ready_event']=e;both['material_overrides']=material.from_ready(both,e,mapping)
    assert len(both['material_overrides'])==2 and both['material_overrides']==sorted(both['material_overrides'],key=lambda p:p['polygon'])
    reversed_patches=list(reversed(both['material_overrides']))
    rejected(lambda:material.canonical(reversed_patches,both['start'],both['goal'],mapping['rows'],len(mapping['cost_bits'])))
    boundaries.append('two_endpoint_sorted_patch_supported_unsorted_rejected')
    same_endpoint=copy.deepcopy(both);same_endpoint['start']=same_endpoint['goal'];e=dict(e);e['w5']=e['w6'];e['w7']=e['w9'];e['w8']=e['w10'];e['w11']=e['w12']
    assert len(material.from_ready(same_endpoint,e,mapping))==1
    e['w7']=(e['w7']&~0xff00)|(((e['w9']>>8&255)^1)<<8);e['w11']=mapping['cost_bits'][e['w7']>>8&255]
    rejected(lambda:material.from_ready(same_endpoint,e,mapping),'conflict');boundaries.append('same_polygon_endpoints_deduplicate_or_reject_conflicting_observations')
    # Reuse the new worker only for three host integration cases; its own full
    # ten-case worker/numeric qualification is not repeated here.
    worker=load('_material_test_worker_service',HERE.parent/'ai-worker-material-20261024/service.py')
    service=worker.Service(HERE.parent/'ai-worker-material-20261024/local_worker.exe',mapping['graph'],2,1,worker.Clock())
    selected=[11867,11871,next(x['request_id'] for x in admissions if x['role']=='start')]
    pending={};answers={};worker_cases=[]
    try:
        for rid in selected:
            req=tracker.requests[rid];batch=req['batch_id'];assert service.submit(batch,sent[batch]);pending[batch]=rid
        deadline=time.monotonic()+20
        while pending and time.monotonic()<deadline:
            for envelope in service.drain():
                batch=envelope['result']['batch_id'];rid=pending.pop(batch);tracker.receive(key,envelope);answers[rid]=envelope['result']['results'][0]
            if pending:time.sleep(.005)
        assert not pending,'new material worker timed out'
        mailbox=load('_material_test_owned_mailbox',HERE.parent/'ai-owned-cost-host-20261024/mailbox.py');mailbox._PLAN_HELPER=plan
        for index,rid in enumerate(selected):
            req=tracker.requests[rid];answer=answers[rid];assert answer['status']=='found'
            allocation=0x30000000;slot=index;base=mailbox.slot_address(allocation,slot)+mailbox.NODES
            current=plan.build_plan(req,answer,geometry,base,1);reference=oracle.build_plan(req,answer,geometry,base,1)
            assert current['node_bytes_hex']==reference['node_bytes_hex'] and current['full_cost_bits']==reference['full_cost_bits']
            assert current['request_echo']['material_overrides']==req['material_overrides']
            context=next(x for x in current['path_contexts'] if x['polygon']==3962);assert context['material']==1
            table=bytearray(2048);ready=req['ready_event'];echo=current['request_echo']
            struct.pack_into('<8I',table,0,req['resource'],ready['tid'],ready['sequence'],echo['owner'],0x20000800,0x20000900,echo['manager'],1)
            class GenOnly:
                def __init__(self):self.trace=[]
                def read(self,a,n):self.trace.append((a,n));assert (a,n)==(allocation+mailbox.GENERATION,2048);return bytes(table)
            gen=GenOnly();packet=mailbox.pack_plan(current,req,gen,allocation,slot);prepared=mailbox.prepare(current,req,packet)
            assert len(gen.trace)==1 and prepared['cost_descriptor']==current['owned_cost_descriptor']
            address=entry['pointers']['polygons']+3962*20;words=dict(mailbox.decode_checks(packet));assert (words[address]>>8&255)==1
            worker_cases.append(dict(request_id=rid,status='found',nodes=current['node_count'],patches=req['material_overrides'],
                independent_old_native_node_bytes_equal=True,owner_expected_material_byte=1,GEN_only_pack=True,CST1_expected_prepared=True))
        # A changed/missing worker patch is refused before mutating reply state.
        req=tracker.requests[selected[0]];batch=req['batch_id'];answer=answers[selected[0]]
        for value in (None,[],[dict(answer['material_overrides'][0],after=True)]):
            bad=copy.deepcopy(answer)
            if value is None:bad.pop('material_overrides')
            else:bad['material_overrides']=value
            envelope=dict(result=dict(batch_id=batch,graph_generation=1,results=[bad]),received=now())
            rejected(lambda:tracker.receive(key,envelope))
        boundaries.append('controller_rejects_missing_changed_and_boolean_reply_patch')
    finally:
        service.finish();finish=dict(service.metrics(),exit_code=service.process.returncode,cleanup_completed=True)
        assert finish['quit_acknowledged'] and finish['exit_code']==0
        plan.close([geometry]);oracle.close([geometry])
    assert not reader.calls
    from qualification import identity
    result=dict(passed=True,identity=identity(),scope='SAVED_GAME_READY_INPUTS_AND_ISOLATED_MATERIAL_WORKER_TO_HOST_PLAN_NOT_GAME_ADOPTION',
        admissions=admissions,boundaries=boundaries,worker_cases=worker_cases,worker_finish=finish,plan_metrics=plan.metrics(),additional_material_RPM=0,
        limitations=['Only endpoint observations are patched; no full material/cost/map epoch or nonendpoint freshness.',
            'Old native numeric mathematics validates the same patched owned inputs after worker computation; it is not the new worker as its own oracle.',
            'Original owner full path/CST1 and lifecycle need separate integrated native target/game evidence.'])
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(passed=True,identity=result['identity'],receipt=str(out/'RESULT.json'),scope=result['scope']),indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,receipt=str(out/'RESULT.json'),admissions=len(admissions),boundaries=len(boundaries),worker_cases=worker_cases)))

if __name__=='__main__':main()
