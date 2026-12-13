"""Compare bounded native search-node chains with an owned portal shadow.

These are diagnostic differences, not a claim that either model is the native
algorithm. Snapshot geometry may postdate the captured native chain.
"""
from collections import Counter
import math
import struct
import test_worker as worker


def number(bits):
    return struct.unpack('<f', struct.pack('<I',bits))[0]


def compare_path(native, request, result, polys, vertices, indices, neighbors, costs):
    report = dict(sequence=native['sequence'],epoch=request['epoch'],shadow_status=result['status'])
    if any(request['config_raw'][:2]):
        return dict(report,comparable=False,excluded='unsupported_config')
    if native['truncated'] or native['has_cycle'] or not native['nodes']:
        return dict(report, comparable=False, excluded='truncated_cycle_or_empty')
    nodes = native['nodes']
    ids = [n['polygon'] for n in nodes]
    if any(p >= len(polys) for p in ids):
        return dict(report,comparable=False,excluded='polygon_outside_snapshot')
    if ids[0] != request['start_polygon'] or ids[-1] != request['goal_polygon']:
        return dict(report,comparable=False,excluded='native_endpoint_differs')
    points = [[number(b) for b in n['xyz_bits']] for n in nodes]
    if not all(math.isfinite(x) for xyz in points for x in xyz):
        return dict(report,comparable=False,excluded='nonfinite_native_position')
    if not all(math.isfinite(number(n[k])) for n in nodes for k in ('g_bits','f_bits')):
        return dict(report,comparable=False,excluded='nonfinite_native_cost')
    job = dict(flag34=request['config_raw'][2],slope_mode=1)
    edge_reports, total, bad_topology = [], 0.0, 0
    for a,b,pa,pb in zip(nodes,nodes[1:],points,points[1:]):
        current,dest = a['polygon'],b['polygon']
        row = polys[current]
        candidates = []
        for ordinal in range(row[0]):
            if neighbors[row[3]+ordinal] != dest:
                continue
            va = vertices[indices[row[3]+ordinal]]
            vb = vertices[indices[row[3]+(ordinal+1)%row[0]]]
            midpoint = [(x+y)*.5 for x,y in zip(va,vb)]
            candidates.append((ordinal,math.dist(midpoint,pb)))
        best = min(candidates,key=lambda x:x[1]) if candidates else None
        if best is None or best[1] > 1e-3:
            bad_topology += 1
        cost = worker.edge_cost(polys,costs,job,current,dest,pa,pb)
        # D8E40 only adds a positive edge to the parent's g.
        if cost > 0:
            total += cost
        observed_delta = number(b['g_bits']) - number(a['g_bits'])
        edge_reports.append(dict(polygon=current,destination=dest,portal_ordinal=best[0] if best else None,
            midpoint_distance=best[1] if best else None,model_cost=cost,native_g_delta=observed_delta,
            absolute_delta=abs(observed_delta-cost)))
    terminal = worker.edge_cost(polys,costs,job,ids[-1],ids[-1],points[-1],request['goal_position'])
    native_f = number(native['final_f_bits'])
    chain_g = number(nodes[-1]['g_bits'])
    # Native same-poly shortcut has f=0, not direct start-to-goal distance.
    modeled_f = 0.0 if len(nodes)==1 and request['same_polygon'] else total+terminal
    native_ids = ids
    shadow_ids = result.get('polygon_path',[])
    equal = result['status']=='found' and shadow_ids==native_ids
    common = 0
    for a,b in zip(native_ids,shadow_ids):
        if a!=b:
            break
        common += 1
    report.update(comparable=True,native_nodes=len(nodes),native_polygons=native_ids,
        topology_or_midpoint_mismatches=bad_topology,edge_cost_checks=edge_reports,
        native_final_f=native_f,native_final_g=chain_g,model_chain_cost=modeled_f,
        terminal_cost_model=terminal,chain_cost_absolute_delta=abs(native_f-modeled_f),
        chain_cost_near=math.isclose(native_f,modeled_f,rel_tol=1e-4,abs_tol=1e-3),
        polygon_sequence_equal=equal,common_prefix=common,
        native_start_bits_equal=nodes[0]['xyz_bits']==request['position_bits'][:3],
        shadow_cost=result.get('cost'),
        limitations='Native early-goal, polygon-node sharing, +0.5 updates and x87 differ; postcapture map epoch not proven.')
    return report


def summarize(reports):
    comparable = [r for r in reports if r['comparable']]
    return dict(observed=len(reports),comparable=len(comparable),
        exclusions=dict(Counter(r['excluded'] for r in reports if not r['comparable'])),
        exact_polygon_sequence=sum(r['polygon_sequence_equal'] for r in comparable),
        native_chain_cost_near_model=sum(r['chain_cost_near'] for r in comparable),
        topology_midpoint_mismatches=sum(r['topology_or_midpoint_mismatches'] for r in comparable),
        maximum_chain_cost_delta=max((r['chain_cost_absolute_delta'] for r in comparable),default=None))
