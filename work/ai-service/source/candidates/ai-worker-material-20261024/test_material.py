"""Real worker processes, request-local overlays and independent frozen oracles."""
import copy
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import service
import qualification

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
BASE=HERE.parent/'ai-worker-prepared-20261024'

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m

reference=load('_material_frozen_service',BASE/'service.py')
oracle=load('_material_independent_numeric_oracle',BASE/'debug_oracle.py')
old_plan=load('_material_context_reference',HERE.parent/'ai-native-plan-20261024/plan.py')
KEYS=('status','terminal_reason','terminal_polygon','cost','expansions','updates','reopens',
      'path_hash','polygon_path','portal_steps','prepared_status','prepared_node_bytes_hex')

def wait(worker):
    limit=time.monotonic()+15
    while time.monotonic()<limit:
        result=worker.drain()
        if result:return result[0]['result']['results']
        time.sleep(.001)
    raise TimeoutError('material worker reply')

def serve(graph,jobs,threads=4,module=service,exe=None):
    generation=struct.unpack_from('<Q',Path(graph).read_bytes(),32)[0]
    worker=module.Service(exe or HERE/'local_worker.exe',graph,threads,generation,module.Clock())
    try:
        assert worker.submit(1,jobs);answers=wait(worker);worker.finish()
        assert worker.acknowledged and worker.process.returncode==0
        return answers,worker.metrics()
    finally:
        if not worker.closed:worker.abort()

def graph_file(path,raw,generation=7):
    np=len(raw['polygons'])//20;nv=len(raw['vertices'])//12;ni=len(raw['vertex_indices'])//4
    nn=len(raw['neighbors'])//4;nc=len(raw['costs'])//4
    path.write_bytes(struct.pack('<8s6IQ',b'PASTAR01',np,nv,ni,nn,nc,0,generation)+
        b''.join(raw[k] for k in ('polygons','vertices','vertex_indices','neighbors','costs')))
    return path

def patched_raw(raw,patches):
    result=dict(raw);rows=bytearray(raw['polygons'])
    for patch in patches:
        assert rows[patch['polygon']*20+1]==patch['before']
        rows[patch['polygon']*20+1]=patch['after']
    result['polygons']=bytes(rows);return result

def job(rid=1,start=0,goal=2,patches=None,flag=0,mode=1):
    return dict(request_id=rid,generation=rid+100,start=start,goal=goal,
        xyz_bits=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,2.8,.3,1))),
        config2c=0,config30=0,flag34=flag,slope_mode=mode,alternate_goals=[],allowed_regions=[],
        material_overrides=copy.deepcopy(patches or []))

def geometry(raw):
    return dict(raw=raw,entry=dict(cost_count=len(raw['costs'])//4,counts=dict(
        polygons=len(raw['polygons'])//20,vertices=len(raw['vertices'])//12,
        vertex_indices=len(raw['vertex_indices'])//4,neighbors=len(raw['neighbors'])//4)))

def synthetic_raw(materials=(1,1,0)):
    # A three-polygon directed chain; the start and goal materials are endpoints.
    return dict(polygons=b''.join(struct.pack('<BBHI3f',3,m,10+i,i*3,0.,1.-i*.01,i*.005) for i,m in enumerate(materials)),
        vertices=struct.pack('<12f',0,0,0,1,.1,.7,2,0,1,3,.2,1.4),
        vertex_indices=struct.pack('<9I',0,1,2,1,2,3,1,2,3),
        neighbors=struct.pack('<9I',1,0xFFFFFFFF,0xFFFFFFFF,2,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF),
        costs=struct.pack('<3f',-1.,1.,1.25))

def numeric_check(j,answer,raw):
    if answer['status']!='found' or answer['prepared_status']!='ready':return 0
    owned=patched_raw(raw,j['material_overrides']);g=geometry(owned)
    contexts={p:old_plan._context(g,p) for p in set(answer['polygon_path'])}
    costs=struct.unpack('<'+str(len(raw['costs'])//4)+'f',raw['costs'])
    _,expected=oracle._nodes(j,answer['polygon_path'],answer['portal_steps'],contexts,costs,0x10000)
    assert expected==bytes.fromhex(answer['prepared_node_bytes_hex'])
    return len(answer['polygon_path'])

def compare_reference(j,answer,raw,out,label):
    owned=patched_raw(raw,j['material_overrides'])
    path=graph_file(out/(label+'-physical.bin'),owned)
    ref_job=dict(j);ref_job.pop('material_overrides')
    expected,_=serve(path,[ref_job],module=reference,exe=BASE/'local_worker.exe')
    for key in KEYS:assert answer[key]==expected[0][key],(label,key,answer[key],expected[0][key])
    assert answer['material_overrides']==j['material_overrides']
    return numeric_check(j,answer,raw)

def synthetic(out):
    cases=[];numeric_nodes=0
    specs=[('goal_reopen',(1,1,0),[dict(polygon=2,before=0,after=1)],'found'),
        ('goal_close',(1,1,1),[dict(polygon=2,before=1,after=0)],'negative_goal'),
        ('start_reopen',(0,1,1),[dict(polygon=0,before=0,after=1)],'found'),
        ('start_close',(1,1,1),[dict(polygon=0,before=1,after=0)],'found'),
        ('two_reopen',(0,1,0),[dict(polygon=0,before=0,after=1),dict(polygon=2,before=0,after=1)],'found'),
        ('same_polygon_close',(1,1,1),[dict(polygon=0,before=1,after=0)],'found')]
    for n,(label,materials,patches,status) in enumerate(specs):
        raw=synthetic_raw(materials);path=graph_file(out/(label+'.bin'),raw)
        j=job(n+1,goal=0 if label=='same_polygon_close' else 2,patches=patches,flag=255)
        answers,_=serve(path,[j]);a=answers[0];assert a['status']==status
        numeric_nodes+=compare_reference(j,a,raw,out,label)
        if status=='negative_goal':assert a['goal_material']==0 and a['goal_cost_bits']==0xBF800000
        if label=='same_polygon_close':assert a['terminal_reason']=='same_polygon' and len(a['polygon_path'])==1
        cases.append(dict(case=label,status=a['status'],patches=patches))
    # Alternate-goal and region inputs are still owned values, not overridden.
    raw=synthetic_raw((1,1,1));path=graph_file(out/'alternate.bin',raw)
    j=job(20,patches=[dict(polygon=2,before=1,after=0)])
    j.update(config2c=0x100000,alternate_goals=[1],config30=0x200000,allowed_regions=[11,12])
    a=serve(path,[j])[0][0];assert a['terminal_reason']=='alternate_goal' and a['terminal_polygon']==1
    numeric_nodes+=compare_reference(j,a,raw,out,'alternate');cases.append(dict(case='owned_alternate_and_region',status=a['status']))
    # Different endpoint materials and slope flags within one concurrent batch.
    raw=synthetic_raw((1,1,0));path=graph_file(out/'threaded.bin',raw);initial=path.read_bytes()
    variants=([],[dict(polygon=2,before=0,after=1)],[dict(polygon=0,before=1,after=0),dict(polygon=2,before=0,after=2)])
    jobs=[job(100+i,patches=variants[i%3],flag=(0,1,255,256)[i%4],mode=i%2) for i in range(96)]
    for j in jobs:j['xyz_bits'][0]=struct.unpack('<I',struct.pack('<f',(j['request_id']%7)*.001))[0]
    worker=service.Service(HERE/'local_worker.exe',path,4,7,service.Clock())
    try:
        assert worker.submit(1,jobs);answers=wait(worker)
        # A second empty-overlay request proves no previous job changed Graph.
        empty=job(999,patches=[]);assert worker.submit(2,[empty]);again=wait(worker)[0]
        worker.finish();assert worker.metrics()['completed_batches']==2 and again['status']=='negative_goal'
    finally:
        if not worker.closed:worker.abort()
    # Independent old worker consumes physical graphs for each patch+flag group.
    grouped={}
    for j,a in zip(jobs,answers):
        key=(j['request_id']%3,j['flag34'],j['slope_mode'])
        grouped.setdefault(key,[]).append((j,a))
    for n,group in enumerate(grouped.values()):
        rr=patched_raw(raw,group[0][0]['material_overrides']);gp=graph_file(out/f'threaded-ref-{n}.bin',rr)
        expected,_=serve(gp,[{k:v for k,v in j.items() if k!='material_overrides'} for j,a in group],module=reference,exe=BASE/'local_worker.exe')
        for (j,a),ref in zip(group,expected):
            assert a['material_overrides']==j['material_overrides']
            for key in KEYS:assert a[key]==ref[key],('threaded',j['request_id'],key)
            numeric_nodes+=numeric_check(j,a,raw)
    assert path.read_bytes()==initial
    cases.append(dict(case='four_threads_mixed_overlays_and_following_empty_batch',jobs=96,groups=len(grouped),input_file_unchanged=True))
    return dict(cases=cases,numeric_nodes_exact=numeric_nodes)

def saved_replay(out):
    source=ROOT/'temp/runs/ai-joint-cost-20261024/1792808970947920800/round-1/local'
    rows=json.loads((source/'STREAM_REQUESTS.json').read_text());snapshot=json.loads((source/'before/SNAPSHOT.json').read_text())
    entry=snapshot['maps'][0];raw={k:(source/'before'/entry['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
    path=graph_file(out/'saved.bin',raw)
    static=[r for r in rows if r.get('reply',{}).get('status')=='found']
    static=sorted(static,key=lambda r:len(r['reply']['polygon_path']))
    chosen=[static[i] for i in (0,len(static)//3,2*len(static)//3,len(static)-1)]
    chosen+=next(([r] for r in rows if r.get('reply',{}).get('status')=='negative_goal'),[])
    answers,_=serve(path,chosen)
    reference_answers,_=serve(path,chosen,module=reference,exe=BASE/'local_worker.exe')
    for a,b in zip(answers,reference_answers):
        assert a['material_overrides']==[]
        for k in KEYS:assert a[k]==b[k],('static replay',a['request_id'],k)
    # Actual endpoint material changes from the latest user game, not invented IDs.
    reopened=[];numeric_nodes=0
    for r in rows:
        if r.get('not_dispatched')!='endpoint_row_changed':continue
        j=copy.deepcopy(r);patches=[]
        for endpoint,word in (('start',7),('goal',9)):
            poly=r[endpoint];old=raw['polygons'][poly*20+1];new=(r['ready_event']['w'+str(word)]>>8)&255
            if old!=new:patches.append(dict(polygon=poly,before=old,after=new))
        j['material_overrides']=sorted(patches,key=lambda x:x['polygon'])
        a=serve(path,[j])[0][0]
        numeric_nodes+=compare_reference(j,a,raw,out,'saved-'+str(r['request_id']))
        reopened.append(dict(request_id=r['request_id'],patches=j['material_overrides'],status=a['status'],nodes=len(a['polygon_path'])))
    return dict(source=str(source),static_requests=len(chosen),static_node_sizes=[len(a['polygon_path']) for a in answers],
        actual_endpoint_changes=reopened,numeric_nodes_exact=numeric_nodes)

def invalid_inputs(out):
    raw=synthetic_raw((1,1,1));path=graph_file(out/'invalid.bin',raw);worker=service.Service(HERE/'local_worker.exe',path,2,7,service.Clock())
    patches=[('too_many',[dict(polygon=0,before=1,after=0)]*3),
        ('duplicate',[dict(polygon=0,before=1,after=0)]*2),
        ('unsorted',[dict(polygon=2,before=1,after=0),dict(polygon=0,before=1,after=0)]),
        ('nonendpoint',[dict(polygon=1,before=1,after=0)]),
        ('outside_polygon',[dict(polygon=99,before=1,after=0)]),
        ('outside_cost',[dict(polygon=2,before=1,after=3)]),
        ('baseline_conflict',[dict(polygon=2,before=0,after=2)]),
        ('no_op',[dict(polygon=2,before=1,after=1)]),
        ('negative',[dict(polygon=2,before=1,after=-1)]),
        ('bool',[dict(polygon=2,before=1,after=False)]),
        ('float',[dict(polygon=2,before=1,after=0.)]),
        ('extra_field',[dict(polygon=2,before=1,after=0,ignored=True)]),
        ('wrong_container',(dict(polygon=2,before=1,after=0),))]
    try:
        for label,value in patches:
            before=worker.sent
            try:worker.submit(1,[job(patches=value)] if isinstance(value,list) else [dict(job(),material_overrides=value)])
            except ValueError:pass
            else:raise AssertionError('malformed client accepted: '+label)
            assert worker.sent==before==0
        worker.finish()
    finally:
        if not worker.closed:worker.abort()
    # Bypass Python validation: actual native decoder rejects these bytes.
    frame=service.legacy.encode(1,7,[job(patches=[dict(polygon=2,before=1,after=0)])],1)
    badframes=[]
    for label,offset,value in (('baseline_conflict',108,0),('outside_cost',112,3),('nonendpoint',104,1),('no_op',112,1),('count_over_two',100,3)):
        b=bytearray(frame);struct.pack_into('<I',b,offset,value);badframes.append((label,bytes(b)))
    duplicate=bytearray(frame);struct.pack_into('<I',duplicate,100,2);duplicate.extend(frame[104:116]);struct.pack_into('<I',duplicate,0,len(duplicate)-4);badframes.append(('duplicate',bytes(duplicate)))
    wrongtag=bytearray(frame);wrongtag[4:8]=b'JOB2';badframes.append(('old_wire_tag',bytes(wrongtag)))
    for label,wire in badframes:
        p=subprocess.run([str(HERE/'local_worker.exe'),'--serve-binary',str(path),'2'],input=wire,capture_output=True,timeout=5,creationflags=subprocess.CREATE_NO_WINDOW)
        assert p.returncode==1 and b'RES4' not in p.stdout,(label,p.returncode,p.stderr)
        assert b'material' in p.stderr,(label,p.stderr)
    for n in (0,5):
        try:service.Service(HERE/'local_worker.exe',path,n,7,service.Clock())
        except ValueError:pass
        else:raise AssertionError('thread cap accepted')
    return dict(client=[label for label,value in patches],native_wire=[label for label,_ in badframes],thread_cap=[0,5])

def echo_corruption(out):
    path=graph_file(out/'echo.bin',synthetic_raw((1,1,1)));j=job(patches=[dict(polygon=2,before=1,after=0)])
    frame=service.legacy.encode(1,7,[j],1)
    p=subprocess.run([str(HERE/'local_worker.exe'),'--serve-binary',str(path),'2'],input=frame+struct.pack('<I',4)+b'QUIT',capture_output=True,timeout=5,creationflags=subprocess.CREATE_NO_WINDOW)
    assert p.returncode==0,p.stderr
    raw=p.stdout;at=0;result=None
    while at<len(raw):
        n=struct.unpack_from('<I',raw,at)[0];part=raw[at+4:at+4+n];at+=4+n
        if part[:4]==b'RES4':result=part
    assert result
    pending={1:[service.legacy.echo(j,1)]}
    got=service.legacy.decode_result(result,pending,1,2,7);assert got['results'][0]['material_overrides']==j['material_overrides']
    # Header is 52B; rid/gen 16B; count 4B; triple 12B. Change returned after.
    b=bytearray(result);struct.pack_into('<I',b,80,2)
    try:service.legacy.decode_result(bytes(b),pending,1,2,7)
    except ValueError as exc:assert 'echo' in str(exc)
    else:raise AssertionError('changed material echo accepted')
    return dict(request_id=j['request_id'],generation=j['generation'],patch_echo_corruption_rejected=True)

if __name__=='__main__':
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=dict(passed=True,identity=qualification.identity(),synthetic=synthetic(out),saved=saved_replay(out),
        invalid=invalid_inputs(out),echo=echo_corruption(out),
        scope='ACTUAL_X86_WORKER_OWNED_REQUEST_MATERIAL_OVERLAYS_AND_FROZEN_ORACLES_NOT_GAME_OR_NATIVE_STRATEGY_EQUIVALENCE')
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,receipt=str(out/'RESULT.json'),synthetic=len(result['synthetic']['cases']),
        saved_static=result['saved']['static_requests'],saved_material_changes=len(result['saved']['actual_endpoint_changes'])),ensure_ascii=False))
