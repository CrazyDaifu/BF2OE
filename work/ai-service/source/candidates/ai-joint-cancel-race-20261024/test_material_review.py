"""Small owned-file models for post-stop overlay review; no game/worker/native execution."""
import copy
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import tempfile

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('_focused_joint_material_review',HERE/'material_review.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)

def fixture(overlay=False):
    materials=(1,0)
    raw=b''.join(struct.pack('<BBHI3f',3,m,7,i*3,0.,1.,0.) for i,m in enumerate(materials))
    bits=(0xBF800000,0x3F800000,0x40000000)
    after=1 if overlay else materials[1]
    patch=[dict(polygon=1,before=0,after=1)] if overlay else []
    ready=dict(w7=3|(1<<8)|(7<<16),w8=0,w11=bits[1],
        w9=3|(after<<8)|(7<<16),w10=3,w12=bits[after])
    request=dict(request_id=11,tree=0x100000,cost_object=0x200000,start=0,goal=1,
        ready_event=ready,batch_id=1,material_overrides=copy.deepcopy(patch),
        reply=dict(material_overrides=copy.deepcopy(patch)))
    publication=dict(request_id=11,slot=0,cookie=101,material_overrides=copy.deepcopy(patch))
    proof=dict(publication,adopted=True,kind='found',owner_snapshot=dict(verified=True,cost_verified=True))
    entry=dict(tree=request['tree'],cost_object=request['cost_object'],counts=dict(polygons=2),
        files=dict(polygons='polygons.bin',costs='costs.bin'))
    return dict(raw=raw,bits=bits,entry=entry,requests=[request],publications=[publication],proofs=[proof])

def run(model):
    with tempfile.TemporaryDirectory(prefix='bf2-material-review-') as temporary:
        folder=Path(temporary);before=folder/'before';before.mkdir()
        (before/'polygons.bin').write_bytes(model['raw'])
        (before/'costs.bin').write_bytes(struct.pack('<'+str(len(model['bits']))+'I',*model['bits']))
        (before/'SNAPSHOT.json').write_text(json.dumps(dict(maps=[model['entry']])),encoding='utf-8')
        (folder/'STREAM_REQUESTS.json').write_text(json.dumps(model['requests']),encoding='utf-8')
        (folder/'PUBLISHER.json').write_text(json.dumps(dict(publications=model['publications'],proofs=model['proofs'])),encoding='utf-8')
        return module.review(folder)

def reject(model,message=None):
    try:run(model)
    except (ValueError,KeyError,TypeError) as exc:
        if message:assert message in str(exc),(message,str(exc))
        return type(exc).__name__+': '+str(exc)
    raise AssertionError('post-stop review accepted inconsistent material model')

def main():
    cases=[]
    result=run(fixture());assert result['passed'] and not any(result['counts'].values())
    cases.append(dict(case='explicit_empty_patch_retained_through_request_reply_publication_proof',passed=True))
    result=run(fixture(True))
    assert all(result['counts'][k]==1 for k in ('observed_override_requests','dispatched_override_requests',
        'override_replies','override_publications','override_proofs','override_success_adopted'))
    assert result['changes']=={'0->1':1}
    cases.append(dict(case='valid_patch_and_both_owner_witnesses',passed=True))
    same=fixture(True);r=same['requests'][0];r.update(start=0,goal=0)
    r['ready_event'].update(w9=3|(7<<16),w10=0,w12=same['bits'][0])
    patch=[dict(polygon=0,before=1,after=0)]
    for row in (r,r['reply'],same['publications'][0],same['proofs'][0]):row['material_overrides']=copy.deepcopy(patch)
    error=reject(same,'conflicting endpoint')
    cases.append(dict(case='same_polygon_baseline_first_changed_second_is_conflict',passed=True,error=error))
    missing=[]
    for stage in ('dispatched','replied','published'):
        model=fixture();r=model['requests'][0];r.pop('material_overrides')
        if stage=='replied':r.pop('batch_id')
        if stage=='published':r.pop('batch_id');r.pop('reply')
        missing.append(dict(stage=stage,error=reject(model,'missing explicit overlay')))
    cases.append(dict(case='missing_explicit_empty_input_cannot_escape_any_submitted_stage',passed=True,variants=missing))
    malformed=[]
    for name,field,mask in (('degree','w9',1),('region','w9',0x10000),('first','w10',1),('cost','w12',1)):
        model=fixture(True);model['requests'][0]['ready_event'][field]^=mask
        malformed.append(dict(field=name,error=reject(model,'structural or cost')))
    cases.append(dict(case='nonmaterial_structure_or_selected_cost_change_rejected',passed=True,variants=malformed))
    witnesses=[]
    for name in ('missing','geometry_false','cost_false'):
        model=fixture(True)
        if name=='missing':model['proofs'][0].pop('owner_snapshot')
        elif name=='geometry_false':model['proofs'][0]['owner_snapshot']['verified']=False
        else:model['proofs'][0]['owner_snapshot']['cost_verified']=False
        witnesses.append(dict(kind=name,error=reject(model)))
    cases.append(dict(case='forged_overlay_adoption_without_actual_owner_witnesses_rejected',passed=True,variants=witnesses))
    echoes=[]
    for stage in ('worker','publication','proof'):
        model=fixture(True)
        target=model['requests'][0]['reply'] if stage=='worker' else model['publications'][0] if stage=='publication' else model['proofs'][0]
        target['material_overrides']=[]
        echoes.append(dict(stage=stage,error=reject(model)))
    cases.append(dict(case='worker_publication_proof_each_bind_exact_patch',passed=True,variants=echoes))
    ledgers=[]
    model=fixture(True);model['publications'].append(copy.deepcopy(model['publications'][0]))
    ledgers.append(dict(kind='duplicate_publication',error=reject(model,'duplicate publication')))
    model=fixture(True);model['proofs'][0]['cookie']+=1
    ledgers.append(dict(kind='orphan_proof',error=reject(model,'proof without publication')))
    cases.append(dict(case='publication_identity_and_proof_membership',passed=True,variants=ledgers))
    model=fixture();model['requests']=[dict(request_id=11)];model['publications']=[];model['proofs']=[]
    result=run(model);assert result['passed'] and not any(result['counts'].values())
    cases.append(dict(case='unready_never_dispatched_request_may_remain_without_overlay',passed=True))
    identity={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
              for name in ('material_review.py','test_material_review.py')}
    receipt=dict(passed=True,identity=identity,cases=cases,
        scope='OWNED_SMALL_FILE_MODELS_OF_POST_STOP_REVIEW_NO_ENGINE_OR_WORKER_EXECUTION',
        limitations=['The material reviewer consumes prior verified proof metadata; this model does not prove native adoption or full proof journals.',
            'No full-map material/cost epoch or FPS claim.'])
    (HERE/'MATERIAL_REVIEW_VALIDATION.json').write_text(json.dumps(receipt,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,cases=len(cases),receipt=str(HERE/'MATERIAL_REVIEW_VALIDATION.json'),identity=identity)))

if __name__=='__main__':main()
