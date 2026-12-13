"""Focused saved-game replay and canonical relocation checks; no game access."""
import copy
import importlib.util
import json
from pathlib import Path
import struct
import time
import service
import plan
import qualification
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
def load(name,path):
    s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
old=load('prepared_reference_plan',HERE.parent/'ai-native-plan-20261024/plan.py')
fixture=load('prepared_boundary_geometry',HERE.parent/'ai-native-plan-20261024/test_boundaries.py')
legacy=load('prepared_reference_worker',HERE.parent/'ai-worker-local-terminal-20261024/service.py')
def wait(worker):
    until=time.monotonic()+30
    while time.monotonic()<until:
        result=worker.drain()
        if result:return result[0]['result']['results']
        time.sleep(.001)
    raise TimeoutError('prepared worker response')
def serve(graph,jobs,threads=4,module=service,exe=None):
    generation=struct.unpack_from('<Q',Path(graph).read_bytes(),32)[0]
    worker=module.Service(exe or HERE/'local_worker.exe',graph,threads,generation,module.Clock())
    try:
        assert worker.submit(1,jobs);answers=wait(worker);worker.finish()
        assert worker.acknowledged and worker.process.returncode==0
        return answers,worker.metrics()
    finally:
        if not worker.closed:worker.abort()
def graph_file(path,geometry,generation):
    e=geometry['entry'];c=e['counts'];raw=geometry['raw']
    path.write_bytes(struct.pack('<8s6IQ',b'PASTAR01',c['polygons'],c['vertices'],c['vertex_indices'],c['neighbors'],e['cost_count'],0,generation)+b''.join(raw[k] for k in ('polygons','vertices','vertex_indices','neighbors','costs')))
def compare(r,a,g,base):
    expected=old.build_plan(r,a,g,base,r['map_generation']);got=plan.build_plan(r,a,g,base,r['map_generation'])
    # Scope/limitations explicitly describe the changed execution location.
    if any(got[k]!=expected[k] for k in expected if k not in ('scope','limitations')):
        keys=[k for k in expected if got[k]!=expected[k] and k not in ('scope','limitations')]
        raise AssertionError(('prepared plan differs',r['request_id'],keys))
    assert old.validation_spans(expected)==plan.validation_spans(got)
    return got
def saved_replay(out):
    folder=ROOT/'temp/runs/ai-joint-owned-20261024/1792789088676835400/round-1/local'
    rows=json.loads((folder/'STREAM_REQUESTS.json').read_text(encoding='utf-8'))
    found=[r for r in rows if r.get('reply',{}).get('status')=='found' and 2<=len(r['reply']['polygon_path'])<=201]
    ordered=sorted(found,key=lambda r:len(r['reply']['polygon_path']))
    samples=[]
    for i in range(24):
        r=ordered[round(i*(len(ordered)-1)/23)]
        if r not in samples:samples.append(r)
    negatives=[r for r in rows if r.get('reply',{}).get('status')=='negative_goal'][:2]
    selected=samples+negatives
    answers,metrics=serve(folder/'before/map-0-persistent.bin',selected)
    before_answers,before_metrics=serve(folder/'before/map-0-persistent.bin',selected,module=legacy,exe=HERE.parent/'ai-worker-local-terminal-20261024/local_worker.exe')
    for before,after in zip(before_answers,answers):
        for key in ('status','terminal_reason','terminal_polygon','cost','expansions','updates','reopens','path_hash','polygon_path','portal_steps'):
            assert before[key]==after[key],('RES1 to RES3',before['request_id'],key)
    g=old.load_geometry(folder/'before');count=0
    for r,a in zip(selected,answers):
        before=r['reply']
        for k in ('status','terminal_reason','terminal_polygon','cost','expansions','updates','reopens','path_hash','polygon_path','portal_steps'):
            assert a[k]==before[k],(r['request_id'],k)
        if a['status']=='negative_goal':
            assert a['prepared_status']=='not_found' and not a['prepared_node_bytes_hex']
            assert (a['goal_material'],a['goal_cost_bits'])==(before['goal_material'],before['goal_cost_bits']);continue
        assert a['prepared_status']=='ready'
        for slot,base in ((0,0x10000),(3,0x90074400),(7,0xFFFED000)):
            compare(r,a,g,base);count+=1
    sample=next((r,a) for r,a in zip(selected,answers) if a['status']=='found')
    r,a=sample;prepared=plan.build_plan(r,a,g,0xB0004400,r['map_generation'])
    assert plan.validate_current(prepared,plan._echo(r),g,r['map_generation'],canceled=False,retired=False,debug_recompute=True)
    try:plan.validate_current(prepared,plan._echo(r),g,r['map_generation'],canceled=False,retired=False)
    except ValueError:pass
    else:raise AssertionError('implicit host numeric recomputation enabled')
    old.close([g]);plan.close([g])
    prepared_bytes=sum(a['prepared_numeric_wire_bytes'] for a in answers)
    full_bytes=sum(a['prepared_node_count']*44 for a in answers)
    assert prepared_bytes*44==full_bytes*20
    extra=sum(2+len(a['prepared_status'])+4+a['prepared_numeric_wire_bytes'] for a in answers)
    assert metrics['response_bytes']-before_metrics['response_bytes']==extra
    return dict(source_run=str(folder),requests=len(selected),success_requests=len(samples),negative_requests=len(negatives),node_counts=sorted({len(r['reply']['polygon_path']) for r in samples}),exact_plans=count,prepared_numeric_wire_bytes=prepared_bytes,equivalent_full_node_bytes=full_bytes,
        res1_reference_response_bytes=before_metrics['response_bytes'],res3_response_bytes=metrics['response_bytes'],res3_extra_response_bytes=extra,
        request_bytes_equal=metrics['request_bytes']==before_metrics['request_bytes'],metrics=metrics)
def synthetic(out):
    cases=[];valid=[]
    for i,options in enumerate(({},dict(flag=1,mode=1),dict(flag=255,mode=1,scale=2**-8),dict(flag=256,mode=1,scale=2**12),dict(negative_start=True),dict(configured=True))):
        r,_,g=fixture.fixture(old,**options);graph=out/f'synthetic-{i}.bin';graph_file(graph,g,3)
        answers,_=serve(graph,[r]);a=answers[0];assert a['status']=='found';compare(r,a,g,0xA0004400)
        valid.append((r,a,g));cases.append(dict(kind='synthetic',options=options,status=a['status']))
    # Actual alternate terminal: true goal is negative but an earlier legal alternative succeeds.
    r,_,g=fixture.fixture(old);g['raw']['costs']=struct.pack('<3f',1.,1.25,-1.)
    r.update(config2c=0x900000,alternate_goals=[1]);r['ready_event']['w12']=0xBF800000
    graph=out/'alternate.bin';graph_file(graph,g,3);a=serve(graph,[r])[0][0]
    assert a['terminal_reason']=='alternate_goal' and a['terminal_polygon']==1;compare(r,a,g,0x90004400);cases.append(dict(kind='alternate_terminal'))
    # Four-thread jobs retain independent XYZ/flag/config and per-job prepared arrays.
    r,a,g=valid[1];graph=out/'threaded.bin';graph_file(graph,g,3);jobs=[]
    for i in range(60):
        j=copy.deepcopy(r);j.update(request_id=1000+i,generation=2000+i,flag34=i%2)
        j['xyz_bits'][0]=struct.unpack('<I',struct.pack('<f',i*.001))[0]
        jobs.append(j)
    answers,_=serve(graph,jobs)
    for j,a in zip(jobs,answers):
        j['ready_event']=dict(r['ready_event']);compare(j,a,g,0xB0004400)
    cases.append(dict(kind='four_threads_independent_preparation',jobs=60))
    # Canonical bytes are accepted only with the expected shape, bounds and finite values.
    r,a,g=valid[0]
    for label,offset,value in (('pointer_injection',8,0xDEADBEEF),('wrong_polygon',16,999),('nonfinite_cost',44+20,0x7F800000),('reserved_word',0,1),('wrong_depth',44+28,19)):
        bad=copy.deepcopy(a);raw=bytearray.fromhex(a['prepared_node_bytes_hex']);struct.pack_into('<I',raw,offset,value);bad['prepared_node_bytes_hex']=raw.hex()
        try:plan.build_plan(r,bad,g,0x90004400,3)
        except ValueError:pass
        else:raise AssertionError('corrupt prepared node accepted: '+label)
        cases.append(dict(kind='rejection',label=label))
    for label,base in (('unaligned',0x90004401),('overflow',0xFFFFFFE0)):
        try:plan.build_plan(r,a,g,base,3)
        except ValueError:pass
        else:raise AssertionError('relocation bound accepted')
        cases.append(dict(kind='relocation_rejection',label=label))
    for _,_,geometry in valid:old.close([geometry]);plan.close([geometry])
    return cases
def long_chain(out):
    result={}
    for np in (201,202):
        raw=dict(polygons=b''.join(struct.pack('<BBHI3f',1,0,0,i,0,1,0) for i in range(np)),vertices=b''.join(struct.pack('<3f',i,0,0) for i in range(np)),vertex_indices=struct.pack('<'+'I'*np,*range(np)),neighbors=struct.pack('<'+'I'*np,*list(range(1,np)),0xFFFFFFFF),costs=struct.pack('<f',1.))
        entry=dict(tree=0x100000,cost_object=0x200000,cost_count=1,counts=dict(polygons=np,vertices=np,vertex_indices=np,neighbors=np),pointers=dict(polygons=0x300000,vertices=0x400000,vertex_indices=0x500000,neighbors=0x600000))
        g=dict(entry=entry,raw=raw);graph=out/f'chain-{np}.bin';graph_file(graph,g,7)
        r=dict(request_id=np,generation=np,start=0,goal=np-1,xyz_bits=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,np-1,0,0))),config2c=0,config30=0,flag34=0,slope_mode=1,alternate_goals=[],allowed_regions=[])
        a=serve(graph,[r])[0][0];assert a['status']=='found' and len(a['polygon_path'])==np
        assert a['prepared_status']==('ready' if np==201 else 'path_capacity')
        if np==201:
            r.update(map_generation=7,resource=0x700000,manager=0x800000,owner=9,tree=entry['tree'],cost_object=entry['cost_object'])
            words=[r['resource'],r['tree'],np,entry['pointers']['polygons'],entry['pointers']['neighbors'],0,np-1,1,0,1,np-1,0x3F800000,0x3F800000,r['cost_object']]
            r['ready_event']={f'w{i}':v for i,v in enumerate(words)};compare(r,a,g,0xF1004400)
        else:assert not a['prepared_node_bytes_hex']
        result[str(np)]=a['prepared_status'];old.close([g]);plan.close([g])
    return result
def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    replay=saved_replay(out);cases=synthetic(out);chain=long_chain(out)
    assert plan.metrics()['native_build_ns']==0
    result=dict(passed=True,identity=qualification.identity(),replay=replay,boundaries=cases,chain=chain,plan_metrics=plan.metrics(),scope='Saved owned input / x86 worker preparation / exact prior host-plan equality; not gameplay or FPS')
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(dict(passed=True,result=str(out/'RESULT.json'),replay=replay['requests'],boundaries=len(cases),chain=chain)))
if __name__=='__main__':main()
