"""Post-stop endpoint overlay accounting, backed by already verified proofs."""
from collections import Counter
import json
from pathlib import Path
import struct


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def review(folder):
    folder=Path(folder)
    maps={}
    for entry in read(folder/'before/SNAPSHOT.json')['maps']:
        maps[entry['tree'],entry['cost_object']]=(entry,
            (folder/'before'/entry['files']['polygons']).read_bytes(),
            tuple(x[0] for x in struct.iter_unpack('<I',(folder/'before'/entry['files']['costs']).read_bytes())))
    requests={r['request_id']:r for r in read(folder/'STREAM_REQUESTS.json')}
    publication=read(folder/'PUBLISHER.json')
    published_requests={p['request_id'] for p in publication['publications']}
    counts=Counter();changes=Counter();overlaid=set()
    for rid,r in requests.items():
        if 'material_overrides' not in r:
            if 'batch_id' in r or 'reply' in r or rid in published_requests:
                raise ValueError('material review dispatched request missing explicit overlay input')
            continue
        supplied=r['material_overrides']
        if not isinstance(supplied,list) or len(supplied)>2:
            raise ValueError('material review patch list bounds')
        entry,rows,costs=maps[r['tree'],r['cost_object']]
        ready=r['ready_event'];derived={};observed={}
        for pid,row_field,first_field,cost_field in ((r['start'],'w7','w8','w11'),(r['goal'],'w9','w10','w12')):
            if type(pid) is not int or not 0<=pid<entry['counts']['polygons']:
                raise ValueError('material review endpoint bounds')
            before_word,first=struct.unpack_from('<2I',rows,pid*20)
            now=ready[row_field];before=(before_word>>8)&255;after=(now>>8)&255
            if ((before_word&0xffff00ff)!=(now&0xffff00ff) or first!=ready[first_field]
                    or after>=len(costs) or ready[cost_field]!=costs[after]):
                raise ValueError('material review relaxed structural or cost gate')
            if pid in observed and observed[pid]!=after:
                raise ValueError('material review conflicting endpoint observations')
            observed[pid]=after
            if before!=after:
                patch=dict(polygon=pid,before=before,after=after)
                if pid in derived and derived[pid]!=patch:
                    raise ValueError('material review conflicting endpoint observations')
                derived[pid]=patch
        expected=[derived[k] for k in sorted(derived)]
        if supplied!=expected or any(type(v) is not int for p in supplied for v in p.values()):
            raise ValueError('material review request differs from ready/baseline')
        if 'reply' in r and r['reply'].get('material_overrides')!=expected:
            raise ValueError('material review worker echo differs')
        if supplied:
            overlaid.add(rid);counts['observed_override_requests']+=1
            counts['dispatched_override_requests']+=int('batch_id' in r)
            counts['override_replies']+=int('reply' in r)
            changes.update(str(p['before'])+'->'+str(p['after']) for p in supplied)
    pubs={}
    for p in publication['publications']:
        rid=p['request_id'];key=(rid,p['slot'],p['cookie'])
        if key in pubs:raise ValueError('material review duplicate publication')
        pubs[key]=p
        expected=requests[rid].get('material_overrides',[])
        if p.get('material_overrides')!=expected:
            raise ValueError('material review publication input differs')
        if expected:counts['override_publications']+=1
    for p in publication['proofs']:
        key=(p['request_id'],p['slot'],p['cookie'])
        if key not in pubs:raise ValueError('material review proof without publication')
        expected=requests[p['request_id']].get('material_overrides',[])
        if p.get('material_overrides')!=expected:
            raise ValueError('material review proof input differs')
        if not expected:continue
        counts['override_proofs']+=1
        if p['adopted']:
            if p['kind']=='negative_goal':counts['override_terminal_adopted']+=1
            else:
                counts['override_success_adopted']+=1
                if not p['owner_snapshot']['verified'] or not p['owner_snapshot']['cost_verified']:
                    raise ValueError('material review adopted overlay lacks owner witnesses')
        else:counts['override_rejected']+=1
    names=('observed_override_requests','dispatched_override_requests','override_replies',
        'override_publications','override_proofs','override_success_adopted',
        'override_terminal_adopted','override_rejected')
    return dict(schemaVersion=1,passed=True,counts={n:counts[n] for n in names},
        changes=dict(changes),
        scope='Request/worker/publication/proof binding and actual endpoint observation; no whole-map epoch or FPS inference.',
        limitation='Only two endpoints can override materials; other rows remain prepared and original owner checks all used path bytes.')
