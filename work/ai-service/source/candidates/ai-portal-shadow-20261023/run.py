"""Native parent-chain oracle + owned portal geometry + 1/2/4 thread shadow."""
from pathlib import Path
import argparse
from collections import Counter
import importlib.util
import json
import struct
import subprocess
import sys
import time

import test_worker as worker
import compare

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OLD = HERE.parent/'ai-owned-astar-20261023'
spec = importlib.util.spec_from_file_location('owned_geometry_tools',OLD/'run.py')
owned = importlib.util.module_from_spec(spec);spec.loader.exec_module(owned)
read,save = owned.read,owned.save
CAPTURE = HERE.parent/'ai-native-path-20261023'/'observe.py'


def replay(capture, snapshot, out, limit=192, geometry=None):
    geometry = out if geometry is None else geometry
    requests = read(capture/'REQUESTS.json')
    releases = read(capture/'RELEASES.json')
    native = read(capture/'NATIVE_PATHS.json') if (capture/'NATIVE_PATHS.json').exists() else []
    canceled = {r['before']['epoch'] for r in releases if r['route']=='navigation_cancel'}
    maps = []
    all_comparisons = []
    for idx,entry in enumerate(snapshot['maps']):
        graph = owned.build_graph(geometry,entry)
        eligible = [r for r in requests if owned.matches(r,graph,entry)]
        if not eligible:
            raise ValueError(f'map {idx}: no endpoint/spec/cost matching requests')
        stride = max(1,(len(eligible)+limit-1)//limit)
        selected = {r['epoch']:r for r in eligible[::stride][:limit]}
        eligible_by_id = {r['epoch']:r for r in eligible}
        for p in native:
            if p['tree']==entry['tree'] and p['epoch'] in eligible_by_id:
                selected[p['epoch']] = eligible_by_id[p['epoch']]
        for r in eligible:
            if r['epoch'] in canceled:
                selected[r['epoch']] = r
        selected = sorted(selected.values(),key=lambda r:r['epoch'])
        jobs = [dict(request_id=r['epoch'],generation=r['epoch'],start=r['start_polygon'],goal=r['goal_polygon'],
            xyz_bits=r['position_bits'],config2c=r['config_raw'][0],config30=r['config_raw'][1],
            flag34=r['config_raw'][2],slope_mode=1) for r in selected]
        raw = {k:(geometry/entry['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
        polys = list(struct.iter_unpack('<BBHIfff',raw['polygons']))
        vertices = list(struct.iter_unpack('<fff',raw['vertices']))
        indices = [x[0] for x in struct.iter_unpack('<I',raw['vertex_indices'])]
        neighbors = [x[0] for x in struct.iter_unpack('<I',raw['neighbors'])]
        costs = [x[0] for x in struct.iter_unpack('<f',raw['costs'])]
        binary = out/f'map-{idx}-portal.bin'
        worker.write_raw_input(binary,raw['polygons'],raw['vertices'],raw['vertex_indices'],raw['neighbors'],raw['costs'],jobs,idx+1)
        save(out/f'map-{idx}-replay-requests.json',selected)
        baseline,timings = None,{}
        for threads in (1,2,4):
            result = worker.run_input(binary,threads)
            worker.validate_echo(result,jobs,threads,idx+1)
            for j,r in zip(jobs,result['results']):
                worker.validate_path(polys,vertices,indices,neighbors,costs,j,r)
            if baseline is None:
                baseline=result['results']
            elif baseline != result['results']:
                raise ValueError('portal 1/2/4 results differ')
            timings[str(threads)] = result['host_wall_ms']
            save(out/f'map-{idx}-portal-{threads}.json',result)
        active = {j['request_id']:j['generation'] for j in jobs if j['request_id'] not in canceled}
        if any(r['request_id'] in canceled for r in worker.select_publishable(result,idx+1,active)):
            raise ValueError('canceled portal result passed fence')
        if worker.select_publishable(result,idx+2,active) or worker.select_publishable(result,idx+1,{k:v+1 for k,v in active.items()}):
            raise ValueError('stale graph/request passed fence')
        by_id = {r['request_id']:r for r in baseline}
        comparisons = []
        chosen_ids=selected_ids(selected)
        for p in native:
            if p['tree']==entry['tree'] and p['epoch'] in chosen_ids:
                request=eligible_by_id[p['epoch']]
                comparisons.append(compare.compare_path(p,request,by_id[p['epoch']],polys,vertices,indices,neighbors,costs))
        all_comparisons.extend(comparisons)
        maps.append(dict(polygons=len(polys),eligible_requests=len(eligible),replayed=len(jobs),
            statuses=dict(Counter(r['status'] for r in baseline)),host_wall_ms=timings,
            selected_canceled=sum(j['request_id'] in canceled for j in jobs),
            thread_results_identical=True,cancellation_and_generation_fences=True,
            native_comparison=compare.summarize(comparisons)))
    save(out/'NATIVE_COMPARISON.json',all_comparisons)
    summary = dict(scope='PORTAL_SHADOW_WITH_NATIVE_PARENT_CHAIN_ORACLE',capture=str(capture),maps=maps,
        native_comparison=compare.summarize(all_comparisons),no_live_path_commit=True,
        limitations=['Native goal-discovery stop, shared polygon nodes, +0.5 update and x87 differ from h0/double portal model.',
            'Native parent chains bounded201/newest128; previous(+C) output IDs not reconstructed.',
            'Geometry snapshot is postcapture; endpoint agreement does not prove whole-map epoch.',
            'This is postcapture multi-thread shadow, not FPS or reduced live AI CPU.'])
    save(out/'SUMMARY.json',summary)
    return summary


def selected_ids(selected):
    return {r['epoch'] for r in selected}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int);p.add_argument('--seconds',type=float,default=30)
    p.add_argument('--delay',type=float,default=8)
    args=p.parse_args()
    out=ROOT/'temp/runs/ai-portal-shadow-20261023'/str(time.time_ns());out.mkdir(parents=True)
    print(f'Results: {out}',flush=True)
    try:
        cmd=[sys.executable,'-X','utf8','-B',str(CAPTURE),'--seconds',str(args.seconds),'--delay',str(args.delay)]
        if args.pid:cmd+=['--pid',str(args.pid)]
        capture=None
        with (out/'capture.stdout.txt').open('w',encoding='utf-8') as log:
            child=subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8')
            for line in child.stdout:
                log.write(line);log.flush()
                if line.startswith('Results: '):capture=Path(line[len('Results: '):].strip())
                else:print(line,end='',flush=True)
            if child.wait():raise RuntimeError(f'native capture failed; see {out / "capture.stdout.txt"}')
        if capture is None:raise ValueError('no capture path')
        cap=read(capture/'CAPTURE.json')
        if not cap['restored'] or not cap['freed'] or not read(capture/'RESTORE_READBACK.json')['original_windows_match']:
            raise ValueError('native observer recovery not confirmed')
        analysis=read(capture/'ANALYSIS.json')
        if not analysis['native_paths']['retained']:raise ValueError('no native path samples; inspect activity')
        specs=owned.make_specs(read(capture/'REQUESTS.json'))
        specfile=out/'snapshot-spec.bin'
        specfile.write_bytes(struct.pack('<8sI',b'BF2NAVS1',len(specs))+b''.join(struct.pack('<5I',*s) for s in specs))
        a=read(capture/'ALLOCATED.json')
        print('采集与恢复完成；复制完整地图后进行portal多线程回放及原生路径对照。',flush=True)
        result=subprocess.run([str(OLD/'snapshot.exe'),'--snapshot',str(a['pid']),str(a['creation_ticks']),str(specfile),str(out)],capture_output=True,text=True)
        (out/'snapshot.stdout.txt').write_text(result.stdout,encoding='utf-8')
        (out/'snapshot.stderr.txt').write_text(result.stderr,encoding='utf-8')
        if result.returncode:
            if 'THREAD_RESTORE_UNCONFIRMED' in result.stderr:print('未确认游戏线程恢复，请退出BF2。',flush=True)
            raise RuntimeError(result.stderr.strip())
        snapshot=read(out/'SNAPSHOT.json')
        if not snapshot['threads_resumed']:raise ValueError('thread resume not confirmed')
        summary=replay(capture,snapshot,out)
        print(f"完成：{summary['native_comparison']['comparable']} 条原生路径已进入对照，1/2/4线程一致。路径差异会保留供分析，不把不同模型强判一致。",flush=True)
    except BaseException as exc:
        save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)));raise
    finally:print(f'Results: {out}',flush=True)


if __name__=='__main__':main()
