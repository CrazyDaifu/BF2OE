"""Capture whole-node blend tasks and replay batches with native worker threads."""
import argparse
import hashlib
from collections import Counter
import json
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import time
import payload

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE.parent/'ai-minimal-producer-20261020'),
               str(HERE.parent/'ai-shadow-host-20261020')]
from windows_reader import discover, ProcessReader
import runtime_gate
NATIVE = HERE.parent/'ai-hotspot-runtime-20261020'/'observer.exe'


def save(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')


def invoke(*args):
    p = subprocess.run([str(NATIVE), *map(str, args)], capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr.strip() or p.stdout or f'native exit {p.returncode}')
    return json.loads(p.stdout)


def probe_clock():
    p = subprocess.run([str(HERE.parent/'ai-boundary-cost-20261021'/'clock_probe.exe')],
                       capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr or 'clock probe failed')
    clock = json.loads(p.stdout)
    rates = [x['tsc_hz'] for x in clock['calibrations']]
    if (not clock.get('supported') or not clock.get('invariant_tsc') or len(rates) != 2
        or min(rates) <= 0 or (max(rates)-min(rates))/statistics.mean(rates) > .01):
        raise ValueError('RDTSCP/invariant TSC and agreeing calibration required')
    clock['estimated_tsc_hz'] = statistics.mean(rates)
    return clock


def summary(values):
    if not values:
        return {'count': 0}
    ordered = sorted(values)
    return {'count': len(values), 'median': statistics.median(values),
            'p95': ordered[int((len(ordered)-1)*.95)], 'max': max(values)}


def less_than_one(raw):
    return struct.unpack('<f',struct.pack('<I',raw))[0] < 1.0


def analyze(folder):
    header = (folder/'header.bin').read_bytes()
    if len(header) < 40 or struct.unpack_from('<I',header,32)[0] != payload.VARIANT:
        raise ValueError('blend record variant required')
    data = (folder/'events.bin').read_bytes()
    if len(data)%128:
        raise ValueError('truncated logical event')
    pending, tasks, rejected = {}, [], []
    sites, errors = Counter(), Counter()
    prefix = 0
    for i, raw in enumerate(struct.iter_unpack('<32I',data)):
        kind = raw[1]
        if (raw[0] != i*2+1 or raw[16] != i*2+2 or kind not in payload.SITES
            or raw[7] != payload.SITES[kind]['rva']
            or any(raw[j] != raw[j+16] for j in (1,2,3,4,5,7))):
            raise ValueError(f'invalid committed event {i}')
        sites[kind] += 1
        w = list(raw[8:16]+raw[24:32])
        key = raw[4],raw[5],w[10],w[11]
        r = {'words':w,'tsc':raw[2]|raw[3]<<32,'aux':raw[22]}
        if kind == 1 and w[9] == 0:
            if key in pending:
                errors['interrupted_nodes'] += 1
            pending[key] = {'items':[],'events':[],'base':None,'begin':r,
                            'tid':key[0],'frame':key[1],'node':key[2],'owner':key[3],
                            'caller':w[15],'invalid':[]}
        node = pending.get(key)
        if node is None:
            prefix += 1
            continue
        node['events'].append(r)
        if w[15] != node['caller']:
            node['invalid'].append('caller_changed')
        if kind == 1:
            if node['base'] is not None or w[9] != len(node['items']):
                node['invalid'].append('item_order')
            node['items'].append(w[:8])
            node['last_factor'] = w[8]
            continue
        if w[9] != len(node['items']):
            node['invalid'].append('completed_count_mismatch')
        if kind == 2:
            if node['base'] is not None:
                node['invalid'].append('duplicate_base')
            node['base'] = w[:7]
            node['base_factor'] = w[7]
            continue
        pending.pop(key)
        factor = w[7]
        if factor != node.get('last_factor'):
            node['invalid'].append('factor_changed_after_items')
        if less_than_one(factor) != (node['base'] is not None):
            node['invalid'].append('base_branch_mismatch')
        if node['base'] is not None and node['base_factor'] != factor:
            node['invalid'].append('base_factor_mismatch')
        cws = {event['words'][12] for event in node['events']}
        exclusions = []
        if len(cws) != 1:
            exclusions.append('control_word_changed')
        if any(event['words'][13] for event in node['events']):
            exclusions.append('nonempty_x87_stack')
        cw = node['events'][0]['words'][12]
        if cw > 0xffff or cw&0x3f != 0x3f or cw&0x300 == 0x100:
            exclusions.append('unsupported_control_word')
        if not 1 <= len(node['items']) <= 32:
            exclusions.append('unsupported_item_count')
        for reason in set(node['invalid']):
            errors[reason] += 1
        if node['invalid'] or exclusions:
            rejected.append({'key':key,'errors':sorted(set(node['invalid'])),
                             'exclusions':exclusions})
            continue
        tasks.append({'id':len(tasks)+1,'cw':cw,'items':node['items'],'base':node['base'],
            'factor':factor,'native_final':w[:7],'tid':node['tid'],'frame':hex(node['frame']),
            'node_index':node['node'],'owner_token':hex(node['owner']),
            'caller':hex(node['caller']),'begin_tsc':node['begin']['tsc'],
            'end_tsc':r['tsc'],'begin_aux':node['begin']['aux'],'end_aux':r['aux']})
    result = {'scope':'WHOLE_NODE_ORDERED_BLEND_CAPTURE_NOT_NATIVE_REPLACEMENT',
        'data_status':'samples_present' if sites else 'no_samples',
        'logical_events':sum(sites.values()),'site_counts':dict(sites),
        'complete_nodes':len(tasks)+len(rejected),'eligible_nodes':len(tasks),
        'rejected_nodes':len(rejected),'rejection_reasons':dict(Counter(
            reason for n in rejected for reason in n['exclusions'])),
        'record_contract_errors':dict(errors),'prefix_events_without_node_begin':prefix,
        'incomplete_nodes_at_end':len(pending),
        'fxsave_unavailable_events':struct.unpack_from('<I',header,36)[0],
        'items_per_eligible_node':summary([len(n['items']) for n in tasks]),
        'eligible_item_count':sum(len(n['items']) for n in tasks),
        'eligible_nodes_with_base':sum(n['base'] is not None for n in tasks),
        'callers':dict(Counter(n['caller'] for n in tasks)),
        'control_words':dict(Counter(hex(n['cw']) for n in tasks)),
        'limits':'Shared blend path, not all work is AI. State-dependent sampling and original blend/commit still run. Capture edges and explicit FP exclusions retained. No native skip, latency deadline or FPS result.'}
    save(folder/'NODES.json',tasks)
    save(folder/'REJECTED_NODES.json',rejected)
    save(folder/'ANALYSIS.json',result)
    return result


def replay(folder):
    nodes = json.loads((folder/'NODES.json').read_text())
    if not nodes:
        raise ValueError('no complete eligible nodes to replay')
    all_results = {}
    runs = []
    for threads in (1,2,4):
        request = bytearray()
        batches = [nodes[i:i+64] for i in range(0,len(nodes),64)]
        for batch in batches:
            request.extend(struct.pack('<4I',0x424c4e44,1,threads,len(batch)))
            for n in batch:
                request.extend(struct.pack('<5I',n['id'],n['cw'],len(n['items']),n['base'] is not None,n['factor']))
                request.extend(struct.pack('<7I',*(n['base'] or [0]*7)))
                for item in n['items']:
                    request.extend(struct.pack('<8I',*item))
        start = time.perf_counter()
        p = subprocess.run([str(HERE/'blend_worker.exe')],input=bytes(request),
                           capture_output=True,timeout=30)
        if p.returncode:
            raise RuntimeError(p.stderr.decode('utf-8',errors='replace') or f'worker exit {p.returncode}')
        results, thread_ids = {}, set()
        offset = 0
        for batch in batches:
            if offset+16 > len(p.stdout):
                raise ValueError('truncated worker header')
            h = struct.unpack_from('<4I',p.stdout,offset)
            offset += 16
            if h != (0x424c4e44,1,threads,len(batch)):
                raise ValueError('worker header mismatch')
            for n in batch:
                if offset+36 > len(p.stdout):
                    raise ValueError('truncated worker node')
                r = struct.unpack_from('<9I',p.stdout,offset)
                offset += 36
                if r[0] != n['id'] or r[0] in results:
                    raise ValueError('worker node ID mismatch')
                results[r[0]] = list(r[1:8])
                thread_ids.add(r[8])
        if offset != len(p.stdout):
            raise ValueError('unexpected worker tail')
        mismatches = [n['id'] for n in nodes if results[n['id']] != n['native_final']]
        all_results[threads] = results
        runs.append({'requested_threads':threads,'actual_thread_ids':sorted(thread_ids),
            'distinct_worker_threads':len(thread_ids),'batches':len(batches),'nodes':len(nodes),
            'native_bitwise_matches':len(nodes)-len(mismatches),'mismatch_node_ids':mismatches,
            'host_wall_ms_including_startup':(time.perf_counter()-start)*1000})
    same = all(all_results[t] == all_results[1] for t in (2,4))
    result = {'scope':'CAPTURED_WHOLE_NODE_PARALLEL_REPLAY_NOT_NATIVE_AI_REPLACEMENT',
        'runs':runs,'single_parallel_bitwise_equal':same,
        'native_all_outputs_match':all(not r['mismatch_node_ids'] for r in runs),
        'limits':'Replay runs after capture. Original game computation was retained. Host wall includes process startup/IPC and is not game savings or a 1/2/4 scaling benchmark.'}
    save(folder/'PARALLEL_REPLAY.json',result)
    if not same or not result['native_all_outputs_match']:
        raise RuntimeError('whole-node replay mismatch; inspect PARALLEL_REPLAY.json')
    return result


def require_capture_validation():
    receipts = list((HERE/'fixture-results').glob('*/RESULT.json'))
    for path in sorted(receipts,reverse=True):
        r = json.loads(path.read_text())
        if (r.get('passed') and r.get('empty',{}).get('restore_readback')
            and r.get('sentinel',{}).get('restore_readback')
            and r.get('payload_source_sha256') == hashlib.sha256((HERE/'payload.py').read_bytes()).hexdigest()):
            return
    raise RuntimeError('人工观测宿主尚未完成恢复验证：fixture_blend.exe 启动曾被拒绝后消失。请先处理该实际阻塞并通过 test_fixture.py；尚未操作BF2。')




def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int);parser.add_argument('--seconds',type=float,default=20)
    parser.add_argument('--delay',type=float,default=8);parser.add_argument('--analyze',type=Path)
    args=parser.parse_args()
    if args.analyze:
        print(json.dumps(analyze(args.analyze),indent=2))
        print(json.dumps(replay(args.analyze),indent=2))
        return 0
    if not 0<args.seconds<=30 or not 0<=args.delay<=30: raise ValueError('seconds in (0,30], delay in [0,30] required')
    require_capture_validation()
    if not (HERE/'blend_worker.exe').is_file(): raise RuntimeError('blend_worker.exe missing; no game access')
    out=ROOT/'temp'/'runs'/'ai-blend-batch-20261021'/str(time.time_ns());out.mkdir(parents=True)
    print(f'Results: {out}',flush=True)
    allocation=None; started=False; cap={}
    try:
        clock=probe_clock();save(out/'CLOCK.json',clock)
        metadata=discover(args.pid);save(out/'DISCOVERY.json',metadata)
        with ProcessReader(metadata['pid'],metadata['process_started_utc']) as reader:
            identity,_=runtime_gate.attach(metadata,reader)
            if identity['profile_id']!='BF2-2907+V022-E896': raise ValueError('requires actual loaded V022 E896')
            image=runtime_gate.Image(Path(metadata['exe_path']).read_bytes(),metadata['exe_base'])
            windows=[(metadata['exe_base']+site['rva'],site['original']) for site in payload.SITES.values()]
            windows += [(metadata['exe_base']+rva,image.window(rva,size))
                        for rva,size in ((0x3F4E10,0x49B),)]
            runtime_gate.recheck(reader,windows)
            save(out/'EXPECTATION.json', {'identity':identity,'record_variant':payload.VARIANT,
                'expected':'Capture complete ordered sample lists, optional clamped base pose and final28B per node. State-dependent sampling and original fold/commit retained. Replay whole-node batches in external 1/2/4 native threads after capture.',
                'delay_seconds':args.delay,'seconds':args.seconds,'capacity':payload.CAPACITY,
                'scope':'Shared blend path not all classified AI; current scalar logs do not establish owner lifetime or future commit safety. X540/B420 static context used only within previously compared matching2907 byte windows; no native claim/usage promotion. Parallel replay after capture, no game-thread computation skipped.'})
            print(f'请切回未暂停的 BOT 地图；{args.delay:g} 秒后开始，保持游戏前台约30秒。',flush=True)
            if args.delay: time.sleep(args.delay)
            runtime_gate.recheck(reader,windows)
            pid,ticks=metadata['pid'],reader.creation_ticks
            allocation=invoke('--allocate',pid,ticks,payload.SIZE);save(out/'ALLOCATED.json',allocation)
            binary=out/'payload.bin';binary.write_bytes(payload.build(allocation['allocation_base'],metadata['exe_base']))
            command=[str(NATIVE),'--capture',str(pid),str(ticks),str(metadata['exe_base']),
                     str(allocation['allocation_base']),str(payload.ENTRY_RVA),payload.EXIT_RVA_ARGUMENT,
                     payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,str(binary),str(out),str(args.seconds)]
            p=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,
                               creationflags=subprocess.CREATE_NEW_PROCESS_GROUP);started=True
            try: stdout,stderr=p.communicate(timeout=args.seconds+15)
            except KeyboardInterrupt:
                print('请等待观测器恢复完成。',flush=True);stdout,stderr=p.communicate(timeout=args.seconds+15)
            (out/'native.stdout.txt').write_text(stdout,encoding='utf-8');(out/'native.stderr.txt').write_text(stderr,encoding='utf-8')
            if (out/'CAPTURE.json').exists(): cap=json.loads((out/'CAPTURE.json').read_text())
            if p.returncode or not cap.get('restored') or not cap.get('freed'): raise RuntimeError(f'capture requires review: {cap}; {stderr}')
            if reader.alive():
                runtime_gate.recheck(reader,windows);save(out/'RESTORE_READBACK.json',{'original_windows_match':True})
            result=analyze(out)
            print(f"完整节点 {result['complete_nodes']}，可复算节点 {result['eligible_nodes']}。三个观测点已恢复，临时内存已释放。",flush=True)
            if result['data_status']=='no_samples':
                print('未取得样本；请确认游戏未暂停、BOT正在活动。',flush=True);return 3
            if result['record_contract_errors'] or result['fxsave_unavailable_events']:
                raise RuntimeError('record contract or FXSAVE gap; inspect capture before replay')
            if not result['eligible_nodes']: raise RuntimeError('no complete eligible nodes; inspect FP exclusions and capture edges')
            parallel = replay(out)
            print(f"1/2/4线程整节点结果与原生逐字匹配：{parallel['native_all_outputs_match']}。",flush=True)
            return 0
    except BaseException as error:
        save(out/'ERROR.json',{'type':type(error).__name__,'error':str(error)})
        if allocation and not started: invoke('--free',allocation['pid'],allocation['creation_ticks'],allocation['allocation_base'])
        if started and not cap.get('restored'): print('未确认恢复，请退出BF2清除临时内存修改；磁盘DLL未改。',flush=True)
        raise
    finally: print(f'Results: {out}',flush=True)


if __name__=='__main__': sys.exit(main() or 0)
