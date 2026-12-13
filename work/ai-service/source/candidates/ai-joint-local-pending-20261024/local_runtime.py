"""Continuous externally computed short paths with bounded, reusable native mailboxes."""
from pathlib import Path
import argparse
from collections import Counter
import importlib.util
import json
import math
import queue
import struct
import subprocess
import sys
import threading
import time
import os
from runtime_telemetry import local_sample

TELEMETRY = None
SESSION_GUARD = None

BASE=Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'
sys.path.insert(0,str(BASE))
from cpu_metrics import Meter
ASYNC=Path(__file__).resolve().parent.parent/'ai-async-policy-20261023'
sys.path.insert(0,str(ASYNC))
sys.path.insert(0,str(BASE))
sys.path.insert(0,str(Path(__file__).resolve().parent))
from controller import Tracker
from service import Clock,Service
import realtime_reader
import mailbox
from publisher import Publisher,plan_module

CANDIDATE=Path(__file__).resolve().parent
HERE=BASE;ROOT=HERE.parents[2]
NATIVE=HERE
WARMUP=HERE/'warmup.py'
POLICY=HERE.parent/'ai-native-policy-20261023'
SNAPSHOT=HERE.parent/'ai-owned-cost-snapshot-20261024'/'snapshot.exe'


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module


sys.path.insert(0,str(NATIVE))
native=load('async_native_observer',NATIVE/'observe.py')
policy=load('native_policy_helpers',POLICY/'test_worker.py')
save=native.save


def read(path):return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def capture_command(pid,seconds,delay=0):
    return [sys.executable,'-X','utf8','-B',str(NATIVE/'observe.py'),'--pid',str(pid),'--seconds',str(seconds),'--delay',str(delay)]


def capture_sync(pid,seconds,out):
    command=capture_command(pid,seconds)
    command[4]=str(WARMUP)
    p=subprocess.run(command,capture_output=True,text=True,encoding='utf-8')
    with (out/'warmup.stdout.txt').open('a',encoding='utf-8') as log:log.write(p.stdout)
    with (out/'warmup.stderr.txt').open('a',encoding='utf-8') as log:log.write(p.stderr)
    paths=[Path(line[len('Results: '):].strip()) for line in p.stdout.splitlines() if line.startswith('Results: ')]
    if p.returncode or not paths:raise RuntimeError(f'warmup capture failed; see {out / "warmup.stdout.txt"}')
    return paths[-1]


def prepare_requests(pid,out,capture=capture_sync):
    attempts=[]
    for seconds in (8,6):
        folder=capture(pid,seconds,out)
        cap=read(folder/'CAPTURE.json')
        if not cap.get('restored') or not cap.get('freed') or not read(folder/'RESTORE_READBACK.json').get('original_windows_match'):
            raise RuntimeError(f'preparation cleanup was not confirmed: {folder}')
        requests=read(folder/'REQUESTS.json')
        attempts.append(dict(capture=str(folder),seconds=seconds,requests=len(requests)))
        save(out/'PREPARATION.json',dict(attempts=attempts))
        if any(r.get('selected_geometry') and r.get('inputs_seen') for r in requests):return folder
        print('准备阶段尚未发现新的寻路请求；请保持游戏未暂停，让BOT移动或发布移动命令，继续等待。',flush=True)
    raise RuntimeError('地图准备未发现新的A*请求；本轮尚未进入正式采集，观察器已恢复。请确认有BOT活动后重试。')


def specs_from_prepared(folder,pid,creation_ticks):
    snapshot=read(Path(folder)/'before/SNAPSHOT.json')
    if (snapshot['pid'],snapshot['creation_ticks'])!=(pid,creation_ticks):
        raise ValueError('prepared map belongs to a different process instance')
    specs=[(e['tree'],e['counts']['polygons'],e['polygon_array'],e['neighbor_array'],e['cost_object']) for e in snapshot['maps']]
    if not 1<=len(specs)<=4:raise ValueError('invalid prepared map count')
    # The snapshot tool rechecks every current tree count/pointer before copying.
    return specs


def specs_from(folder):
    specs=[]
    for r in reversed(read(folder/'REQUESTS.json')):
        g=r.get('selected_geometry')
        if not g:continue
        s=(r['tree'],g['polygon_count'],g['polygon_array'],g['neighbor_array'],r['cost_object'])
        if s not in specs:specs.append(s)
    if not 1<=len(specs)<=4:raise ValueError(f'need 1..4 prepared map/cost pairs, got {len(specs)}')
    return specs


def snapshot(pid,ticks,specs,out):
    out.mkdir(parents=True,exist_ok=True)
    spec=out/'spec.bin';spec.write_bytes(struct.pack('<8sI',b'BF2NAVS1',len(specs))+b''.join(struct.pack('<5I',*s) for s in specs))
    p=subprocess.run([str(SNAPSHOT),'--snapshot',str(pid),str(ticks),str(spec),str(out)],capture_output=True,text=True)
    (out/'stdout.txt').write_text(p.stdout,encoding='utf-8');(out/'stderr.txt').write_text(p.stderr,encoding='utf-8')
    if p.returncode:
        if 'THREAD_RESTORE_UNCONFIRMED' in p.stderr:print('游戏线程恢复未确认，请退出BF2。',flush=True)
        raise RuntimeError(p.stderr.strip())
    result=read(out/'SNAPSHOT.json')
    if not result['threads_resumed']:raise ValueError('snapshot thread restore not confirmed')
    return result


def prepare_maps(folder,snap):
    maps={}
    for idx,e in enumerate(snap['maps']):
        raw={k:(folder/e['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
        graph=folder/f'map-{idx}-persistent.bin'
        policy.write_raw_input(graph,raw['polygons'],raw['vertices'],raw['vertex_indices'],raw['neighbors'],raw['costs'],[],idx+1)
        maps[e['tree'],e['cost_object']]=dict(entry=e,generation=idx+1,graph=graph,
            rows=[struct.unpack_from('<BBHI',raw['polygons'],i) for i in range(0,len(raw['polygons']),20)],
            cost_bits=[x[0] for x in struct.iter_unpack('<I',raw['costs'])])
    return maps


def compare_snapshots(pre,post):
    a,b=read(pre/'SNAPSHOT.json'),read(post/'SNAPSHOT.json');reports=[]
    if len(a['maps'])!=len(b['maps']):return dict(same_at_bookends=False,reason='map_count_changed',strict_epoch=False)
    for old,new in zip(a['maps'],b['maps']):
        differing={};material=[]
        for key,file in old['files'].items():
            x=(pre/file).read_bytes();y=(post/new['files'][key]).read_bytes()
            differing[key]=x!=y
            if key=='polygons' and len(x)==len(y):
                material=[dict(polygon=i,old=m,new=n) for i,(m,n) in enumerate(zip(x[1::20],y[1::20])) if m!=n]
        reports.append(dict(tree=old['tree'],cost_object=old['cost_object'],changed_arrays=differing,material_changes=material))
    return dict(same_at_bookends=not any(any(m['changed_arrays'].values()) for m in reports),maps=reports,strict_epoch=False,
        limitation='Only before/after owned contents. Transient ABA and paused mid-writer state remain unproven; selected path receives additional original-owner checks.')


def merge_disk_observations(tracker,folder,stream):
    raw=(folder/'events.bin').read_bytes();first=struct.unpack_from('<I',raw)[0] if raw else 1
    final={first+2*i:raw[i*128:(i+1)*128] for i in range(len(raw)//128)}
    overlap=0
    for seq,value in stream.items():
        if seq in final:
            if value!=final[seq]:raise ValueError('stream/disk committed event differs')
            overlap+=1
    for r in read(folder/'REQUESTS.json'):
        if not r.get('inputs_seen'):continue
        seq=first+r['input_event']['index']*2
        live=tracker.requests.get(seq)
        if live is None:continue
        for field in ('first_advance','consume_event','clear_event'):
            if field in r:live[dict(first_advance='first_advance',consume_event='consume',clear_event='retired')[field]]=r[field]
        live['native_epoch']=r['epoch']
    return dict(stream_events=len(stream),disk_retained=len(final),overlap_identical=overlap,
        disk_not_seen_live=len(set(final)-set(stream)))


def compare_native(tracker,folder,out,versions):
    by_epoch={r['native_epoch']:r for r in tracker.requests.values() if 'native_epoch' in r}
    publication=read(out/'PUBLISHER.json') if (out/'PUBLISHER.json').exists() else {}
    selected={p['request_id'] for p in publication.get('publications',[])}
    reports=[]
    for p in read(folder/'NATIVE_PATHS.json'):
        r=by_epoch.get(p['epoch'])
        row=dict(sequence=p['sequence'],native_epoch=p['epoch'])
        if r is None:row.update(comparable=False,excluded='no_live_request')
        elif r['request_id'] in selected:row.update(comparable=False,excluded='selected_external_path_not_independent_native_oracle')
        elif 'reply' not in r:row.update(comparable=False,excluded=r.get('not_dispatched','no_live_reply'))
        elif p['truncated'] or p['has_cycle'] or not p['nodes']:row.update(comparable=False,excluded='bounded_or_empty_chain')
        else:
            expected=[n['polygon'] for n in p['nodes']];answer=r['reply']
            native_cost=struct.unpack('<f',struct.pack('<I',p['final_f_bits']))[0]
            if not math.isfinite(native_cost):row.update(comparable=False,excluded='nonfinite_native_cost')
            else:
                found=answer['status']=='found';delta=abs(native_cost-answer['cost']) if found else None
                row.update(comparable=True,request_id=r['request_id'],shadow_status=answer['status'],
                    native_polygons=expected,shadow_polygons=answer['polygon_path'],
                    polygon_sequence_equal=found and answer['polygon_path']==expected,
                    native_cost=native_cost,shadow_cost=answer['cost'] if found else None,
                    cost_delta=delta,cost_near=found and math.isclose(native_cost,answer['cost'],rel_tol=1e-4,abs_tol=1e-3))
        reports.append(row)
    comparable=[r for r in reports if r['comparable']]
    summary=dict(retained_native=len(reports),comparable=len(comparable),
        exclusions=dict(Counter(r['excluded'] for r in reports if not r['comparable'])),
        exact_polygon_sequence=sum(r['polygon_sequence_equal'] for r in comparable),
        native_shape_cost_near=sum(r['cost_near'] for r in comparable),
        map_same_at_bookends=versions.get('same_at_bookends'),strict_map_epoch=False,
        limitation='Initial owned map; endpoint checks and bookends do not prove current whole-map contents. Inspect ADOPTION_REVIEW separately for the selected path.')
    save(out/'NATIVE_ASYNC_COMPARISON.json',reports)
    return summary


def review_adoption(out,folder,publication,tracker):
    from local_review import review_pool
    return review_pool(out,folder,publication,tracker)


def live_phase(pid,seconds,out,maps,services,clock,reader,command=None,mode='offload'):
    if mode not in ('native','offload'):raise ValueError('unknown calculation mode')
    if mode=='native' and services:raise ValueError('native baseline must not run workers')
    folder_queue=queue.Queue();stdout=[]
    process=subprocess.Popen(capture_command(pid,seconds) if command is None else command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8')
    def output():
        for line in process.stdout:
            stdout.append(line)
            if line.startswith('Results: '):folder_queue.put(Path(line[len('Results: '):].strip()))
            else:print(line,end='',flush=True)
    thread=threading.Thread(target=output,daemon=True);thread.start()
    tracker=None;stream={};state={};read_error=None;read_error_elapsed=None;allocation=None;folder=None;publisher=None
    meter=None;metrics=None;publisher_metered=False;phase_error=None
    try:
        folder=folder_queue.get(timeout=15)
        while allocation is None and process.poll() is None:
            path=folder/'ALLOCATED.json'
            if path.exists():
                try:allocation=read(path)
                except json.JSONDecodeError:pass
            if allocation is None:time.sleep(.002)
        if allocation is None:raise ValueError('capture did not allocate an observer')
        if allocation['creation_ticks']!=reader.creation_ticks:raise ValueError('capture process changed')
        identity=read(folder/'EXPECTATION.json')['identity']
        publisher=Publisher(reader,allocation,{},out,native.invoke,save,mailbox)
        tracker=Tracker({} if mode=='native' else maps,identity['aidll_base'],reader)
        tracker.bind(allocation)
        for key in ('dispatched','replies'):tracker.counters.setdefault(key,0)
        save(out/'LIVE_READY.json',dict(capture=str(folder),allocation=allocation,mode='BOUNDED_201_NODE_PATH_POOL'))
        geometries={key:plan_module.load_geometry(out/'before',index) for index,key in enumerate(maps)}
        publisher.geometries=geometries
        def submit(key,batch,jobs):return services[key].submit(batch,jobs)
        closed=False;last_update=time.perf_counter();begin=time.perf_counter_ns();poll_ns=0;poll_count=0
        while process.poll() is None:
            if meter is None and metrics is None:
                h=reader.read(allocation['allocation_base'],0x50)
                if h[:8]==b'BF2HSP01' and struct.unpack_from('<I',h,0x44)[0]==2:
                    helpers=dict(controller=os.getpid(),capture_wrapper=process.pid)
                    helpers.update({f'worker_{i}':s.process.pid for i,s in enumerate(services.values())})
                    meter=Meter(pid,helpers);meter.start()
            if meter is not None and publisher.connection is not None and not publisher_metered:
                if publisher.connection.process is not None:
                    meter.add('publisher',publisher.connection.process.pid)
                publisher_metered=True
            quiescent=False if publisher.done else publisher.check_stop()
            if publisher.stopping:tracker.stop_pending()
            if not closed:
                start=time.perf_counter_ns()
                try:
                    events=realtime_reader.drain(reader,allocation['allocation_base'],state)
                    for e in events:stream[e['sequence_extended']]=e['raw']
                    tracker.process(events,submit,clock.sample)
                    closed=state.get('closed',False)
                except (OSError,RuntimeError) as exc:
                    # Allocation may be freed immediately after restore. Final
                    # CAPTURE + readback below must prove this was clean shutdown.
                    read_error=str(exc);read_error_elapsed=(time.perf_counter_ns()-begin)/1e9;closed=True
                poll_ns+=time.perf_counter_ns()-start;poll_count+=1
                if quiescent:
                    if read_error:raise RuntimeError('final pinned drain failed: '+read_error)
                    if state.get('next_seq')!=state.get('counter_extended',0)+1:
                        raise RuntimeError('quiescent ring contains an uncommitted final event')
                    state['final_drained_before_done']=True
                    state['quiescent_counter']=state['counter_extended']
                    if meter is None:raise RuntimeError('process metrics missed installed capture window')
                    metrics=meter.finish();meter=None
                    metrics.update(mode=mode,includes_native_owner_helper=False,
                        limitation='Observed process subset, excludes native owner helper and snapshot preparation; no frame-time/FPS measurement.')
                    save(out/'PROCESS_CPU.json',metrics)
                    publisher.finish();closed=True
            for key,service in services.items():
                for reply in service.drain():tracker.receive(key,reply)
            if SESSION_GUARD is not None:
                SESSION_GUARD.check(tracker,publisher=publisher,stream_count=len(stream))
            if not publisher.done:publisher.offer(tracker)
            if not publisher.done:
                pending_failure=publisher.pending_abort or tracker.pending_failure(stopping=publisher.stopping)
                if pending_failure and not (out/'PENDING_ABORT.json').exists():
                    save(out/'PENDING_ABORT.json',dict(reason=pending_failure,cooperativeStop=True))
                    (out.parent/'STOP').touch()
                    publisher.stopping=True;tracker.stop_pending()
            if TELEMETRY is not None:
                TELEMETRY.emit_due(lambda: local_sample(tracker,publisher,reader,services,state))
            if time.perf_counter()-last_update>=10:
                print(f"运行中：已派发 {tracker.counters['dispatched']} 个外部请求，收到 {tracker.counters['replies']} 个结果；已发布={publisher.counters['published']}，已核采用/回收={publisher.counters['adopted']}。",flush=True)
                last_update=time.perf_counter()
            time.sleep(.001)
        thread.join(timeout=5)
        (out/'capture.stdout.txt').write_text(''.join(stdout),encoding='utf-8')
        cap=read(folder/'CAPTURE.json')
        if not publisher.done:raise RuntimeError('native owner ended without publisher stop/ack')
        if process.returncode or not cap['restored'] or not cap['freed'] or not read(folder/'RESTORE_READBACK.json')['original_windows_match']:
            raise RuntimeError(f'capture cleanup failed; see {folder}')
        if read_error and read_error_elapsed<max(0,seconds-.5):
            raise RuntimeError(f'live reader failed before normal shutdown at {read_error_elapsed:.3f}s: {read_error}')
        for service in services.values():service.finish()
        for key,service in services.items():
            for reply in service.drain():tracker.receive(key,reply)
        tracker.observe_final_header((folder/'header.bin').read_bytes())
        final_pending_failure=tracker.pending_summary().get('failure')
        if final_pending_failure and not (out/'PENDING_ABORT.json').exists():
            save(out/'PENDING_ABORT.json',dict(reason=final_pending_failure,cooperativeStop=True,
                detectedFromFinalHeader=True))
            (out.parent/'STOP').touch()
        publisher.finalize(tracker)
        overlap=merge_disk_observations(tracker,folder,stream)
        if not state.get('final_drained_before_done') or overlap['disk_not_seen_live']:
            raise RuntimeError('final pinned ring drain was not complete')
        summary=tracker.summary(read(folder/'CLOCK.json')['estimated_tsc_hz'])
        summary['limitations'][-1]='Strict selected local requests remain pending for worker results; unsupported or invalid held outcomes cooperatively stop the experiment. Unselected native scope remains native.'
        summary['local_pending']=tracker.pending_summary()
        summary['pending_abort']=read(out/'PENDING_ABORT.json') if (out/'PENDING_ABORT.json').exists() else None
        summary.update(capture=str(folder),reader_state=state,stream_verification=overlap,
            allocation_end_read_error=read_error,poll_count=poll_count,poll_wall_ms=poll_ns/1e6,calculation_mode=mode,process_cpu=metrics,
            phase_host_wall_ms=(time.perf_counter_ns()-begin)/1e6)
        summary['has_observed_astar_work']=bool(tracker.requests)
        save(out/'STREAM_REQUESTS.json',list(tracker.requests.values()));save(out/'STREAM_REPLIES.json',tracker.replies)
        save(out/'STREAM_BATCHES.json',tracker.batches);save(out/'STREAM_EVENTS.json',tracker.events)
        summary['adoption']=review_adoption(out,folder,publisher.report,tracker)
        save(out/'ASYNC_SUMMARY.json',summary)
        if TELEMETRY is not None:
            TELEMETRY.emit_due(lambda: local_sample(tracker,publisher,reader,services,state,cleanup=True),force=True)
        return folder,tracker,summary
    except BaseException as exc:
        phase_error=exc
        save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)))
        if allocation is not None:
            try:
                native.invoke('--request-stop',pid,allocation['creation_ticks'],allocation['allocation_base'])
                save(out/'ERROR_STOP.json',dict(requested=True))
            except Exception as cleanup:
                save(out/'STOP_ERROR.json',dict(error=str(cleanup)))
        raise
    finally:
        if meter is not None:meter.close()
        cleanup_error=None
        if publisher is not None and not publisher.done:
            try:publisher.finish()
            except Exception as cleanup:
                cleanup_error=str(cleanup)
                try:publisher.abort_transport()
                except Exception as shutdown:cleanup_error+='; transport termination: '+str(shutdown)
        if phase_error is not None and allocation is not None and (publisher is None or not publisher.done):
            # A separate native process obtains the publisher lease after uncertain IPC is dead.
            try:
                native.invoke('--publisher-done',pid,allocation['creation_ticks'],allocation['allocation_base'])
                save(out/'ERROR_DONE.json',dict(acknowledged=True))
            except Exception as cleanup:
                cleanup_error=(cleanup_error or '')+'; standalone DONE: '+str(cleanup)
        if cleanup_error:save(out/'CLEANUP_ERROR.json',dict(error=cleanup_error))
        if process.poll() is None:
            print('等待原观察器按时恢复入口。',flush=True)
            try:process.wait(timeout=seconds+45)
            except subprocess.TimeoutExpired:print(f'恢复未确认，请退出BF2；采集目录 {folder}',flush=True)
        thread.join(timeout=2)
        if phase_error is not None and folder is not None and (folder/'CAPTURE.json').exists():
            save(out/'ERROR_CLEANUP.json',read(folder/'CAPTURE.json'))
        (out/'capture.stdout.txt').write_text(''.join(stdout),encoding='utf-8')


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int)
    p.add_argument('--seconds',type=float,default=30);p.add_argument('--delay',type=float,default=8)
    p.add_argument('--threads',type=int,default=4)
    p.add_argument('--mode',choices=('native','offload'),default='offload')
    p.add_argument('--prepared-from',type=Path);args=p.parse_args()
    if not 0<args.seconds<=120 or not 0<=args.delay<=30 or not 1<=args.threads<=4:raise ValueError('seconds/delay/threads bounds')
    out=ROOT/'temp/runs/ai-path-expanded-20261023'/str(time.time_ns());out.mkdir(parents=True)
    print(f'Results: {out}',flush=True);services={}
    try:
        native.require_validation();clock=Clock();clock.sample()
        metadata=native.helper.discover(args.pid);pid=metadata['pid']
        print(f'{args.delay:g}秒后准备地图，随后正式采集{args.seconds:g}秒；请切回有BOT活动、未暂停的地图，准备期间可发布移动命令触发寻路。',flush=True)
        if args.delay:time.sleep(args.delay)
        if args.prepared_from:
            with native.helper.ProcessReader(pid,metadata['process_started_utc']) as prepared_reader:
                specs=specs_from_prepared(args.prepared_from,pid,prepared_reader.creation_ticks)
                a=dict(creation_ticks=prepared_reader.creation_ticks)
            save(out/'WARMUP.json',dict(reused_descriptors_from=str(args.prepared_from),fresh_snapshot_required=True))
        else:
            warmup=prepare_requests(pid,out);save(out/'WARMUP.json',dict(capture=str(warmup)))
            a=read(warmup/'ALLOCATED.json');specs=specs_from(warmup)
        with native.helper.ProcessReader(pid,metadata['process_started_utc']) as reader:
            if reader.creation_ticks!=a['creation_ticks']:raise ValueError('process changed since warmup')
            pre=snapshot(pid,reader.creation_ticks,specs,out/'before')
            maps=prepare_maps(out/'before',pre);per_map=max(1,args.threads//len(maps))
            for key,m in (maps.items() if args.mode=='offload' else []):
                services[key]=Service(HERE/'worker.exe',m['graph'],per_map,m['generation'],clock)
                ready=services[key].ready_value
                if not ready.get('ready') or ready['graph_generation']!=m['generation'] or ready['actual_threads']!=per_map:
                    raise ValueError('persistent worker READY mismatch')
            print(f'已准备{len(maps)}份owned地图、模式{args.mode}、工作线程{sum(s.ready_value["actual_threads"] for s in services.values())}；现在正式采集{args.seconds:g}秒。',flush=True)
            capture,tracker,summary=live_phase(pid,args.seconds,out,maps,services,clock,reader,mode=args.mode)
            try:
                snapshot(pid,reader.creation_ticks,specs,out/'after')
                version=compare_snapshots(out/'before',out/'after')
            except RuntimeError as exc:
                if 'THREAD_RESTORE_UNCONFIRMED' in str(exc):raise
                version=dict(same_at_bookends=None,strict_epoch=False,error=str(exc),all_results_unvalidated=True)
            save(out/'MAP_VERSION_DIAGNOSTIC.json',version)
            summary.update(map_versions=version,native_comparison=compare_native(tracker,capture,out,version),no_live_path_commit=not bool(summary['adoption'].get('adopted',0)))
            save(out/'SUMMARY.json',summary)
            print(f"完成：派发 {tracker.counters['dispatched']} 请求、收到 {tracker.counters['replies']} 结果；外部路径采用 {summary['adoption']['adopted']} 次，最终事件已排空。",flush=True)
    except BaseException as exc:
        save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)));raise
    finally:
        for service in services.values():
            if not service.closed:
                try:service.finish()
                except BaseException as exc:print(f'worker cleanup: {exc}',flush=True)
        print(f'Results: {out}',flush=True)


if __name__=='__main__':
    raise SystemExit('Library candidate: use the joint lifecycle launcher and its execution identity gate.')
