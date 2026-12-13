"""Targeted owned-plan input rejection and float arithmetic boundaries."""
import copy
import importlib.util
import json
from pathlib import Path
import random
import struct

HERE=Path(__file__).resolve().parent
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

def fixture(old,*,flag=0,mode=0,negative_start=False,alternate=False,configured=False,scale=1.):
    points=[(0.,0.,0.),(scale,scale*.1,scale*.7),(scale*2,0.,scale), (scale*3,scale*.2,scale*1.4)]
    rows=[]
    for i in range(3):rows.append(struct.pack('<BBHIfff',3,i,10+i,i*3,0.,1.-i*.01,i*.005))
    raw=dict(polygons=b''.join(rows),vertices=b''.join(struct.pack('<3f',*p) for p in points),
        vertex_indices=struct.pack('<9I',0,1,2,1,2,3,1,2,3),neighbors=struct.pack('<9I',1,0xffffffff,0xffffffff,2,0xffffffff,0xffffffff,0xffffffff,0xffffffff,0xffffffff),
        costs=struct.pack('<3f',-1. if negative_start else 1.,1.25,1.5))
    entry=dict(tree=0x100000,cost_object=0x200000,cost_count=3,counts=dict(polygons=3,vertices=4,vertex_indices=9,neighbors=9),
        pointers=dict(polygons=0x300000,vertices=0x400000,vertex_indices=0x500000,neighbors=0x600000))
    geometry=dict(entry=entry,raw=raw)
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0.,0.,0.,scale*2.7,scale*.3,scale)))
    r=dict(request_id=1,generation=2,resource=0x700000,manager=0x800000,owner=9,tree=entry['tree'],cost_object=entry['cost_object'],
        start=0,goal=1 if alternate else 2,xyz_bits=xyz,config2c=0x900000 if alternate else 0,config30=0xa00000 if configured else 0,
        flag34=flag,slope_mode=mode,alternate_goals=[2] if alternate else [],allowed_regions=[11,12] if configured else [],map_generation=3)
    echo=old._echo(r);contexts={p:old._context(geometry,p) for p in range(3)}
    ready=[r['resource'],r['tree'],3,entry['pointers']['polygons'],entry['pointers']['neighbors'],0,r['goal']]
    for poly in (r['start'],r['goal']):
        c=contexts[poly];ready.extend((c['degree']|c['material']<<8|c['region']<<16,c['first']))
    ready.extend((struct.unpack_from('<I',raw['costs'],0)[0],struct.unpack_from('<I',raw['costs'],contexts[r['goal']]['material']*4)[0],r['cost_object']))
    r['ready_event']={f'w{i}':v for i,v in enumerate(ready)}
    path=[0,1,2];steps=[dict(polygon=0,ordinal=0,destination=1),dict(polygon=1,ordinal=0,destination=2)]
    nodes,_=old._nodes(echo,path,steps,contexts,[old.number(v) for v in struct.unpack('<3I',raw['costs'])],0xf0000000)
    answer={k:r[k] for k in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode','alternate_goals','allowed_regions')}
    answer.update(status='found',terminal_polygon=2,polygon_path=path,portal_steps=steps,cost=old.number(nodes[-1]['f_bits']))
    return r,answer,geometry

def main():
    old=load('boundary_reference',HERE.parent/'ai-path-expanded-20261023/plan.py');new=load('boundary_native',HERE/'plan.py')
    cases=[];rng=random.Random(421)
    for i in range(256):
        options=dict(flag=[0,1,255,256][i%4],mode=(i//4)%2,negative_start=bool(i%7==0),alternate=bool(i%5==0),configured=bool(i%3==0),scale=2.**rng.uniform(-10,18))
        r,a,g=fixture(old,**options);expected=old.build_plan(r,a,g,0xf0000000,3);got=new.build_plan(r,a,g,0xf0000000,3)
        assert expected==got,(i,options);assert old.validation_spans(expected)==new.validation_spans(got)
        assert new.validate_current(got,new._echo(r),g,3,canceled=False,retired=False)
        cases.append(dict(kind='valid',options=options));new.close([g])
    def reject(label,change):
        r,a,g=fixture(old);base=0xf0000000;gen=3
        changed=change(r,a,g,base,gen)
        if changed:base,gen=changed
        errors=[]
        for module in (old,new):
            try:module.build_plan(r,a,g,base,gen)
            except (ValueError,OverflowError,struct.error):errors.append(True)
            else:errors.append(False)
        assert errors==[True,True],(label,errors);new.close([g]);cases.append(dict(kind='reject',label=label))
    reject('generation',lambda r,a,g,b,n:(b,n+1))
    reject('node_alignment',lambda r,a,g,b,n:(b+1,n))
    reject('node_overflow',lambda r,a,g,b,n:(0xffffffd0,n))
    reject('worker_echo',lambda r,a,g,b,n:a.update(generation=10))
    reject('status',lambda r,a,g,b,n:a.update(status='blocked'))
    reject('bad_endpoint',lambda r,a,g,b,n:a.update(polygon_path=[0,1,1]))
    reject('bad_ordinal',lambda r,a,g,b,n:a['portal_steps'][0].update(ordinal=7))
    reject('step_extra_field',lambda r,a,g,b,n:a['portal_steps'][0].update(extra=1))
    reject('ready_cost',lambda r,a,g,b,n:r['ready_event'].update(w11=0))
    reject('blocked_destination',lambda r,a,g,b,n:g['raw'].update(costs=struct.pack('<3f',1.,-1.,1.5)))
    reject('nonfinite_cost',lambda r,a,g,b,n:g['raw'].update(costs=struct.pack('<3f',1.,float('nan'),1.5)))
    reject('nonfinite_vertex',lambda r,a,g,b,n:g['raw'].update(vertices=struct.pack('<f',float('inf'))+g['raw']['vertices'][4:]))
    r,a,g=fixture(old);first=new.build_plan(r,a,g,0xf0000000,3)
    g['raw']['vertices']=g['raw']['vertices'][:-4]+struct.pack('<f',2.)
    expected=old.build_plan(r,a,g,0xf0000000,3);got=new.build_plan(r,a,g,0xf0000000,3);assert got==expected
    got['path_contexts'][0]['neighbors'][0]=99;got['full_cost_bits'][0]=0;got['map_descriptor']['pointers']['polygons']=123
    assert new.build_plan(r,a,g,0xf0000000,3)==expected
    new.close([g]);cases.append(dict(kind='geometry_replaced_and_returned_plan_mutation'))
    changed=copy.deepcopy(first);changed['path_contexts'][0]['row_hex']='00'+changed['path_contexts'][0]['row_hex'][2:]
    assert old.validation_spans(changed)==new.validation_spans(changed)
    from qualification import identity
    result=dict(passed=True,cases=len(cases),details=cases,metrics=new.metrics(),identity=identity(),scope='ARTIFICIAL_OWNED_INPUT_NOT_GAME_RUNTIME')
    (HERE/'BOUNDARY_RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps({k:v for k,v in result.items() if k!='details'},indent=2))

if __name__=='__main__':main()
