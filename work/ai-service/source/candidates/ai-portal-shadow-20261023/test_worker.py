"""Portal shadow tests and old-owned-snapshot offline replay. No BF2 access.

Protocol: little-endian PASTAR01, 6*u32(np,nv,ni,nn,ncost,njobs),
u64 graph_generation, raw polygon rows20B, raw vertex rows12B, u32 indices,
u32 neighbors, f32 costs; each job: QQII6I4I (id,generation,start,goal,
xyz bits[6],config2c,config30,flag34,slope_mode).

The model minimizes complete portal-route cost using h=0 and a terminal goal
segment. Native candidate-goal early termination, x87 rounding, filters and
tie policies differ. slope_mode1 is an approximate double expression; terminal
next normal=goal normal is an explicit model choice.
"""
from pathlib import Path
import argparse
import json
import math
import struct
import subprocess
import time

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2]


def bits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def floatbits(x):
    return struct.unpack('<f', struct.pack('<I', x))[0]


def write_raw_input(path, polygon_bytes, vertex_bytes, index_bytes, neighbor_bytes, cost_bytes, jobs, graph_generation=1):
    for raw, stride in ((polygon_bytes, 20), (vertex_bytes, 12), (index_bytes, 4), (neighbor_bytes, 4), (cost_bytes, 4)):
        if len(raw) % stride:
            raise ValueError('raw array stride')
    with Path(path).open('wb') as f:
        f.write(struct.pack('<8s6IQ', b'PASTAR01', len(polygon_bytes)//20, len(vertex_bytes)//12,
                            len(index_bytes)//4, len(neighbor_bytes)//4, len(cost_bytes)//4, len(jobs), graph_generation))
        for raw in (polygon_bytes, vertex_bytes, index_bytes, neighbor_bytes, cost_bytes):
            f.write(raw)
        for j in jobs:
            f.write(struct.pack('<QQII6I4I', j['request_id'], j['generation'], j['start'], j['goal'],
                                *j['xyz_bits'], j.get('config2c', 0), j.get('config30', 0), j.get('flag34', 0), j.get('slope_mode', 1)))


def write_input(path, polygons, vertices, indices, neighbors, costs, jobs, graph_generation=1):
    write_raw_input(path, b''.join(struct.pack('<BBHIfff', *p) for p in polygons),
                    b''.join(struct.pack('<fff', *v) for v in vertices),
                    struct.pack('<'+'I'*len(indices), *indices), struct.pack('<'+'I'*len(neighbors), *neighbors),
                    struct.pack('<'+'f'*len(costs), *costs), jobs, graph_generation)


def run_input(path, threads):
    p = subprocess.run([str(HERE/'worker.exe'), str(path), str(threads)], capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def job(i, start=0, goal=1, start_xyz=(0, 0, 0), goal_xyz=(10, 0, 0), **kwargs):
    return dict(request_id=i, generation=7, start=start, goal=goal,
                xyz_bits=[bits(x) for x in (*start_xyz, *goal_xyz)], config2c=0, config30=0, flag34=0, slope_mode=1, **kwargs)


def edge_cost(polys, costs, j, current, nxt, a, b):
    distance = math.dist(a, b)
    c = costs[polys[current][1]]
    if j['slope_mode'] == 0 or not j['flag34'] & 255 or distance < .25:
        return distance * c
    n, m = polys[current][4:], polys[nxt][4:]
    aa = max(0, 5*n[1]-4)
    dd = max(0, 5*sum(x*y for x, y in zip(n, m))-4)
    return distance*c*(4-3*aa*aa)**2 + (2-dd*dd)**2


def oracle(polys, vertices, indices, neighbors, costs, j):
    """Independent explicit-state Bellman-Ford oracle for small graphs."""
    if j['config2c'] or j['config30']:
        return 'unsupported_config', 0
    if j['slope_mode'] > 1:
        return 'unsupported_slope_mode', 0
    if j['start'] >= len(polys) or j['goal'] >= len(polys):
        return 'invalid_id', 0
    xyz = [floatbits(x) for x in j['xyz_bits']]
    if not all(map(math.isfinite, xyz)):
        return 'invalid_xyz', 0
    if costs[polys[j['start']][1]] < 0 or costs[polys[j['goal']][1]] < 0:
        return 'blocked', 0
    states = [(j['start'], xyz[:3])]
    outgoing = [[] for _ in polys]
    for pi, p in enumerate(polys):
        for ordinal in range(p[0]):
            a = vertices[indices[p[3]+ordinal]]
            b = vertices[indices[p[3]+(ordinal+1)%p[0]]]
            midpoint = tuple((x+y)*.5 for x,y in zip(a,b))
            dest = neighbors[p[3]+ordinal]
            index = len(states)
            states.append((dest, midpoint))
            if dest != 0xffffffff and costs[polys[dest][1]] >= 0:
                outgoing[pi].append(index)
    terminal = len(states)
    edges = []
    for si, (pi, point) in enumerate(states):
        if pi == 0xffffffff:
            continue
        for deststate in outgoing[pi]:
            destpoly, midpoint = states[deststate]
            edges.append((si, deststate, edge_cost(polys, costs, j, pi, destpoly, point, midpoint)))
        if pi == j['goal']:
            edges.append((si, terminal, edge_cost(polys, costs, j, pi, pi, point, xyz[3:])))
    distance = [math.inf]*(terminal+1)
    distance[0] = 0
    for _ in range(terminal):
        changed = False
        for a, b, c in edges:
            if distance[a]+c < distance[b]:
                distance[b] = distance[a]+c
                changed = True
        if not changed:
            break
    return ('found', distance[terminal]) if math.isfinite(distance[terminal]) else ('disconnected', 0)


def validate_echo(result, jobs, threads, generation):
    assert result['actual_threads'] == threads and result['graph_generation'] == generation
    assert result['algorithm'] == 'portal-shadow-h0-double'
    assert len(result['results']) == len(jobs)
    for j, r in zip(jobs, result['results']):
        for k in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
            assert r[k] == j[k], (k, r, j)


def select_publishable(result, graph_generation, active_requests):
    """Owner-side shadow filter only; never installs a native game path."""
    if result['graph_generation'] != graph_generation:
        return []
    return [r for r in result['results'] if r['status'] == 'found'
            and active_requests.get(r['request_id']) == r['generation']]


def validate_path(polys, vertices, indices, neighbors, costs, j, r):
    if r['status'] != 'found':
        assert not r['polygon_path'] and not r['portal_steps']
        return
    current = j['start']
    xyz = [floatbits(x) for x in j['xyz_bits']]
    point, total, path = xyz[:3], 0., [current]
    for step in r['portal_steps']:
        assert step['polygon'] == current
        p = polys[current]
        ordinal = step['ordinal']
        assert 0 <= ordinal < p[0]
        destination = neighbors[p[3]+ordinal]
        assert destination == step['destination'] and destination != 0xffffffff
        assert costs[polys[destination][1]] >= 0
        a = vertices[indices[p[3]+ordinal]]
        b = vertices[indices[p[3]+(ordinal+1)%p[0]]]
        midpoint = tuple((x+y)*.5 for x,y in zip(a,b))
        total += edge_cost(polys,costs,j,current,destination,point,midpoint)
        current, point = destination, midpoint
        path.append(current)
    assert current == j['goal'] and path == r['polygon_path']
    total += edge_cost(polys,costs,j,current,current,point,xyz[3:])
    assert math.isclose(total,r['cost'],rel_tol=1e-12,abs_tol=1e-12),(total,r)


def test_small(out):
    # Parallel edges enter the same polygon at x=0 and x=10. Cheaper arrival
    # x=0 has g=0 but terminal cost100; arrival x=10 has g=1 and total1.
    # Collapsing to one state per polygon irreversibly loses the optimal route.
    polys = [(3,0,1,0,0,1,0),(3,1,1,3,0,1,0),(3,0,1,6,0,.8,.6)]
    vertices = [(-10.,0.,0.),(10.,0.,0.),(10.,0.,0.), (9.,0.,0.),(11.,0.,0.),(10.,0.,2.), (40.,0.,0.),(42.,0.,0.),(41.,0.,2.)]
    indices = list(range(9)); neighbors = [1,1,0xffffffff]+[0xffffffff]*6
    costs = [.125,10.]
    jobs = [job(1),job(2,start=1,goal=1,start_xyz=(9,0,0)),job(3,goal=2),job(4,goal=99)]
    for key, value in [('config2c',1),('config30',1),('flag34',0x100),('flag34',1),('flag34',255),('slope_mode',2)]:
        j = job(len(jobs)+1);j[key]=value;jobs.append(j)
    j=job(90);j['xyz_bits'][0]=0x80000000;jobs.append(j)
    j=job(91);j['xyz_bits'][0]=0x7fc00001;jobs.append(j)
    batches = [('portal-state', costs, polys, jobs),('zero-cost',[0.,0.],polys,jobs),('negative-goal',[.125,-1.],polys,jobs)]
    slope_polys=list(polys);slope_polys[0]=(3,0,1,0,0,.8,.6)
    batches.append(('slope-normals',costs,slope_polys,jobs))
    metrics={}
    for label, selected_costs, selected_polys, selected_jobs in batches:
        path=out/(label+'.bin');write_input(path,selected_polys,vertices,indices,neighbors,selected_costs,selected_jobs,17)
        baseline=None;metrics[label]={}
        for threads in (1,2,4):
            result=run_input(path,threads);validate_echo(result,selected_jobs,threads,17)
            for j,r in zip(selected_jobs,result['results']):
                expected=oracle(selected_polys,vertices,indices,neighbors,selected_costs,j)
                assert r['status']==expected[0] and math.isclose(r['cost'],expected[1],rel_tol=1e-12,abs_tol=1e-12),(label,r,expected)
                validate_path(selected_polys,vertices,indices,neighbors,selected_costs,j,r)
            if baseline is None:baseline=result['results']
            else:assert baseline==result['results']
            metrics[label][str(threads)]=result['host_wall_ms']
            (out/f'{label}-{threads}.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
        if label=='portal-state':
            assert baseline[0]['cost']==1.25 and baseline[0]['portal_steps']==[dict(polygon=0,ordinal=1,destination=1)]
            assert baseline[6]['cost']==1.25, 'high flag bytes must not enable slope'
            completed={'graph_generation':17,'results':baseline}
            active={r['request_id']:r['generation'] for r in baseline}
            active.pop(jobs[0]['request_id'])
            active[jobs[1]['request_id']]+=1
            assert not {jobs[0]['request_id'],jobs[1]['request_id']} & {r['request_id'] for r in select_publishable(completed,17,active)}
            assert select_publishable(completed,18,active)==[]
        if label=='slope-normals':
            assert baseline[6]['cost']!=baseline[7]['cost'], 'slope low byte branch not exercised'
    # Explicit shorter-than-.25 branch: nonzero flag must still use plain cost.
    j=job(100,start=1,goal=1,start_xyz=(10,0,0),goal_xyz=(10.125,0,0));j['flag34']=1
    p=out/'short-distance.bin';write_input(p,polys,vertices,indices,neighbors,costs,[j]);r=run_input(p,1)['results'][0]
    assert r['cost']==1.25
    for name,bad_vertices,bad_neighbors,bad_costs in [
        ('nan-vertex',[(math.nan,0.,0.)]+vertices[1:],neighbors,costs),
        ('bad-neighbor',vertices,[99]+neighbors[1:],costs),
        ('nan-cost',vertices,neighbors,[math.nan,10.]),
        ('inf-cost',vertices,neighbors,[math.inf,10.])]:
        p=out/(name+'.bin');write_input(p,polys,bad_vertices,indices,bad_neighbors,bad_costs,[job(1)])
        proc=subprocess.run([str(HERE/'worker.exe'),str(p),'2'],capture_output=True,text=True)
        assert proc.returncode!=0,(name,proc.stdout)
    return metrics


def replay_owned(folder,out,limit=256):
    folder=Path(folder);snapshot=json.loads((folder/'SNAPSHOT.json').read_text(encoding='utf-8-sig'));reports=[]
    for idx,entry in enumerate(snapshot['maps']):
        requestfile=folder/f'map-{idx}-replay-requests.json'
        if not requestfile.exists():continue
        requests=json.loads(requestfile.read_text(encoding='utf-8-sig'))[:limit]
        jobs=[]
        for r in requests:
            config=r['config_raw'];assert len(config)==3
            jobs.append(dict(request_id=r['epoch'],generation=r['epoch'],start=r['start_polygon'],goal=r['goal_polygon'],
                             xyz_bits=r['position_bits'],config2c=config[0],config30=config[1],flag34=config[2],slope_mode=1))
        raw={k:(folder/v).read_bytes() for k,v in entry['files'].items()}
        polys=list(struct.iter_unpack('<BBHIfff',raw['polygons']))
        vertices=list(struct.iter_unpack('<fff',raw['vertices']))
        indices=[v[0] for v in struct.iter_unpack('<I',raw['vertex_indices'])]
        neighbors=[v[0] for v in struct.iter_unpack('<I',raw['neighbors'])]
        costs=[v[0] for v in struct.iter_unpack('<f',raw['costs'])]
        path=out/f'owned-map-{idx}.bin'
        write_raw_input(path,raw['polygons'],raw['vertices'],raw['vertex_indices'],raw['neighbors'],raw['costs'],jobs,idx+1)
        baseline=None;times={}
        for threads in (1,2,4):
            result=run_input(path,threads);validate_echo(result,jobs,threads,idx+1)
            for j,r in zip(jobs,result['results']):validate_path(polys,vertices,indices,neighbors,costs,j,r)
            (out/f'owned-map-{idx}-{threads}.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
            if baseline is None:baseline=result['results']
            else:assert baseline==result['results']
            times[str(threads)]=result['host_wall_ms']
        from collections import Counter
        reports.append(dict(polygons=entry['counts']['polygons'],jobs=len(jobs),statuses=dict(Counter(r['status'] for r in baseline)),
                            expansions=sum(r['expansions'] for r in baseline),host_wall_ms=times,thread_results_identical=True,
                            source=str(folder),slope_mode=1))
    return reports


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--owned',type=Path);parser.add_argument('--limit',type=int,default=256);args=parser.parse_args()
    out=HERE/'worker-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    summary=dict(passed=True,small=test_small(out),policy='portal arrival states; h0; approximate double slope; no native goal/tie/FP equivalence',
                 portal_state_counterexample='single-poly state keeps g0/terminal100; ordinal1 arrival g1.25 gives optimal total1.25')
    if args.owned:summary['owned_replay']=replay_owned(args.owned,out,args.limit)
    (out/'RESULT.json').write_text(json.dumps(summary,indent=2),encoding='utf-8');print(out);print(json.dumps(summary,indent=2))


if __name__=='__main__':main()
