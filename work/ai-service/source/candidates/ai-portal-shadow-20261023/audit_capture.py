"""Read-only game-file audit of an existing portal run; writes only review JSON."""
import argparse
from collections import Counter
import importlib.util
from pathlib import Path
import statistics
import struct
import tempfile
import run


def audit(out):
    s=run.read(out/'SUMMARY.json');capture=Path(s['capture'])
    cap=run.read(capture/'CAPTURE.json');analysis=run.read(capture/'ANALYSIS.json')
    snapshot=run.read(out/'SNAPSHOT.json');meta=run.read(capture/'EXPECTATION.json')
    assert cap['restored'] and cap['freed'] and not cap['error'] and not cap['cleanup_error']
    assert run.read(capture/'RESTORE_READBACK.json')['original_windows_match']
    assert not analysis['errors'] and not analysis['unmatched'] and not analysis['pending_at_end'] and not analysis['fxsave_unavailable']
    assert snapshot['threads_resumed'] and (snapshot['pid'],snapshot['creation_ticks'])==(cap['pid'],cap['creation_ticks'])
    spec=importlib.util.spec_from_file_location('native_chain_payload',run.CAPTURE.parent/'payload.py')
    payload=importlib.util.module_from_spec(spec);spec.loader.exec_module(payload)
    allocation=run.read(capture/'ALLOCATED.json')
    assert (capture/'payload.bin').read_bytes()==payload.build(allocation['allocation_base'],meta['identity']['aidll_base'])
    raw=(capture/'events.bin').read_bytes();events=run.read(capture/'EVENTS.json')
    assert len(raw)==128*len(events)
    first=struct.unpack_from('<I',raw)[0]
    for i,w in enumerate(struct.iter_unpack('<32I',raw)):
        e=events[i]
        assert w[0]==first+2*i and w[16]==first+2*i+1 and all(w[j]==w[j+16] for j in (1,2,3,4,5,7))
        assert (w[1],w[4],w[7],w[2]+(w[3]<<32),w[22])==(e['kind'],e['tid'],payload.SITES[e['kind']]['rva'],e['tsc'],e['aux'])
        assert list(w[8:16]+w[24:32])==[e[f'w{k}'] for k in range(16)]
    native=run.read(capture/'NATIVE_PATHS.json');paths=(capture/'paths.bin').read_bytes()
    byseq={first+e['index']*2:e for e in events}
    for p in native:
        off=((p['sequence']-1)&(payload.PATH_CAPACITY-1))*payload.PATH_STRIDE
        head=struct.unpack_from('<16I',paths,off)
        assert head[:6]==(p['sequence'],p['event_sequence'],p['resource'],p['manager'],p['tree'],p['result_pointer'])
        assert head[6]==len(p['nodes']) and head[8]==p['tid'] and head[9]==p['flags']
        e=byseq[p['event_sequence']]
        assert (e['kind'],e['epoch'],e['w0'],e['w4'],e['tid'])==(5,p['epoch'],p['resource'],p['result_pointer'],p['tid'])
        nodes=list(reversed(p['nodes']))
        for i,node in enumerate(nodes):
            w=struct.unpack_from('<12I',paths,off+64+i*48)
            assert (w[0],w[3],w[4],w[5],w[6],w[7],w[8],list(w[9:]))==(node['address'],node['parent'],node['previous_pointer'],node['polygon'],node['g_bits'],node['f_bits'],node['depth'],node['xyz_bits'])
            assert node['parent']==(nodes[i+1]['address'] if i+1<len(nodes) else head[7])
        assert not nodes or p['final_f_bits']==nodes[0]['f_bits']
    requests=run.read(capture/'REQUESTS.json');originals={r['epoch']:r for r in requests}
    specs=run.owned.make_specs(requests)
    assert (out/'snapshot-spec.bin').read_bytes()==struct.pack('<8sI',b'BF2NAVS1',len(specs))+b''.join(struct.pack('<5I',*v) for v in specs)
    recomputed=[];changed=[]
    for idx,entry in enumerate(snapshot['maps']):
        graph=run.owned.build_graph(out,entry)
        assert (entry['tree'],entry['counts']['polygons'],entry['polygon_array'],entry['neighbor_array'],entry['cost_object'])==specs[entry['spec_index']]
        selected=run.read(out/f'map-{idx}-replay-requests.json')
        assert all(originals[r['epoch']]==r and run.owned.matches(r,graph,entry) for r in selected)
        blobs={k:(out/entry['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
        polys=list(struct.iter_unpack('<BBHIfff',blobs['polygons']));vertices=list(struct.iter_unpack('<fff',blobs['vertices']))
        indices=[x[0] for x in struct.iter_unpack('<I',blobs['vertex_indices'])];neighbors=[x[0] for x in struct.iter_unpack('<I',blobs['neighbors'])]
        costs=[x[0] for x in struct.iter_unpack('<f',blobs['costs'])]
        jobs=[dict(request_id=r['epoch'],generation=r['epoch'],start=r['start_polygon'],goal=r['goal_polygon'],xyz_bits=r['position_bits'],config2c=r['config_raw'][0],config30=r['config_raw'][1],flag34=r['config_raw'][2],slope_mode=1) for r in selected]
        with tempfile.TemporaryDirectory() as tmp:
            file=Path(tmp)/'input.bin'
            run.worker.write_raw_input(file,blobs['polygons'],blobs['vertices'],blobs['vertex_indices'],blobs['neighbors'],blobs['costs'],jobs,idx+1)
            assert file.read_bytes()==(out/f'map-{idx}-portal.bin').read_bytes()
        baseline=run.read(out/f'map-{idx}-portal-1.json')
        run.worker.validate_echo(baseline,jobs,1,idx+1)
        for threads in (2,4):
            other=run.read(out/f'map-{idx}-portal-{threads}.json')
            run.worker.validate_echo(other,jobs,threads,idx+1)
            assert other['results']==baseline['results']
        byid={r['request_id']:r for r in baseline['results']}
        for j,r in zip(jobs,baseline['results']):run.worker.validate_path(polys,vertices,indices,neighbors,costs,j,r)
        for p in native:
            if p['tree']==entry['tree'] and p['epoch'] in byid:
                recomputed.append(run.compare.compare_path(p,originals[p['epoch']],byid[p['epoch']],polys,vertices,indices,neighbors,costs))
        for r in requests:
            g=r.get('selected_geometry')
            if not g or r.get('tree')!=entry['tree'] or r.get('cost_object')!=entry['cost_object']:continue
            for label,k,field in (('start',0,'w7'),('goal',1,'w9')):
                pid=r[label+'_polygon'];row=polys[pid]
                previous=r['ready_event'][field]
                if previous!=(row[0]|row[1]<<8|row[2]<<16) or g[label+'_neighbor_offset']!=row[3] or g['selected_cost_bits'][k]!=graph['cost_bits'][row[1]]:
                    changed.append(dict(epoch=r['epoch'],endpoint=label,polygon=pid,
                        old_material=(previous>>8)&255,new_material=row[1],old_cost_bits=g['selected_cost_bits'][k],new_cost_bits=graph['cost_bits'][row[1]],
                        same_degree_region_first=(previous&255,previous>>16,g[label+'_neighbor_offset'])==(row[0],row[2],row[3])))
    assert recomputed==run.read(out/'NATIVE_COMPARISON.json')
    assert run.compare.summarize(recomputed)==s['native_comparison']
    differences=[r for r in recomputed if r['comparable'] and not r['polygon_sequence_equal']]
    gaps=[r['native_final_f']-r['shadow_cost'] for r in differences if r['shadow_status']=='found']
    review=dict(passed=True,raw_events_checked=len(events),raw_native_chains_checked=len(native),
        capture_seconds=cap['elapsed_seconds'],restored_freed_readback=True,payload_and_worker_input_reconstruction=True,
        native_comparison_recomputed=True,changed_endpoint_records=changed,
        config_distribution={str(k):n for k,n in Counter(tuple(r['config_raw']) for r in requests if r.get('inputs_seen')).items()},
        differing_paths=dict(count=len(differences),shadow_lower_model_cost=sum(x>1e-3 for x in gaps),near_cost=sum(abs(x)<=1e-3 for x in gaps),
            shadow_higher_model_cost=sum(x< -1e-3 for x in gaps),median_model_cost_gap=statistics.median(gaps) if gaps else None,
            max_model_cost_gap=max(gaps,default=None)),
        limitations='Same-chain cost diagnostics, not proof of native-equivalent route selection or game CPU/FPS benefit.')
    run.save(out/'CAPTURE_REVIEW.json',review)
    return review


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path)
    print(audit(p.parse_args().folder))
