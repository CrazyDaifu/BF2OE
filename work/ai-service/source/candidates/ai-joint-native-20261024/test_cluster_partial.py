"""Execute the controller's actual AST batch blocks against deterministic peers.

No game or native helpers are opened. This checks caller bookkeeping and
evidence retention after non-transactional PWB2 operation outcomes.
"""
import ast
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import time
from types import SimpleNamespace

HERE=Path(__file__).resolve().parent

class PrefixError(RuntimeError):
    def __init__(self,responses):super().__init__('injected unknown response suffix');self.responses=responses

class Peer:
    def __init__(self,responses,prefix_error=False):self.responses=responses;self.prefix_error=prefix_error;self.stops=0
    def call_many(self,ops,raise_on_error=False):
        if self.prefix_error:raise PrefixError(self.responses)
        return self.responses
    def call(self,op):assert op==4;self.stops+=1

def stopped():
    return dict(ok=False,state_before=0,state_after=0,state_changed=False,
        error='publishing is disabled/stopping or publisher lifetime is not pinned')

def blocks():
    source=(HERE/'cluster_runtime.py').read_text(encoding='utf-8-sig');tree=ast.parse(source)
    phase=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='phase')
    nodes={}
    for node in ast.walk(phase):
        if isinstance(node,ast.If):
            test=ast.unparse(node.test)
            if test=='planned and abort_reason is None':nodes['publish']=node
            if test=='ready':nodes['harvest']=node
    assert set(nodes)=={'publish','harvest'}
    return source,{k:compile(ast.fix_missing_locations(ast.Module(body=[n],type_ignores=[])),str(HERE/'cluster_runtime.py'),'exec') for k,n in nodes.items()}

def publication_case(code,out,label,responses,*,prefix_error=False):
    out.mkdir();planned=[dict(slot=i,cookie=100+i,rid=200+i,answer=dict(n=i),packet=bytes([i])*64) for i in range(3)]
    for item in planned:(out/f'packet-{item["cookie"]}.bin').write_bytes(item['packet'])
    peer=Peer(responses,prefix_error);pending={};published=[];rejections=[]
    env=dict(planned=planned,abort_reason=None,connection=peer,out=out,pending=pending,published=published,publish_rejections=rejections)
    raised=None
    try:exec(code,env)
    except (RuntimeError,ValueError) as exc:raised=type(exc).__name__
    successes=[i for i,r in enumerate(responses) if r['ok']]
    assert sorted(pending)==successes and [p['slot'] for p in published]==successes,label
    if raised:
        assert len(list(out.glob('packet-*.bin')))==3,label
    else:
        assert len(responses)==3 and sorted(p.name for p in out.glob('packet-*.bin'))==[f'packet-{100+i}.bin' for i in successes],label
    return dict(label=label,kind='publish',confirmed_success_slots=successes,raised=raised,retained_packets=len(list(out.glob('packet-*.bin'))))

def harvest_case(code,out,label,responses,*,prefix_error=False,verify_failure=None):
    out.mkdir();ready=[(i,dict(cookie=100+i,rid=200+i,answer=dict(n=i))) for i in range(3)]
    pending=dict(ready);proofs=[];peer=Peer(responses,prefix_error)
    def verify(raw,answer):
        i=struct.unpack_from('<I',raw)[0];assert i==answer['n']
        if i==verify_failure:raise ValueError('injected native proof contract mismatch')
        return dict(state=4,adopted=True,consumed=True,released=True,node_count=2)
    env=dict(ready=ready,connection=peer,stopping=False,struct=struct,
        reader=SimpleNamespace(read=lambda address,size:bytes(size)),base=0,out=out,
        mailbox=SimpleNamespace(verify=verify),proofs=proofs,pending=pending,
        tracker=SimpleNamespace(requests={200+i:{} for i in range(3)}),abort_reason=None)
    raised=None
    try:exec(code,env)
    except (RuntimeError,ValueError) as exc:raised=type(exc).__name__
    confirmed=[i for i,r in enumerate(responses) if r['ok']]
    missing=[i for i in confirmed if not (out/f'proof-{100+i}.bin').exists()]
    # Verification failures are not successful adoption counts, even though
    # their original bytes and later confirmed responses must remain reviewable.
    verified=[p['slot'] for p in proofs]
    if verify_failure is not None:assert verify_failure not in verified,label
    for i in confirmed:
        path=out/f'proof-{100+i}.bin'
        if path.exists():assert path.read_bytes()==responses[i]['proof'],label
    return dict(label=label,kind='harvest',confirmed_response_slots=confirmed,verified_slots=verified,
        missing_confirmed_raw_proofs=missing,raised=raised,passed=not missing)

def main():
    source,code=blocks();results=[]
    with tempfile.TemporaryDirectory(prefix='bf2-cluster-batch-') as temporary:
        root=Path(temporary)
        def run_pub(label,responses,**kw):results.append(publication_case(code['publish'],root/label,label,responses,**kw))
        run_pub('all_success',[dict(ok=True) for _ in range(3)])
        for i in range(3):
            r=[dict(ok=True) for _ in range(3)];r[i]=dict(ok=False,error='semantic validation failed')
            run_pub('semantic_'+str(i),r)
            r=[dict(ok=True) for _ in range(3)];r[i]=stopped();run_pub('stopped_'+str(i),r)
        for n in range(3):run_pub('prefix_'+str(n),[dict(ok=True) for _ in range(n)],prefix_error=True)
        def good(i):return dict(ok=True,proof=struct.pack('<I',i)+bytes(60))
        def run_harvest(label,responses,**kw):results.append(harvest_case(code['harvest'],root/label,label,responses,**kw))
        run_harvest('harvest_all',[good(i) for i in range(3)])
        for i in range(3):
            r=[good(j) for j in range(3)];r[i]=dict(ok=False,error='harvest semantic rejection')
            run_harvest('harvest_semantic_'+str(i),r)
            run_harvest('verify_failure_'+str(i),[good(j) for j in range(3)],verify_failure=i)
        for n in range(3):run_harvest('harvest_prefix_'+str(n),[good(i) for i in range(n)],prefix_error=True)
    result=dict(passed=all(r.get('passed',True) for r in results),cases=len(results),results=results,
        cluster_runtime_sha256=hashlib.sha256((HERE/'cluster_runtime.py').read_bytes()).hexdigest(),scope='ACTUAL_CONTROLLER_AST_WITH_DETERMINISTIC_PWB2_RESPONSES_NO_GAME_ACCESS')
    folder=HERE/'partial-results'/str(time.time_ns());folder.mkdir(parents=True)
    (folder/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print('Results: '+str(folder));print(json.dumps(result,indent=2))
    if not result['passed']:raise RuntimeError('confirmed raw proof was not retained before verification failure')

if __name__=='__main__':main()
