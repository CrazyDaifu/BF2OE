"""Capture early local A* inputs, selected geometry/cost rows and cancellation."""
import argparse
from collections import Counter, defaultdict
import hashlib
import importlib.util
import json
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import time
import payload
import identity_gate

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
spec = importlib.util.spec_from_file_location('astar_runtime_helpers', HERE.parent/'ai-blend-batch-20261021/observe.py')
helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(helper)
save = helper.save
NATIVE = HERE/'observer_timed.exe'

def invoke(*args):
    result=subprocess.run([str(NATIVE),*map(str,args)],capture_output=True,text=True)
    if result.returncode:
        error=RuntimeError(result.stderr.strip() or result.stdout.strip() or f'native exit {result.returncode}')
        error.native_process_returned=True
        error.native_process_exit_code=result.returncode
        raise error
    return json.loads(result.stdout)



def identity():
    return dict(payload_sha256=hashlib.sha256((HERE/'payload.py').read_bytes()).hexdigest(),
                owner_sha256=hashlib.sha256(NATIVE.read_bytes()).hexdigest(),
                mailbox_sha256=hashlib.sha256((HERE/'mailbox.py').read_bytes()).hexdigest())


def require_validation():
    expected = identity()
    required={'continuous','errors','cancel','late_commit','cleanup','held_adopted','no_ack','wide201','over_limit202'}
    required.add('compact_over2048')
    required.update(('pending','sets','sets_rebuild','sets_replace','sets_count','sets_key','sets_region','sets_order','raw2','raw3','pending_maxiter','pending_maxdepth'))
    required.update('checks_'+name for name in ('zero','count_overflow','truncated','trailing','unaligned','wrap','sum','content_late','boundary'))
    required.update(f'fp_{precision}_{extra}' for precision in (0,2,3) for extra in (0,1))
    integration=stop_race=native_baseline=None
    expanded={}
    for path in sorted((HERE/'integration-results').glob('*/RESULT.json'), reverse=True):
        r=json.loads(path.read_text(encoding='utf-8'))
        if r.get('passed') and r.get('candidate_identity')==expected:
            if r.get('host_mode') in ('pending','alternate','negative_start'):
                feature={'pending':'adoption_iteration','alternate':'alternate_terminal','negative_start':'negative_start'}[r['host_mode']]
                if r.get('summary',{}).get('adoption',{}).get('expanded_coverage',{}).get(feature,0)>=20:expanded[r['host_mode']]=str(path)
            if r.get('summary',{}).get('calculation_mode')=='native':native_baseline=str(path)
            elif r.get('stop_race',{}).get('forced'):stop_race=str(path)
            else:integration=str(path)
            if integration and stop_race and native_baseline and len(expanded)==3:break
    covered=set();receipts=[]
    for path in sorted((HERE/'fixture-results').glob('*/RESULT.json'), reverse=True):
        r = json.loads(path.read_text(encoding='utf-8'))
        # test_fixture also records the exact payload source for this variant.
        recorded = r.get('candidate_identity')
        if r.get('passed') and recorded == expected:
            covered.update(name for name,case in r.get('cases',{}).items() if case.get('passed'))
            receipts.append(str(path))
        if required.issubset(covered) and integration and stop_race and native_baseline and len(expanded)==3:
            return dict(lifecycle_fixtures=receipts,async_integration=integration,stop_race_integration=stop_race,native_baseline_integration=native_baseline,expanded_integrations=expanded)
    raise RuntimeError('当前采用候选尚缺匹配的生命周期/六组FP/异步集成人工通过回执；未访问BF2。')


def stats(values):
    if not values:
        return dict(count=0)
    a = sorted(values)
    return dict(count=len(a), median=statistics.median(a), p95=a[int((len(a)-1)*.95)], max=a[-1], total=sum(a))


def module_address(addr, modules):
    candidates = {(m['path'], m['base'], m['size']) for m in modules
                  if m['base'] <= addr < m['base']+m['size']}
    if len(candidates) != 1:
        return dict(address=hex(addr), module=None)
    path, base, _ = candidates.pop()
    return dict(address=hex(addr), module=path, rva=hex(addr-base))


def decode_paths(folder, events):
    header = (folder/'header.bin').read_bytes()
    counter = struct.unpack_from('<I', header, 44)[0]
    raw = (folder/'paths.bin').read_bytes()
    if len(raw) != payload.PATH_CAPACITY * payload.PATH_STRIDE:
        raise ValueError('incomplete native path buffer')
    if not events:
        if counter or struct.unpack_from('<I',header,16)[0] or (folder/'events.bin').read_bytes():
            raise ValueError('inconsistent empty native path capture')
        save(folder/'NATIVE_PATHS.json',[])
        return dict(total_observed=0,retained=0,overwritten=0,unassociated=0,complete=0,empty=0,truncated=0,cycles=0)
    first = struct.unpack_from('<I', (folder/'events.bin').read_bytes())[0]
    by_sequence = {first + e['index']*2: e for e in events}
    paths, unassociated = [], 0
    for seq in range(max(1,counter-payload.PATH_CAPACITY+1),counter+1):
        offset = ((seq-1) & (payload.PATH_CAPACITY-1))*payload.PATH_STRIDE
        words = struct.unpack_from('<16I',raw,offset)
        commit, eventseq, resource, manager, tree, result, count, next_parent, tid, flags = words[:10]
        if commit != seq or count > payload.MAX_NODES:
            raise ValueError('uncommitted/invalid native path slot')
        if flags != (1 if not count else 2 if next_parent else 0):
            raise ValueError('native path termination mismatch')
        nodes = []
        for i in range(count):
            w = struct.unpack_from('<12I',raw,offset+64+i*48)
            nodes.append(dict(address=w[0],parent=w[3],previous_pointer=w[4],polygon=w[5],
                g_bits=w[6],f_bits=w[7],depth=w[8],xyz_bits=list(w[9:12])))
        if count:
            if nodes[0]['address'] != result or nodes[-1]['parent'] != next_parent:
                raise ValueError('native path root/tail mismatch')
            if any(a['parent'] != b['address'] for a,b in zip(nodes,nodes[1:])):
                raise ValueError('native path parent mismatch')
        elif result:
            raise ValueError('empty path has nonnull result')
        e = by_sequence.get(eventseq)
        if e is None:
            unassociated += 1
        elif (e['kind'],e['w0'],e['w7'],e['w8'],e['w4'],e['tid']) != (5,resource,manager,tree,result,tid):
            raise ValueError('native path event association mismatch')
        paths.append(dict(sequence=seq,event_sequence=eventseq,resource=resource,manager=manager,tree=tree,
            result_pointer=result,tid=tid,flags=flags,truncated=bool(next_parent),
            has_cycle=len({n['address'] for n in nodes})!=count,
            epoch=e.get('epoch') if e else None,nodes=list(reversed(nodes)),
            final_f_bits=nodes[0]['f_bits'] if nodes else None))
    save(folder/'NATIVE_PATHS.json',paths)
    return dict(total_observed=counter,retained=len(paths),overwritten=max(0,counter-payload.PATH_CAPACITY),
        unassociated=unassociated,complete=sum(bool(p['nodes']) and not p['truncated'] and not p['has_cycle'] for p in paths),
        empty=sum(not p['nodes'] for p in paths),
        truncated=sum(p['truncated'] for p in paths),cycles=sum(p['has_cycle'] for p in paths))


def analyze(folder):
    header=(folder/'header.bin').read_bytes()
    if len(header)!=256 or header[:8]!=b'BF2HSP01' or struct.unpack_from('<I',header,32)[0]!=payload.VARIANT:
        raise ValueError('A* native path variant26 required')
    data=(folder/'events.bin').read_bytes()
    if len(data)%128:raise ValueError('incomplete logical record')
    hz=json.loads((folder/'CLOCK.json').read_text(encoding='utf-8'))['estimated_tsc_hz']
    if hz<=0:raise ValueError('invalid TSC clock')
    context=json.loads((folder/'EXPECTATION.json').read_text(encoding='utf-8'))
    base=context['identity']['aidll_base']
    counts,errors,orphans=Counter(),Counter(),Counter()
    events,requests,advances,releases,consumes,cancels=[],[],[],[],[],[]
    active,pending,cancel_by_reservation={},{},{}
    peak=0
    def f(bits):return struct.unpack('<f',struct.pack('<I',bits))[0]
    def pair(a,b):
        reasons=[]
        if a['aux']!=b['aux']:reasons.append('cpu_aux_changed')
        if a['tsc']>b['tsc']:reasons.append('backwards_tsc')
        return dict(before=a,after=b,excluded=reasons,elapsed_us_including_observer=
                    (b['tsc']-a['tsc'])*1e6/hz if not reasons else None)
    def req(e):
        if e['w0'] not in active:
            active[e['w0']]=dict(epoch=len(requests)+1,resource=e['w0'],inputs_seen=False)
            requests.append(active[e['w0']])
        return active[e['w0']]
    first_sequence=struct.unpack_from('<I',data)[0] if data else 1
    if first_sequence%2!=1:raise ValueError('invalid ring starting sequence')
    for i,raw in enumerate(struct.iter_unpack('<32I',data)):
        k=raw[1]
        if raw[0]!=first_sequence+i*2 or raw[16]!=first_sequence+i*2+1 or k not in payload.SITES or raw[7]!=payload.SITES[k]['rva'] or any(raw[j]!=raw[j+16] for j in (1,2,3,4,5,7)):
            raise ValueError(f'invalid committed event {i}')
        e=dict(index=i,kind=k,name=payload.SITES[k]['name'],tid=raw[4],
               tsc=raw[2]+(raw[3]<<32),aux=raw[22],**dict(zip(payload.PAYLOAD_FIELDS,raw[8:16]+raw[24:32])))
        counts[k]+=1
        if k==8:
            cancels.append(e)
            if e['w1']!=0xffffffff:cancel_by_reservation[(e['tid'],e['w0']+0x4c)]=e
        else:
            resource=e['w0']
            if k==1:
                if resource in active:errors['new_inputs_before_observed_clear']+=1
                active[resource]=dict(epoch=len(requests)+1,resource=resource,inputs_seen=True,input_event=e,
                    owner=e['w1'],manager=e['w2'],tree=e['w3'],start_polygon=e['w4'],goal_polygon=e['w5'],
                    start_position=[f(e['w'+str(j)]) for j in (6,7,8)],goal_position=[f(e['w'+str(j)]) for j in (9,10,11)],
                    position_bits=[e['w'+str(j)] for j in range(6,12)],cost_object=e['w12'],
                    config_raw=[e['w13'],e['w14'],e['w15']],same_polygon=e['w4']==e['w5'])
                requests.append(active[resource]);peak=max(peak,len(active))
            r=req(e);e['epoch']=r['epoch']
            if k==2:
                r['ready_event']=e
                if r.get('inputs_seen'):
                    if (r['tree'],r['start_polygon'],r['goal_polygon'],r['cost_object'])!=(e['w1'],e['w5'],e['w6'],e['w13']):errors['ready_input_identity_changed']+=1
                if e['w5']>=e['w2'] or e['w6']>=e['w2']:errors['polygon_index_outside_count']+=1
                r['selected_geometry']=dict(tree=e['w1'],polygon_count=e['w2'],polygon_array=e['w3'],neighbor_array=e['w4'],
                    start_neighbor_count=e['w7']&255,start_material=(e['w7']>>8)&255,start_neighbor_offset=e['w8'],
                    goal_neighbor_count=e['w9']&255,goal_material=(e['w9']>>8)&255,goal_neighbor_offset=e['w10'],
                    selected_cost_bits=[e['w11'],e['w12']],selected_costs=[f(e['w11']),f(e['w12'])])
            elif k==3:
                key=('advance',e['tid'],resource,e['w12'])
                if key in pending:errors['advance_pre_overlap']+=1
                pending[key]=e
                if 'first_advance' not in r:
                    r['first_advance']=e
                    if 'ready_event' in r:r['ready_to_first_advance']=pair(r['ready_event'],e)
            elif k==4:
                pre=pending.pop(('advance',e['tid'],resource,e['w12']),None)
                if pre:
                    row=pair(pre,e);row['iteration_delta']=e['w2']-pre['w2'];row['status_transition']=f"{pre['w1']}->{e['w1']}";advances.append(row)
                else:orphans['advance_post_without_pre']+=1
            elif k==5:
                consumes.append(e);r['consume_event']=e
            elif k==6:
                key=('release',e['tid'],resource)
                if key in pending:orphans['release_check_without_clear']+=1
                pending[key]=e
            elif k==7:
                pre=pending.pop(('release',e['tid'],resource),None)
                if pre:
                    row=pair(pre,e)
                    row['route']='navigation_cancel' if pre['w11']==base+0xb2f02 else 'normal_search' if pre['w11']==base+0xb43fd else 'other'
                    row['owner_matched']=pre['w3']==pre['w10']
                    if not row['owner_matched']:errors['clear_after_owner_mismatch']+=1
                    if (pre['w12']-8,pre['w10'],pre['w11'])!=(e['w12'],e['w10'],e['w11']):errors['release_context_changed']+=1
                    if row['route']=='navigation_cancel':
                        cancel=cancel_by_reservation.pop((e['tid'],e['w9']),None)
                        if cancel:row['cancel_entry']=cancel
                        else:orphans['cancel_release_without_entry']+=1
                    releases.append(row)
                else:orphans['clear_without_check']+=1
                r['clear_event']=e;active.pop(resource,None)
        events.append(e)
    runway=[r['ready_to_first_advance']['elapsed_us_including_observer'] for r in requests if r.get('ready_to_first_advance',{}).get('elapsed_us_including_observer') is not None]
    invalid=struct.unpack_from('<I',header,36)[0]
    if invalid:errors['invalid_extra_snapshot']=invalid
    result=dict(scope='LOCAL_ASTAR_REUSABLE_PATH_POOL',variant=payload.VARIANT,logical_events=len(events),
        retained_first_sequence=first_sequence,older_records_overwritten=first_sequence>1,event_counts=dict(counts),
        request_inputs=counts[1],ready_requests=counts[2],same_polygon_inputs=sum(r.get('same_polygon',False) for r in requests),
        complete_advance_pairs=len(advances),consume_events=len(consumes),complete_release_pairs=len(releases),
        cancellation_entries=len(cancels),cancel_entries_with_local_slot=sum(e['w1']!=0xffffffff for e in cancels),
        release_routes=dict(Counter(r['route'] for r in releases)),cancel_entry_to_clear_pairs=sum('cancel_entry' in r for r in releases),
        ready_to_first_advance_us_including_observer=stats(runway),peak_observed_inflight=peak,
        distinct_trees=len({r['tree'] for r in requests if r.get('inputs_seen')}),
        distinct_managers=len({r['manager'] for r in requests if r.get('inputs_seen')}),
        fxsave_unavailable=struct.unpack_from('<I',header,40)[0],pending_at_end=len(pending),unmatched=dict(orphans),errors=dict(errors),
        limits='Lifecycle ring plus repeated adopted external results; inspect slot journal/final SLOTS proof for selected output/release. Early-to-advance elapsed is observed runway, not guaranteed worker time. No full material epoch or FPS acceptance.')
    result['native_paths'] = decode_paths(folder, events)
    save(folder/'EVENTS.json',events);save(folder/'REQUESTS.json',requests);save(folder/'ADVANCES.json',advances)
    save(folder/'RELEASES.json',releases);save(folder/'CONSUMES.json',consumes);save(folder/'CANCELS.json',cancels);save(folder/'ANALYSIS.json',result)
    return result



def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int)
    p.add_argument('--seconds',type=float,default=30,help='capture duration in seconds, default 30, maximum 120')
    p.add_argument('--delay',type=float,default=8,help='seconds to return to game before capture, default 8')
    p.add_argument('--analyze',type=Path)
    args = p.parse_args()
    if args.analyze:
        print(json.dumps(analyze(args.analyze),ensure_ascii=False,indent=2))
        return 0
    if not 0 < args.seconds <= 120 or not 0 <= args.delay <= 30:
        raise ValueError('seconds (0,120], delay [0,30]')
    receipt = require_validation()
    out = ROOT/'temp/runs/ai-path-expanded-native-20261023'/str(time.time_ns())
    out.mkdir(parents=True)
    print(f'Results: {out}',flush=True)
    allocation = None
    started = False
    cap = {}
    try:
        save(out/'CLOCK.json',helper.probe_clock())
        metadata = helper.discover(args.pid)
        save(out/'DISCOVERY.json',metadata)
        with helper.ProcessReader(metadata['pid'],metadata['process_started_utc']) as reader:
            profile,_ = identity_gate.attach(metadata,reader,helper.runtime_gate)
            module = profile['aidll_base']
            # Check the exact stolen instructions and the statically bound local
            # caller/callee ranges, not a SOURCE-derived virtual slot assumption.
            disk = Path(profile['aidll_path']).read_bytes()
            image = helper.runtime_gate.Image(disk,module)
            windows = [(module+s['rva'],s['original']) for s in payload.SITES.values()]
            windows += [(module+rva,image.window(rva,size)) for rva,size in
                        ((0x47e70,0x70),(0x47de0,0x90),(0x48120,0x110),(0xb2ed0,0x75),
                         (0x4b900,0x110),(0xd9740,0x107),(0xd96b0,0x83),
                         (0x44e60,0xb0),(0xd8a50,0x20),
                         (0xd44f0,0x40),(0xd4530,0x20),(0xd4710,0x17),(0xd8e90,0x47),(0xda680,0x16))]
            helper.runtime_gate.recheck(reader,windows)
            save(out/'EXPECTATION.json',dict(identity=profile,candidate_identity=identity(),fixture=receipt,
                variant=payload.VARIANT,source_commit='ccf30993258bfb9638db4aa7115c8a4c1a456e55',
                expected='Bounded repeated original-owner adoption of external short paths; native output, matched release, proof harvest and slot reuse.',
                contract='Exact V022 byte/structure binding. Publisher only writes pinned private mailbox. Original owner validates before selected native searches are skipped; all other requests keep native computation.',
                exclusion='Explicit bounded pool experiment. Path-local content checks do not prove whole-map epoch/optimality or exact native x87/frontier policy. No FPS conclusion.'))
            print(f'请切回有BOT活动、未暂停的地图；{args.delay:g}秒后记录A*早期输入与取消，请在这{args.seconds:g}秒内发布小队命令；到时自动恢复。',flush=True)
            if args.delay:
                time.sleep(args.delay)
            helper.runtime_gate.recheck(reader,windows)
            pid,ticks = metadata['pid'],reader.creation_ticks
            allocation = invoke('--allocate',pid,ticks,payload.SIZE)
            save(out/'ALLOCATED.json',allocation)
            binary = out/'payload.bin'
            binary.write_bytes(payload.build(allocation['allocation_base'],module))
            command = [str(NATIVE),*map(str,('--capture',pid,ticks,module,allocation['allocation_base'],
                payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,out,args.seconds))]
            process = subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            started = True
            try:
                stdout,stderr = process.communicate(timeout=args.seconds+45)
            except KeyboardInterrupt:
                print('等待观测器恢复完成。',flush=True)
                stdout,stderr = process.communicate(timeout=args.seconds+45)
            (out/'native.stdout.txt').write_text(stdout,encoding='utf-8')
            (out/'native.stderr.txt').write_text(stderr,encoding='utf-8')
            if (out/'CAPTURE.json').exists():
                cap = json.loads((out/'CAPTURE.json').read_text(encoding='utf-8'))
            if process.returncode or not cap.get('restored') or not cap.get('freed'):
                raise RuntimeError(f'capture requires review: {cap}; {stderr}')
            helper.runtime_gate.recheck(reader,windows)
            save(out/'RESTORE_READBACK.json',dict(original_windows_match=True,hook_windows=len(payload.SITES)))
            print(f"实际运行 {cap['elapsed_seconds']:.1f} 秒，记录时限 {args.seconds:g} 秒，缓冲覆盖 {cap.get('overwritten_slots',0)} 槽。",flush=True)
            if cap.get('overwritten_slots',0):
                print('记录采用循环缓冲，已保留最后16384条逻辑事件；早期记录被覆盖，不代表提前结束。',flush=True)
            r = analyze(out)
            np = r['native_paths']
            print(f"原生路径观察 {np['total_observed']} 份，保留最近 {np['retained']} 份，其中完整非空 {np['complete']}、截断 {np['truncated']}、空链 {np['empty']}、未关联 {np['unassociated']}。",flush=True)
            resources = r['complete_advance_pairs']
            print(f"已记录 {resources} 次完整搜索资源推进、{r['request_inputs']} 次请求输入、{r['cancellation_entries']} 次取消入口、{r['complete_release_pairs']} 次释放门配对；采用候选入口已恢复，临时内存已释放。",flush=True)
            if r['fxsave_unavailable'] or r['errors']:
                raise RuntimeError('snapshot/pair contract requires review; see ANALYSIS.json')
            if not resources:
                print('本轮没有完整搜索推进样本，尚不能判断寻路工作量。',flush=True)
                return 0
            return 0
    except BaseException as exc:
        save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)))
        if allocation and not started:
            invoke('--free',allocation['pid'],allocation['creation_ticks'],allocation['allocation_base'])
        if started and not cap.get('restored'):
            print('未确认恢复，请退出BF2清除临时观测修改；磁盘DLL未改。',flush=True)
        raise
    finally:
        print(f'Results: {out}',flush=True)


if __name__ == '__main__':
    sys.exit(main() or 0)
