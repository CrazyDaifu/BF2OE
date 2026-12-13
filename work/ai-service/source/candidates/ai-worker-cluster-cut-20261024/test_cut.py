"""Directed owned worker/cut checks. No game process is opened."""
import copy
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time

import qualification
import service

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
OUT=HERE/'fixture-results'/str(time.time_ns())
EXE=HERE/'cluster_worker.exe'

def write_graph(path, weight=10.0, bad_reverse=False):
    data=bytearray(struct.pack('<8s4IQ',b'CASTAR01',3,4,1,0,7))
    for first,degree in ((0,1),(1,2),(3,1)):
        data+=struct.pack('<IIHHHBB',0xCDCDCDCD,0xCCCCCCCC,first,degree,0,0,0xCD)
    for x,dst,poly in ((0,1,10),(0,0,11 if bad_reverse else 10),(10,2,20),(10,1,20)):
        data+=struct.pack('<3fHHI',x,0,0,dst,0xCDCD,poly)
    path.write_bytes(data+struct.pack('<f',weight))

def job(index, middle=1, goal_enabled=1, **updates):
    j=dict(request_id=index,generation=index+100,start=0,goal=2,
           xyz_bits=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0))),
           selector=0,max_iterations=0,max_depth=0xFFFFFFFF,
           input_revision=index,enabled_overlay=[1,middle,goal_enabled])
    j.update(updates);return j

def wait(worker):
    until=time.monotonic()+10
    while time.monotonic()<until:
        result=worker.drain()
        if result:
            assert len(result)==1
            return result[0]['result']['results']
        time.sleep(.001)
    raise TimeoutError('owned worker completion deadline')

def closure(graph,j):
    """Independent Python graph parse/BFS; no A* code or readset reused."""
    raw=Path(graph).read_bytes();magic,nc,np,nw,nj,gen=struct.unpack_from('<8s4IQ',raw)
    assert magic==b'CASTAR01' and len(raw)==32+nc*16+np*20+nw*4
    rows=[struct.unpack_from('<IIHHHBB',raw,32+i*16) for i in range(nc)]
    portal_offset=32+nc*16;members={j['start']};queue=[j['start']];edge_count=0
    for c in queue:
        row=rows[c];first=row[2]+row[3]*(j['selector']&65535)
        assert 0<=first<=np and first+row[3]<=np
        for k in range(row[3]):
            edge_count+=1;dst=struct.unpack_from('<H',raw,portal_offset+(first+k)*20+12)[0]
            if dst==65535:continue
            assert dst<nc
            if j['enabled_overlay'][dst] and dst not in members:members.add(dst);queue.append(dst)
    bits=bytearray((nc+7)//8)
    for c in members:bits[c//8]|=1<<(c%8)
    return dict(cut_node_count=nc,cut_member_count=len(members),cut_edge_count=edge_count,cut_bitmap_hex=bits.hex())

def require_cut(answer,j,graph):
    expected=closure(graph,j)
    assert answer['status']=='unreachable_cut' and answer['cut_bitmap_hex']==expected['cut_bitmap_hex']
    assert all(answer[k]==v for k,v in expected.items())
    assert not any(answer[k] for k in ('nodes','cluster_path','incoming_portals','node_words'))
    service._transport.validate_cut(answer,j,expected['cut_node_count'])

def directed():
    graph=OUT/'three.bin';write_graph(graph);original=graph.read_bytes()
    captured=[];original_decode=service.decode_result
    def capture(raw,*args):
        result=original_decode(raw,*args);captured.append((raw,copy.deepcopy(args[0])));return result
    service.decode_result=capture
    worker=service.Service(EXE,graph,4,7,service.Clock())
    try:
        cases=[('disabled_goal',job(1,goal_enabled=0),'disabled_goal'),
               ('enabled_path',job(2),'found'),('cut_middle',job(3,middle=0),'unreachable_cut'),
               ('same_disabled',job(4,goal_enabled=0,start=2),'found'),
               ('invalid_start',job(5,start=3),'invalid_id'),('invalid_goal',job(6,goal=3),'invalid_id'),
               ('invalid_xyz',job(7,xyz_bits=[0x7FC00000,0,0,0,0,0]),'invalid_xyz'),
               ('iteration_limit',job(8,max_iterations=1),'iteration_limit'),
               ('depth_limit',job(9,max_depth=0),'depth_limit'),
               ('disabled_start',job(10,enabled_overlay=[0,1,1]),'found')]
        results={}
        for batch,(name,j,status) in enumerate(cases,1):
            assert worker.submit(batch,[j]);a=wait(worker)[0];assert a['status']==status,(name,a)
            if status=='unreachable_cut':require_cut(a,j,graph)
            else:assert a['cut_node_count']==a['cut_member_count']==a['cut_edge_count']==0 and a['cut_bitmap_hex']==''
            results[name]=dict(status=status,expansions=a['expansions'])
        mixed=[job(100+i,middle=0 if i%3==1 else 1,goal_enabled=0 if i%3==2 else 1) for i in range(96)]
        frozen=copy.deepcopy(mixed);assert worker.submit(30,mixed);mixed[0]['enabled_overlay'][2]=0;mixed[1]['input_revision']=999
        answers=wait(worker)
        for i,a in enumerate(answers):
            assert a['request_id']==a['input_revision']==100+i
            assert a['status']==('found','unreachable_cut','disabled_goal')[i%3]
            if a['status']=='unreachable_cut':require_cut(a,frozen[i],graph)
        assert worker.submit(31,[]);assert wait(worker)==[]
        worker.finish();assert graph.read_bytes()==original
    finally:
        service.decode_result=original_decode
        if not worker.closed:worker.abort()
    # Corrupt real RES5 echo bytes: every field comes back over the wire.
    raw,pending=captured[2];echo_start=struct.calcsize('<4sIQQIdQII')
    corrupted=0
    for offset in [echo_start,echo_start+8,echo_start+16,echo_start+20,echo_start+24,echo_start+28,
                   echo_start+52,echo_start+56,echo_start+60,echo_start+64,echo_start+68]:
        value=bytearray(raw);value[offset]^=1
        try:original_decode(bytes(value),pending,4,7,3)
        except ValueError:corrupted+=1
        else:raise AssertionError(('corrupted RES5 input accepted',offset))
    return dict(passed=True,cases=results,mixed_jobs=96,empty_batch=True,thread_count=4,
                graph_unchanged=True,caller_mutation_isolated=True,wire_echo_corruptions_rejected=corrupted,
                quit_acknowledged=worker.acknowledged,worker_exit=worker.process.returncode)

def overapprox_only():
    # A* can fail on negative weights or a missing reverse match while the
    # potential-edge graph is connected: neither is a cut certificate.
    groups={}
    for name,weight,bad_reverse in [('negative_weight',-1.0,False),('missing_reverse',10.0,True)]:
        graph=OUT/(name+'.bin');write_graph(graph,weight,bad_reverse)
        worker=service.Service(EXE,graph,1,7,service.Clock())
        try:
            j=job(1);assert worker.submit(1,[j]);a=wait(worker)[0]
            assert a['status']=='disconnected' and not a['cut_bitmap_hex'];assert closure(graph,j)['cut_member_count']==3
            worker.finish();groups[name]=dict(status=a['status'],certificate=False,worker_exit=worker.process.returncode)
        finally:
            if not worker.closed:worker.abort()
    return dict(passed=True,groups=groups)

def actual():
    base=ROOT/'temp/runs/ai-joint-material-20261024/1792811770665502800/round-2/cluster'
    reqs=json.loads((base/'formal/REQUESTS.json').read_text(encoding='utf-8'))
    j=next(r for r in reqs if r['request_id']==1807);graph=base/'before/cluster-0.bin'
    generation=struct.unpack_from('<Q',graph.read_bytes(),24)[0]
    reopen=copy.deepcopy(j);reopen.update(request_id=1808,generation=1808,input_revision=2);reopen['enabled_overlay'][357]=1
    # Selected saved successful inputs establish unchanged old result semantics.
    found=[r for r in reqs if r.get('reply',{}).get('status')=='found'][:5]
    worker=service.Service(EXE,graph,4,generation,service.Clock())
    try:
        assert worker.submit(1,[j,reopen]+found);answers=wait(worker);cut=answers[0];require_cut(cut,j,graph)
        assert (cut['cut_node_count'],cut['cut_member_count'],cut['cut_edge_count'])==(1959,1943,7633)
        assert answers[1]['status']=='found' and not answers[1]['cut_bitmap_hex']
        for old,a in zip(found,answers[2:]):
            for key in ['status','cluster_path','incoming_portals','node_words','nodes','read_indices','expansions','updates','reopens','counter']:
                assert old['reply'][key]==a[key],(old['request_id'],key)
        worker.finish()
    finally:
        if not worker.closed:worker.abort()
    # Historical actual disabled-goal request, retaining its independent domain.
    old=ROOT/'temp/runs/ai-joint-refresh-20261024/1792785946287161900/round-1/cluster'
    r=next(x for x in json.loads((old/'formal/REQUESTS.json').read_text()) if x['request_id']==813)
    old_graph=old/'before/cluster-0.bin';old_gen=struct.unpack_from('<Q',old_graph.read_bytes(),24)[0]
    worker=service.Service(EXE,old_graph,2,old_gen,service.Clock())
    try:
        assert worker.submit(1,[r]);a=wait(worker)[0];assert a['status']=='disabled_goal' and a['expansions']==0 and not a['cut_bitmap_hex']
        worker.finish()
    finally:
        if not worker.closed:worker.abort()
    saved=dict(source=str(base),graph=str(graph),requests=[service.echo(j),service.echo(reopen)],answers=answers[:2])
    (OUT/'REAL_CASES.json').write_text(json.dumps(saved,indent=2),encoding='utf-8')
    return dict(passed=True,source=str(base),cut_request_id=1807,nodes=1959,members=1943,edges=7633,
                bitmap_bytes=len(bytes.fromhex(cut['cut_bitmap_hex'])),reopen_357_status=answers[1]['status'],
                reopen_path=answers[1]['cluster_path'],old_found_unchanged=[x['request_id'] for x in found],
                historical_disabled_goal_unchanged=813,reply_evidence='REAL_CASES.json')

def shape_boundaries():
    j=job(1,middle=0);good=dict(status='unreachable_cut',cut_node_count=3,cut_member_count=1,cut_edge_count=1,
               cut_bitmap_hex='01',nodes=[],cluster_path=[],incoming_portals=[],node_words=[])
    rejected=[]
    for name,updates in [('empty',dict(cut_bitmap_hex='')),('over_nodes',dict(cut_node_count=8193)),
                         ('over_edges',dict(cut_edge_count=65537)),('member_count',dict(cut_member_count=2)),
                         ('padding',dict(cut_bitmap_hex='81',cut_member_count=2)),('goal_inside',dict(cut_bitmap_hex='05',cut_member_count=2)),
                         ('start_outside',dict(cut_bitmap_hex='02')),('success_path',dict(node_words=[1])),
                         ('non_cut_cert',dict(status='disconnected'))]:
        try:service._transport.validate_cut(good|updates,j,3)
        except ValueError:rejected.append(name)
        else:raise AssertionError(name)
    for name,bad_job in [('same_poly',j|dict(start=2)),('disabled_goal',j|dict(enabled_overlay=[1,0,0]))]:
        try:service._transport.validate_cut(good,bad_job,3)
        except ValueError:rejected.append(name)
        else:raise AssertionError(name)
    for n in [0,5]:
        try:service.Service(EXE,OUT/'three.bin',n,7,service.Clock())
        except ValueError:rejected.append('threads_'+str(n))
        else:raise AssertionError(n)
    return dict(passed=True,rejected=rejected)

def probe():
    compile=subprocess.run(['cmd','/c',str(HERE/'build_probe.cmd')],capture_output=True,text=True)
    if compile.returncode:raise RuntimeError(compile.stdout+compile.stderr)
    result=subprocess.run([str(HERE/'cut_probe.exe')],capture_output=True,text=True)
    assert result.returncode==0,(result.returncode,result.stdout,result.stderr)
    return json.loads(result.stdout)

if __name__=='__main__':
    OUT.mkdir(parents=True)
    result=dict(passed=True,directed=directed(),overapprox_only=overapprox_only(),actual=actual(),
                shape_boundaries=shape_boundaries(),helper_bounds=probe(),scope='OWNED_OFFLINE_NO_GAME_ACCESS')
    result['identity']=qualification.identity()
    (OUT/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    (HERE/'VALIDATION_CURRENT.json').write_text(json.dumps(dict(identity=result['identity'],receipt=str((OUT/'RESULT.json').relative_to(HERE))),indent=2),encoding='utf-8')
    print(OUT/'RESULT.json')
