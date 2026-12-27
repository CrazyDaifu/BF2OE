"""Continuous externally computed short paths with bounded, reusable native mailboxes."""
from pathlib import Path
import argparse
from collections import Counter, deque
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
import traceback
import bridge_support
import runtime_components
from worker_pool import Endpoint, physical_services, drain_services
from controller_timing import ControllerTiming
from idle_poll import IdlePoll, has_work
from runtime_telemetry import (TimingSamples, local_sample, initialize_advance_timing,
    observe_advance_events, close_advance_timing, advance_sample, initialize_updater_timing, updater_sample)

TELEMETRY = None
VALIDATION_DEBUG = True
SESSION_GUARD = None

BASE=Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'
sys.path.insert(0,str(BASE))
from cpu_metrics import Meter
ASYNC=Path(__file__).resolve().parent.parent/'ai-async-policy-20261023'
sys.path.insert(0,str(ASYNC))
sys.path.insert(0,str(BASE))
sys.path.insert(0,str(Path(__file__).resolve().parent))
# Bind the selected controller before creating its rolling subclass. Replacing
# a module variable later cannot change LocalRollingTracker's inheritance.
Tracker=bridge_support.load('_joint_local_tracker',runtime_components.path('local','controller')).Tracker
from service import Clock,Service
import realtime_reader
import mailbox
from publisher import Publisher,plan_module
import retention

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


class LocalHistory:
    NAMES=('events','requests','replies','batches','flow')
    def __init__(self,root):
        self.root=Path(root);self.paths={n:self.root/f'LOCAL_{n.upper()}.jsonl' for n in self.NAMES}
        self.files={n:p.open('x',encoding='utf-8',newline='\n') for n,p in self.paths.items()}
        self.counts={n:0 for n in self.NAMES}
    def append(self,name,row):
        if name not in self.files:raise ValueError('unknown local history journal')
        self.counts[name]+=1
        if not VALIDATION_DEBUG and self.counts[name]>retention.MONITOR_ROWS:return
        self.files[name].write(json.dumps(row,ensure_ascii=False,separators=(',',':'))+'\n')
        if self.counts[name]%256==0:self.files[name].flush()
    def close(self):
        for f in self.files.values():
            if not f.closed:f.flush();f.close()
    def rows(self,name):
        self.close()
        with self.paths[name].open('r',encoding='utf-8') as f:
            for line in f:
                if line.strip():yield json.loads(line)


class LocalRollingTracker(Tracker):
    """Keep only live work and bounded windows in memory; retain full audit on disk."""
    def __init__(self,maps,module_base,config_reader,out):
        super().__init__(maps,module_base,config_reader)
        self.events=deque(maxlen=retention.EVENT_WINDOW)
        self.replies=deque(maxlen=retention.OUTPUT_WINDOW)
        self.new_replies=deque()
        self.new_request_ids=deque()
        self.retired_ids=deque()
        self.retired_candidates=deque()
        self.retired_candidate_ids=set()
        self.tombstones=retention.Tombstones()
        self.timing=TimingSamples()
        self.last_request_id=0
        self.total_requests=0;self.total_events=0;self.total_batches=0
        self.rolling_history=True
        self.history=LocalHistory(out)

    def process(self,events,submit,now):
        clean=[{k:v for k,v in e.items() if k!='raw'} for e in events]
        for e in clean:
            if e['kind']==1:
                rid=e['sequence_extended']
                if rid<=self.last_request_id or self.tombstones.contains(rid):
                    raise ValueError('local native request sequence reused or regressed')
                self.last_request_id=rid
            self.history.append('events',e)
        before=set(self.batches)
        super().process(events,submit,now)
        self.total_events+=len(clean)
        for e in clean:
            if e['kind']==1:
                self.total_requests+=1;self.new_request_ids.append(e['sequence_extended'])
        while self.retired_ids:
            rid=self.retired_ids.popleft()
            if rid not in self.retired_candidate_ids:
                self.retired_candidates.append(rid);self.retired_candidate_ids.add(rid)
        for batch in self.batches.keys()-before:
            self.history.append('batches',dict(batch_id=batch,**self.batches[batch]))
            self.total_batches+=1

    def receive(self,key,envelope):
        result=envelope['result'];batch=result.get('batch_id')
        if result.get('error'):
            return super().receive(key,envelope)
        record=self.batches.get(batch)
        if record is None:
            return super().receive(key,envelope)
        expected=list(record['requests'])
        answers=list(result['results'])
        if record['key']!=list(key):raise ValueError('batch map mismatch')
        if result['graph_generation']!=self.maps[key]['generation']:raise ValueError('response graph mismatch')
        if [r['request_id'] for r in answers]!=expected:raise ValueError('batch request echo mismatch')

        missing=[]
        for rid in dict.fromkeys(expected):
            if rid not in self.requests:
                identity=self.tombstones.rows.get(rid)
                missing.append(dict(request_id=rid,
                    tombstone_generation=identity[2] if identity is not None and len(identity)==5 else None))
        if missing:
            raise RuntimeError('in-flight worker batch references request records already removed: '
                f'batch_id={batch} missing={missing}')
        # A registered batch is an outstanding attempt and must keep every
        # request alive through reply validation.  Do not silently discard a
        # result when this retirement invariant is violated.
        super().receive(key,envelope)
        host_wall_ms=result.get('host_wall_ms')
        if isinstance(host_wall_ms,(int,float)) and not isinstance(host_wall_ms,bool):
            self.timing.add('workerBatchWall',host_wall_ms*1000)
        submitted_ns=record.get('submitted',{}).get('host_ns')
        received_ns=envelope.get('received',{}).get('host_ns')
        roundtrip_us=None
        if (isinstance(submitted_ns,int) and not isinstance(submitted_ns,bool)
                and isinstance(received_ns,int) and not isinstance(received_ns,bool)
                and received_ns>=submitted_ns):
            roundtrip_us=(received_ns-submitted_ns)/1000
            self.timing.add('hostSubmitToReply',roundtrip_us)
        record['worker_host_wall_ms']=host_wall_ms
        record['host_submit_to_reply_us']=roundtrip_us
        self.history.append('batches',dict(batch_id=batch,**record))
        self.batches.pop(batch)
        for answer in answers:
            r=self.requests[answer['request_id']]
            row=dict(request_id=r['request_id'],batch_id=batch,
                active_when_host_processed=r['active_when_host_processed'],
                received=envelope['received'],result=answer)
            self.history.append('replies',row);self.new_replies.append(row)

    def take_new_replies(self):
        rows=list(self.new_replies);self.new_replies.clear();return rows

    def pending_reply_count(self):
        return sum('reply' in r and not r.get('handled') for r in self.requests.values())

    def compact(self,publisher):
        pending=set(publisher.pending)
        pending.update(row['request_id'] for row in self.new_replies)
        pending.update(row['request_id'] for row in publisher.slots.values())
        for rid,r in self.requests.items():
            if 'reply' in r and rid not in pending:r['handled']=True
        # No requests are removed by the reply-marking pass. Only retirement
        # candidates need the outstanding-attempt protection map below.
        if not self.retired_candidates:return 0
        attempts={(batch,index):(rid,None) for batch,row in self.batches.items()
            for index,rid in enumerate(row['requests'])}
        removed=0
        for _ in range(len(self.retired_candidates)):
            rid=self.retired_candidates.popleft();self.retired_candidate_ids.discard(rid)
            r=self.requests.get(rid)
            if r is None:continue
            flow_row=publisher.flow.rows.get(rid)
            if flow_row is None:
                if 'reply' in r:continue
                reason=r.get('not_dispatched') or ('no_ready_event' if 'ready_event' not in r else 'no_enqueued_batch_record')
                publisher.flow.mark(r,'not_dispatched',reason)
                flow_row=publisher.flow.rows[rid]
            if flow_row.get('state') not in ('adopted_success','adopted_terminal','owner_rejected',
                    'native_retired_unused','native_fallback_returned','inactive_before_publish','unsupported_result','pack_rejected',
                    'resource_busy_skipped','publisher_rejected','stopped_prepared','not_dispatched'):
                self.retired_candidates.append(rid);self.retired_candidate_ids.add(rid);continue
            if not retention.can_archive(rid,r,self.active.get(r['resource']),pending,attempts):
                self.retired_candidates.append(rid);self.retired_candidate_ids.add(rid);continue
            self.history.append('requests',r)
            self.history.append('flow',flow_row)
            self.tombstones.remember(r)
            publisher.flow.rows.pop(rid)
            self.requests.pop(rid);removed+=1
        return removed

    def restore_history(self,flow):
        archived={row['request_id']:row for row in self.history.rows('requests')}
        archived.update(self.requests)
        self.requests=dict(sorted(archived.items()))
        self.events=list(self.history.rows('events'))
        self.replies=list(self.history.rows('replies'))
        batches={}
        for row in self.history.rows('batches'):
            item=dict(row);batch=item.pop('batch_id');batches[batch]=item
        batches.update(self.batches);self.batches=dict(sorted(batches.items()))
        for row in self.history.rows('flow'):flow.rows[row['request_id']]=row
        self.history.close()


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


def merge_disk_observations(tracker,folder,stream_path,stream_count):
    raw=(folder/'events.bin').read_bytes();first=struct.unpack_from('<I',raw)[0] if raw else 1
    final={first+2*i:raw[i*128:(i+1)*128] for i in range(len(raw)//128)}
    overlap=0;seen=set();row_size=136
    if Path(stream_path).stat().st_size%row_size:raise ValueError('incomplete live event journal')
    with Path(stream_path).open('rb') as journal:
        while True:
            block=journal.read(row_size)
            if not block:break
            if len(block)!=row_size:raise ValueError('truncated live event journal')
            seq,value=struct.unpack('<Q128s',block)
            if seq in final:
                if value!=final[seq]:raise ValueError('stream/disk committed event differs')
                overlap+=1;seen.add(seq)
    for r in read(folder/'REQUESTS.json'):
        if not r.get('inputs_seen'):continue
        seq=first+r['input_event']['index']*2
        live=tracker.requests.get(seq)
        if live is None:continue
        for field in ('first_advance','consume_event','clear_event'):
            if field in r:live[dict(first_advance='first_advance',consume_event='consume',clear_event='retired')[field]]=r[field]
        live['native_epoch']=r['epoch']
    return dict(stream_events=stream_count,disk_retained=len(final),overlap_identical=overlap,
        disk_not_seen_live=len(set(final)-seen))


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
    if not VALIDATION_DEBUG:
        counts=publication['counters']
        report=dict(passed=True,adopted=counts.get('adopted',0),
            terminal_adopted=counts.get('terminal_adopted',0),
            consume_witnessed=counts.get('consume_witnessed',0)+counts.get('terminal_consumed',0),output_verified=0,
            full_content_audit=False,full_output_audit=False,
            scope='compact bound original-owner freshness/consume/release witnesses; no output-content audit')
        save(out/'ADOPTION_REVIEW.json',report);return report
    from local_review import review_pool
    return review_pool(out,folder,publication,tracker)


def process_events(tracker,events,submit,now,timing_identity):
    observe_advance_events(tracker,events,timing_identity)
    tracker.process(events,submit,now)


def live_phase(pid,seconds,out,maps,services,clock,reader,command=None,mode='offload'):
    if mode not in ('native','offload'):raise ValueError('unknown calculation mode')
    if mode=='native' and services:raise ValueError('native baseline must not run workers')
    folder_queue=queue.Queue()
    stdout_path=out/'capture.stdout.txt';stdout_file=stdout_path.open('w',encoding='utf-8')
    process=subprocess.Popen(capture_command(pid,seconds) if command is None else command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8')
    def output():
        for line in process.stdout:
            stdout_file.write(line)
            if line.startswith('Results: '):folder_queue.put(Path(line[len('Results: '):].strip()))
            else:print(line,end='',flush=True)
    thread=threading.Thread(target=output,daemon=True);thread.start()
    tracker=None;state={};read_error=None;read_error_elapsed=None;allocation=None;folder=None;publisher=None
    meter=None;metrics=None;publisher_metered=False;phase_error=None;entered_live_loop=False
    stream_path=out/'LIVE_EVENTS.bin';stream_file=stream_path.open('wb');stream_count=0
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
        tracker=(LocalRollingTracker({} if mode=='native' else maps,identity['aidll_base'],reader,out)
            if SESSION_GUARD is not None else Tracker({} if mode=='native' else maps,identity['aidll_base'],reader))
        tracker.bind(allocation)
        tracker.controller_timing=ControllerTiming('local')
        timing_identity=initialize_advance_timing(tracker,allocation,'local')
        initialize_updater_timing(tracker,reader,identity['aidll_base'])
        for key in ('dispatched','replies'):tracker.counters.setdefault(key,0)
        save(out/'LIVE_READY.json',dict(capture=str(folder),allocation=allocation,mode='BOUNDED_201_NODE_PATH_POOL'))
        geometries={key:plan_module.load_geometry(out/'before',index) for index,key in enumerate(maps)}
        publisher.geometries=geometries
        def submit(key,batch,jobs):
            service=services[key]
            if isinstance(service,Endpoint) and len(jobs)>1:
                # Never take both workers when another ready group may need one.
                alone=sum(e['kind']==2 for e in events)==len(jobs)
                return service.submit(batch,jobs,allow_split=alone)
            return service.submit(batch,jobs)
        closed=False;last_update=time.perf_counter();begin=time.perf_counter_ns();poll_ns=0;poll_count=0
        entered_live_loop=True
        idle_poll=IdlePoll()
        while process.poll() is None:
            tracker.controller_timing.begin_poll()
            events=[];received_reply=False
            if meter is None and metrics is None:
                h=reader.read(allocation['allocation_base'],0x50)
                if h[:8]==b'BF2HSP01' and struct.unpack_from('<I',h,0x44)[0]==2:
                    helpers=dict(controller=os.getpid(),capture_wrapper=process.pid)
                    helpers.update({f'worker_{i}':s.process.pid for i,s in enumerate(physical_services(services))})
                    meter=Meter(pid,helpers);meter.start()
            if meter is not None and publisher.connection is not None and not publisher_metered:
                if publisher.connection.process is not None:
                    meter.add('publisher',publisher.connection.process.pid)
                publisher_metered=True
            quiescent=False if publisher.done else publisher.check_stop()
            if publisher.stopping:tracker.stop_pending()
            tracker.controller_timing.mark('stop_check')
            if not closed:
                start=time.perf_counter_ns()
                try:
                    events=realtime_reader.drain(reader,allocation['allocation_base'],state)
                    for e in events:
                        if VALIDATION_DEBUG or stream_count<retention.MONITOR_ROWS:stream_file.write(struct.pack('<Q128s',e['sequence_extended'],e['raw']))
                        stream_count+=1
                    if stream_count%256==0:stream_file.flush()
                    process_events(tracker,events,submit,clock.sample,timing_identity)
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
            tracker.controller_timing.mark('ring_dispatch')
            for key,reply in drain_services(services):
                received_reply=True;tracker.receive(key,reply)
            tracker.controller_timing.mark('replies')
            if SESSION_GUARD is not None:
                SESSION_GUARD.check(tracker,publisher=publisher,published=publisher.publications,
                    proofs=publisher.proofs,stream_count=tracker.total_events,enforce_limits=False)
            if not publisher.done:publisher.offer(tracker)
            tracker.controller_timing.mark('prepare_publish')
            if SESSION_GUARD is not None:
                SESSION_GUARD.check(tracker,publisher=publisher,published=publisher.publications,
                    proofs=publisher.proofs,stream_count=tracker.total_events,enforce_limits=False)
                tracker.compact(publisher)
                SESSION_GUARD.check(tracker,publisher=publisher,published=publisher.publications,
                    proofs=publisher.proofs,stream_count=tracker.total_events)
            if not publisher.done:
                pending_failure=publisher.pending_abort or tracker.pending_failure(stopping=publisher.stopping)
                if pending_failure and not (out/'PENDING_ABORT.json').exists():
                    save(out/'PENDING_ABORT.json',dict(reason=pending_failure,cooperativeStop=True))
                    (out.parent/'STOP').touch()
                    publisher.stopping=True;tracker.stop_pending()
            tracker.controller_timing.mark('housekeeping')
            if TELEMETRY is not None:
                TELEMETRY.emit_due(lambda: local_sample(tracker,publisher,reader,services,state))
            if time.perf_counter()-last_update>=10:
                print(f"运行中：已派发 {tracker.counters['dispatched']} 个外部请求，收到 {tracker.counters['replies']} 个结果；已发布={publisher.counters['published']}，已核采用/回收={publisher.counters['adopted']}。",flush=True)
                last_update=time.perf_counter()
            tracker.controller_timing.mark('monitor')
            delay=idle_poll.delay(active=bool(events) or received_reply or
                has_work(tracker,services,publisher=publisher,state=state),
                stopping=publisher.stopping or publisher.done)
            tracker.controller_timing.mark('idle_decision')
            tracker.controller_timing.end_poll()
            time.sleep(delay)
        thread.join(timeout=5)
        stdout_file.flush()
        cap=read(folder/'CAPTURE.json')
        if not publisher.done:raise RuntimeError('native owner ended without publisher stop/ack')
        if process.returncode or not cap['restored'] or not cap['freed'] or not read(folder/'RESTORE_READBACK.json')['original_windows_match']:
            raise RuntimeError(f'capture cleanup failed; see {folder}')
        if read_error and read_error_elapsed<max(0,seconds-.5):
            raise RuntimeError(f'live reader failed before normal shutdown at {read_error_elapsed:.3f}s: {read_error}')
        for service in services.values():service.finish()
        for key,reply in drain_services(services):tracker.receive(key,reply)
        tracker.observe_final_header((folder/'header.bin').read_bytes())
        final_pending_failure=tracker.pending_summary().get('failure')
        if final_pending_failure and not (out/'PENDING_ABORT.json').exists():
            save(out/'PENDING_ABORT.json',dict(reason=final_pending_failure,cooperativeStop=True,
                detectedFromFinalHeader=True))
            (out.parent/'STOP').touch()
        if isinstance(tracker,LocalRollingTracker):
            tracker.compact(publisher)
            tracker.restore_history(publisher.flow)
        publisher.finalize(tracker)
        stream_file.flush();stream_file.close()
        overlap=merge_disk_observations(tracker,folder,stream_path,stream_count) if VALIDATION_DEBUG else dict(disk_not_seen_live=0,not_run=True,reason='optional disk event reconciliation disabled in normal')
        if not state.get('final_drained_before_done') or overlap['disk_not_seen_live']:
            raise RuntimeError('final pinned ring drain was not complete')
        close_advance_timing(tracker)
        summary=tracker.summary(read(folder/'CLOCK.json')['estimated_tsc_hz'])
        summary['limitations'][-1]='Strict selected local requests remain pending for worker results; unsupported or invalid held outcomes cooperatively stop the experiment. Unselected native scope remains native.'
        summary['local_pending']=tracker.pending_summary()
        summary['timingUs']=tracker.timing.snapshot()
        summary['controllerStages']=tracker.controller_timing.snapshot()
        summary['advanceTiming']=advance_sample(tracker)
        summary['updaterTiming']=updater_sample(tracker)
        summary['pending_abort']=read(out/'PENDING_ABORT.json') if (out/'PENDING_ABORT.json').exists() else None
        summary.update(capture=str(folder),reader_state=state,stream_verification=overlap,
            allocation_end_read_error=read_error,poll_count=poll_count,poll_wall_ms=poll_ns/1e6,calculation_mode=mode,process_cpu=metrics,
            phase_host_wall_ms=(time.perf_counter_ns()-begin)/1e6)
        summary['requests_seen']=tracker.total_requests if isinstance(tracker,LocalRollingTracker) else len(tracker.requests)
        summary['history_scope']='full' if VALIDATION_DEBUG else 'bounded samples; aggregate counters cover full run'
        summary['has_observed_astar_work']=bool(summary['requests_seen'])
        save(out/'STREAM_REQUESTS.json',list(tracker.requests.values()));save(out/'STREAM_REPLIES.json',tracker.replies)
        save(out/'STREAM_BATCHES.json',tracker.batches);save(out/'STREAM_EVENTS.json',tracker.events)
        summary['adoption']=review_adoption(out,folder,publisher.report,tracker)
        summary['lifecycle_passed']=True
        summary['passed_scope']='local lane completion and retirement only'
        summary['lane_async_work']=dict(dispatched=tracker.counters.get('dispatched',0),
            replies=tracker.counters.get('replies',0),published=publisher.counters.get('published',0),
            adopted=summary['adoption']['adopted'],
            terminal_adopted=summary['adoption']['terminal_adopted'],
            status='adopted' if summary['adoption']['adopted']+summary['adoption']['terminal_adopted'] else 'no_adoption')
        save(out/'ASYNC_SUMMARY.json',summary)
        if TELEMETRY is not None:
            TELEMETRY.emit_due(lambda: local_sample(tracker,publisher,reader,services,state,cleanup=True),force=True)
        return folder,tracker,summary
    except BaseException as exc:
        if tracker is not None and hasattr(tracker,'controller_timing'):tracker.controller_timing.end_poll()
        phase_error=exc
        bridge_support.save_diagnostic(save,out/'ERROR.json',
            dict(type=type(exc).__name__,error=str(exc),traceback=traceback.format_exc()),exc)
        # Coordinate the other lane now, not after this finally has waited.
        bridge_support.save_diagnostic(lambda path,value:path.touch(),out.parent/'STOP',None,exc)
        if allocation is not None:
            try:
                native.invoke('--request-stop',pid,allocation['creation_ticks'],allocation['allocation_base'])
                bridge_support.save_diagnostic(save,out/'ERROR_STOP.json',dict(requested=True),exc)
            except Exception as cleanup:
                bridge_support.save_diagnostic(save,out/'STOP_ERROR.json',dict(error=str(cleanup)),exc)
        raise
    finally:
        if tracker is not None and hasattr(tracker,'controller_timing'):tracker.controller_timing.end_poll()
        if not stream_file.closed:stream_file.close()
        if isinstance(tracker,LocalRollingTracker):tracker.history.close()
        if meter is not None:meter.close()
        cleanup_error=None
        publisher_transport_closed=publisher is None
        if publisher is not None and not publisher.done:
            try:publisher.finish()
            except Exception as cleanup:
                cleanup_error=str(cleanup)
                try:publisher.abort_transport()
                except Exception as shutdown:
                    cleanup_error+='; transport termination: '+str(shutdown)
                    if getattr(shutdown,'publisher_cleanup_errors',None):
                        cleanup_error+='; cleanup attempts: '+json.dumps(shutdown.publisher_cleanup_errors)
        if publisher is not None:publisher_transport_closed=publisher.transport_closed
        if phase_error is not None and allocation is not None and not entered_live_loop:
            # No submit/offer was reachable. Retry the shared pre-dispatch handshake
            # after publisher transport closes; never apply this to live work.
            if publisher_transport_closed:
                early_cleanup=bridge_support.stop_unpublished_capture(native,pid,
                    allocation['creation_ticks'],allocation['allocation_base'],process,phase_error)
            else:
                # Do not race DONE against a publisher whose view/lease may live.
                early_cleanup=dict(blocked=True,reason='publisher transport closure unconfirmed',
                    publisher_transport_closed=False)
            bridge_support.save_diagnostic(save,out/'EARLY_CAPTURE_CLEANUP.json',early_cleanup,phase_error)
        elif phase_error is not None and allocation is not None and (publisher is None or not publisher.done):
            # A separate native process obtains the publisher lease after uncertain IPC is dead.
            try:
                native.invoke('--publisher-done',pid,allocation['creation_ticks'],allocation['allocation_base'])
                bridge_support.save_diagnostic(save,out/'ERROR_DONE.json',dict(acknowledged=True),phase_error)
            except Exception as cleanup:
                cleanup_error=(cleanup_error or '')+'; standalone DONE: '+str(cleanup)
        if cleanup_error:bridge_support.save_diagnostic(save,out/'CLEANUP_ERROR.json',dict(error=cleanup_error),phase_error)
        if process.poll() is None:
            print('等待原观察器按时恢复入口。',flush=True)
            try:process.wait(timeout=seconds+45)
            except subprocess.TimeoutExpired:print(f'恢复未确认，请退出BF2；采集目录 {folder}',flush=True)
        thread.join(timeout=2)
        if phase_error is not None and process.poll() is not None:
            # Exit is not cleanup proof; the retirement journal still requires
            # the matching native CAPTURE/RECOVERY and worker receipts.
            phase_error.native_process_returned=True
            phase_error.native_process_exit_code=process.returncode
        if phase_error is not None and folder is not None and (folder/'CAPTURE.json').exists():
            try:bridge_support.save_diagnostic(save,out/'ERROR_CLEANUP.json',read(folder/'CAPTURE.json'),phase_error)
            except OSError as read_error:phase_error.diagnostic_write_error=str(read_error)
        stdout_file.flush();stdout_file.close()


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
            print(f'已准备{len(maps)}份owned地图、模式{args.mode}、工作线程{sum(s.ready_value["actual_threads"] for s in physical_services(services))}；现在正式采集{args.seconds:g}秒。',flush=True)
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
