"""Only the request/ready ring needed for map discovery; no path/full-proof audit."""
import json
import math
from collections import OrderedDict
import time
from pathlib import Path
import struct

def analyze_local_requests(folder):
    folder=Path(folder);raw=(folder/'events.bin').read_bytes()
    if len(raw)%128:raise ValueError('preparation ring has incomplete logical record')
    active={};requests=[]
    for words in struct.iter_unpack('<32I',raw):
        if words[16]!=words[0]+1 or any(words[k]!=words[k+16] for k in (1,2,3,4,5,7)):
            raise ValueError('preparation ring commit/identity mismatch')
        values=words[8:16]+words[24:32];kind=words[1];resource=values[0]
        if kind==1:
            request=dict(inputs_seen=True,resource=resource,tree=values[3],cost_object=values[12],
                         start_polygon=values[4],goal_polygon=values[5])
            active[resource]=request;requests.append(request)
        elif kind==2 and resource in active:
            request=active[resource]
            if (request['tree'],request['cost_object'],request['start_polygon'],request['goal_polygon'])!=(values[1],values[13],values[5],values[6]):
                raise ValueError('preparation request/ready identity changed')
            if not 0<=values[5]<values[2] or not 0<=values[6]<values[2]:raise ValueError('preparation polygon bounds')
            request['selected_geometry']=dict(polygon_count=values[2],polygon_array=values[3],neighbor_array=values[4])
        elif kind==7:active.pop(resource,None)
    (folder/'REQUESTS.json').write_text(json.dumps(requests,indent=2),encoding='utf-8')
    return requests


DISCOVERY_SCHEMA = 'BF2OE_AI_DISCOVERY_V1'
STATUS_WRITE_ATTEMPTS = 3
STATUS_RETRY_DELAYS = (0.01, 0.03)


def waiting_progress(session, lane, config, now=None):
    """Only this live session's fresh installed observer may extend READY wait."""
    try:
        with (Path(session)/lane/'PREPARATION_WAIT.json').open('rb') as stream:
            raw=stream.read(32769)
        if len(raw)>32768:return None
        value=json.loads(raw)
        if not isinstance(value,dict) or not isinstance(config,dict):return None
        age=(time.monotonic() if now is None else now)-value['heartbeat_monotonic']
        if (value.get('schema')!=DISCOVERY_SCHEMA or value.get('lane')!=lane or
                value.get('pid')!=config['pid'] or value.get('creation_ticks')!=config['creation_ticks'] or
                value.get('native_lifecycle')!=config['native_lifecycle'] or
                value.get('phase')!='waiting-for-requests' or value.get('observer_running') is not True or
                not math.isfinite(age) or not 0<=age<=5):return None
        return value
    except (OSError,ValueError,KeyError,TypeError):return None


class Discovery:
    """One resident read-only preparation: bounded pairs/maps, no worker jobs."""
    def __init__(self,lane,session,out,config,publisher,decoder,save,window_seconds,max_maps,
                 *,capture_only=False,max_wait_seconds=30,sample_limit=2):
        if lane not in ('local','cluster'):raise ValueError('discovery lane')
        if type(capture_only) is not bool:raise ValueError('capture-only mode must be boolean')
        if capture_only and (not math.isfinite(max_wait_seconds) or not 1<=max_wait_seconds<=120 or
                             type(sample_limit) is not int or not 1<=sample_limit<=2):
            raise ValueError('capture-only deadline/sample bound')
        self.lane=lane;self.session=Path(session);self.out=Path(out)
        self.config=config;self.publisher=publisher;self.decoder=decoder;self.save=save
        self.window_seconds=window_seconds;self.max_maps=max_maps
        self.capture_only=capture_only;self.max_wait_seconds=float(max_wait_seconds);self.sample_limit=sample_limit
        self.limit=min(decoder.CAPACITY//2,256) if capture_only else decoder.CAPACITY//2
        self.active=OrderedDict();self.requests=OrderedDict();self.samples=OrderedDict();self.ring={}
        self.inputs_seen=0;self.ready_pairs=0;self.evicted_inputs=0
        self.event_kinds={'1':0,'2':0,'7':0,'8':0,'other':0}
        self.started=time.monotonic();self.last_write=None;self.next_retry_at=0
        self.status_write_failures=0;self.status_write_retries=0
        self.status_write_error=None;self.status_write_last_error=None
        self.installed=False;self.installed_at=None;self.first_ready_at=None;self.stop_requested=False;self.stop_started=None
        self.native_observer=None
        self.cancelled=False;self.stop_reason=None;self.phase='starting-observer'
        self.publish(force=True)

    def _reason(self):
        if not self.capture_only:
            return 'Waiting for observed input/ready pairs; zero counter may also mean the lane seam has not fired.'
        if self.stop_reason=='deadline':return 'Capture-only discovery deadline expired.'
        if self.stop_reason=='sample_limit':return 'Capture-only fresh ready sample limit reached.'
        if self.stop_reason=='cancelled':return 'Capture-only discovery cancelled by the session STOP marker.'
        return 'Capture-only waiting for fresh request/ready pairs (%d/%d).' % (len(self.samples),self.sample_limit)

    def publish(self,*,running=True,force=False):
        now=time.monotonic()
        if not force:
            if self.status_write_error is not None and now<self.next_retry_at:return
            if self.status_write_error is None and self.last_write is not None and now-self.last_write<1:return
        path=self.out/'PREPARATION_WAIT.json'
        for attempt in range(STATUS_WRITE_ATTEMPTS):
            if attempt:
                self.status_write_retries+=1
                time.sleep(STATUS_RETRY_DELAYS[attempt-1])
                now=time.monotonic()
            # This is best-effort observer telemetry.  A failed write is
            # remembered in memory and retried on a bounded backoff; it must
            # not mask ring/identity/ownership failures in the compute path.
            value=dict(schema=DISCOVERY_SCHEMA,lane=self.lane,
                pid=self.config['pid'],creation_ticks=self.config['creation_ticks'],
                native_lifecycle=self.config['native_lifecycle'],phase=self.phase,
                observer_running=running,heartbeat_monotonic=now,elapsed_seconds=now-self.started,
                native_observer=self.native_observer,
                observer_counter=self.ring.get('counter_extended',0),inputs_seen=self.inputs_seen,
                ready_pairs=self.ready_pairs,matched_maps=len(self.requests),
                retained_inputs=len(self.active),evicted_inputs=self.evicted_inputs,
                missed_events=self.ring.get('logical_missed',0),
                observed_events=sum(self.event_kinds.values()),event_kinds=dict(self.event_kinds),
                status_write_failures=self.status_write_failures,
                status_write_retries=self.status_write_retries,
                status_write_error=self.status_write_last_error,status_write_error_active=False,
                reason=self._reason())
            try:
                self.save(path,value)
            except OSError as exc:
                self.status_write_failures+=1
                self.status_write_error=f'{type(exc).__name__}: {exc}'[:512]
                self.status_write_last_error=self.status_write_error
                self.next_retry_at=time.monotonic()+min(.5,.05*2**min(self.status_write_failures-1,4))
                continue
            self.status_write_error=None
            self.next_retry_at=0
            self.last_write=now
            return

    def process(self,events):
        for e in events:
            resource=e['w0'];kind=e['kind']
            kind_key=str(kind) if str(kind) in ('1','2','7','8') else 'other'
            self.event_kinds[kind_key]+=1
            if kind==1:
                self.inputs_seen+=1
                if self.lane=='local':
                    r=dict(inputs_seen=True,resource=resource,tree=e['w3'],cost_object=e['w12'],
                        start_polygon=e['w4'],goal_polygon=e['w5'])
                else:
                    r=dict(resource=resource,graph=e['w3'],tree=e['w12'],selector=e['w14'])
                if self.capture_only:r['request_event']={k:v for k,v in e.items() if k!='raw'}
                self.active[resource]=r;self.active.move_to_end(resource)
                if len(self.active)>self.limit:self.active.popitem(last=False);self.evicted_inputs+=1
            elif kind==2 and resource in self.active:
                r=self.active[resource]
                if self.lane=='local':
                    if (r['tree'],r['cost_object'],r['start_polygon'],r['goal_polygon'])!=(e['w1'],e['w13'],e['w5'],e['w6']):
                        raise ValueError('preparation request/ready identity changed')
                    if not 0<=e['w5']<e['w2'] or not 0<=e['w6']<e['w2']:raise ValueError('preparation polygon bounds')
                    r['selected_geometry']=dict(polygon_count=e['w2'],polygon_array=e['w3'],neighbor_array=e['w4'])
                    if self.capture_only:r['ready_event']={k:v for k,v in e.items() if k!='raw'}
                    key=(r['tree'],r['cost_object'])
                else:
                    if (r['graph'],r['selector'])!=(e['w1'],e['w10']):raise ValueError('cluster preparation request/ready identity changed')
                    key=(r['graph'],r['selector']&65535)
                    r['ready_event']={k:v for k,v in e.items() if k!='raw'}
                self.ready_pairs+=1
                if not self.capture_only and self.first_ready_at is None:
                    self.first_ready_at=time.monotonic()
                if self.capture_only:
                    identity=((r['tree'],r['cost_object']) if self.lane=='local' else
                              (r['tree'],r['graph'],r['selector']))
                    if identity not in self.samples and len(self.samples)<self.sample_limit:
                        sample=dict(schema='BF2OE_AI_CAPTURE_SAMPLE_V1',lane=self.lane,
                            pid=self.config['pid'],creation_ticks=self.config['creation_ticks'],
                            resource=resource,request_event=dict(r['request_event']),
                            ready_event=dict(r['ready_event']))
                        if self.lane=='local':
                            sample.update(tree=r['tree'],cost_object=r['cost_object'],
                                selected_geometry=dict(r['selected_geometry']))
                        else:
                            sample.update(tree=r['tree'],graph=r['graph'],selector=r['selector'])
                        self.samples[identity]=sample
                if key in self.requests or len(self.requests)<self.max_maps:self.requests[key]=dict(r)
            elif kind==7:self.active.pop(resource,None)

    def observe(self,reader,base,header):
        self.cancelled=(self.session/'STOP').exists()
        header_valid=header is not None and len(header)>=0x54 and header[:8]==b'BF2HSP01'
        # Reuse the owner's existing header read. These independently sampled
        # raw fields explain a zero-event wait; they do not prove bridge dispatch
        # health and never control preparation, STOP or allocation lifetime.
        self.native_observer=({name:struct.unpack_from('<I',header,offset)[0]
            for name,offset in (('log_active',0x0c),('raw_counter',0x10),
                ('owner_state',0x1c),('installation_state',0x44),('publisher_pin',0x48),
                ('stop_requested',0x4c),('logger_quiescent',0x50))} if header_valid else None)
        self.installed=(header_valid and
            struct.unpack_from('<I',header,28)[0]==1 and struct.unpack_from('<I',header,0x44)[0]==2)
        if self.installed and self.installed_at is None:self.installed_at=time.monotonic()
        if self.installed and not self.stop_requested:
            prior=self.ring.get('logical_missed',0)
            events=self.decoder.drain(reader,base,self.ring)
            if self.ring.get('logical_missed',0)!=prior:self.active.clear()
            self.process(events)
        now=time.monotonic()
        if self.capture_only:
            if self.cancelled:self.stop_reason='cancelled'
            elif self.installed_at is not None and len(self.samples)>=self.sample_limit:self.stop_reason='sample_limit'
            elif self.installed_at is not None and now-self.installed_at>=self.max_wait_seconds:self.stop_reason='deadline'
            should_stop=self.stop_reason is not None
        else:
            # Menu/loading time must not consume the window for discovering
            # other contexts after the first usable request arrives.
            should_stop=self.cancelled or (bool(self.requests) and self.first_ready_at is not None and
                now-self.first_ready_at>=self.window_seconds)
        self.phase=('stopping-observer' if should_stop else
                    'waiting-for-requests' if self.installed else 'starting-observer')
        self.publish()
        return self.installed and should_stop and not self.stop_requested

    def stopped(self):
        self.stop_requested=True;self.stop_started=time.monotonic()
        self.phase='stopping-observer';self.publish(force=True)

    def finish(self,*,clean):
        found=bool(self.samples) if self.capture_only else bool(self.requests)
        self.phase='cancelled' if self.cancelled and clean else 'discovered' if found and clean else 'failed'
        self.publish(running=False,force=True)
        if self.status_write_error is not None:
            try:
                print('PREPARATION_WAIT status remained unavailable after %d failed writes: %s' %
                    (self.status_write_failures,self.status_write_error),flush=True)
            except OSError:
                pass


def snapshot_specs(lane,samples,pid,creation_ticks,limit=2):
    """Build snapshot specs only from this process instance's committed request/ready pairs."""
    if lane not in ('local','cluster') or type(limit) is not int or not 1<=limit<=2:
        raise ValueError('capture-only spec bound')
    if not isinstance(samples,(list,tuple)) or len(samples)>limit:
        raise ValueError('capture-only sample count bound')
    def word(value,name,nonzero=False):
        if type(value) is not int or value<0 or value>0xffffffff or (nonzero and value==0):
            raise ValueError(name+' is not a valid x86 value')
        return value
    specs=[];seen=set()
    for sample in samples:
        if (sample.get('schema')!='BF2OE_AI_CAPTURE_SAMPLE_V1' or sample.get('lane')!=lane or
                sample.get('pid')!=pid or sample.get('creation_ticks')!=creation_ticks):
            raise ValueError('capture sample process/lane identity mismatch')
        request=sample.get('request_event');ready=sample.get('ready_event')
        if not isinstance(request,dict) or not isinstance(ready,dict):raise ValueError('capture sample events missing')
        if (request.get('kind')!=1 or ready.get('kind')!=2 or request.get('w0')!=sample.get('resource') or
                ready.get('w0')!=sample.get('resource') or
                type(request.get('sequence_extended')) is not int or
                type(ready.get('sequence_extended')) is not int or
                request['sequence_extended']>=ready['sequence_extended']):
            raise ValueError('capture sample request/ready commit identity mismatch')
        if lane=='local':
            tree=word(sample.get('tree'),'tree',True);cost=word(sample.get('cost_object'),'cost object',True)
            geometry=sample.get('selected_geometry')
            if not isinstance(geometry,dict) or request.get('w3')!=tree or request.get('w12')!=cost:
                raise ValueError('local capture request identity mismatch')
            if ready.get('w1')!=tree or ready.get('w13')!=cost or ready.get('w5')!=request.get('w4') or ready.get('w6')!=request.get('w5'):
                raise ValueError('local capture ready identity mismatch')
            count=word(geometry.get('polygon_count'),'polygon count',True)
            polygon=word(geometry.get('polygon_array'),'polygon array',True)
            neighbor=word(geometry.get('neighbor_array'),'neighbor array',True)
            if (ready.get('w2'),ready.get('w3'),ready.get('w4'))!=(count,polygon,neighbor):
                raise ValueError('local capture geometry is not from ready event')
            identity=(tree,cost);spec=(tree,count,polygon,neighbor,cost)
        else:
            tree=word(sample.get('tree'),'tree',True);graph=word(sample.get('graph'),'graph',True)
            selector=word(sample.get('selector'),'selector')
            if request.get('w12')!=tree or request.get('w3')!=graph or request.get('w14')!=selector:
                raise ValueError('cluster capture request identity mismatch')
            if ready.get('w1')!=graph or ready.get('w10')!=selector:
                raise ValueError('cluster capture ready identity mismatch')
            cluster_count=word(ready.get('w2'),'cluster count',True)
            cluster_ptr=word(ready.get('w3'),'cluster pointer',True)
            portal_count=word(ready.get('w4'),'portal count',True)
            portal_ptr=word(ready.get('w5'),'portal pointer',True)
            identity=(tree,graph,selector&0xffff)
            spec=(tree,graph,selector&0xffff,cluster_count,cluster_ptr,portal_count,portal_ptr,0)
        if identity not in seen:
            seen.add(identity);specs.append(spec)
    return specs


def capture_only_record(discovery,pid,creation_ticks,snapshot=None):
    samples=list(discovery.samples.values())
    if discovery.config.get('pid')!=pid or discovery.config.get('creation_ticks')!=creation_ticks:
        raise ValueError('capture-only discovery process identity mismatch')
    if snapshot is not None:
        if (snapshot.get('pid'),snapshot.get('creation_ticks'))!=(pid,creation_ticks):
            raise ValueError('capture-only snapshot process identity mismatch')
        if snapshot.get('threads_resumed') is not True:
            raise ValueError('capture-only snapshot did not confirm thread resume')
        maps=snapshot.get('maps')
        if not isinstance(maps,list) or len(maps)!=len(samples):
            raise ValueError('capture-only snapshot context count mismatch')
        for sample,row in zip(samples,maps):
            if discovery.lane=='local':
                expected=(sample['tree'],sample['cost_object'])
                actual=(row.get('tree'),row.get('cost_object'))
            else:
                expected=(sample['tree'],sample['graph'],sample['selector']&0xffff)
                actual=(row.get('tree'),row.get('graph'),row.get('selector'))
            if actual!=expected:raise ValueError('capture-only snapshot context identity mismatch')
    status=('captured' if snapshot is not None and len(samples)>=discovery.sample_limit else
            'partial' if snapshot is not None else 'no_ready_contexts')
    return dict(schema='BF2OE_AI_CAPTURE_ONLY_V1',status=status,lane=discovery.lane,
        pid=pid,creation_ticks=creation_ticks,sample_count=len(samples),sample_limit=discovery.sample_limit,
        max_wait_seconds=discovery.max_wait_seconds,stop_reason=discovery.stop_reason,
        snapshot_completed=snapshot is not None,threads_resumed=(snapshot.get('threads_resumed') if snapshot else None),
        workers_started=0,publish_calls=0,adopted_results=0,
        scope='static bridge event capture and bounded owned snapshot only; no worker tasks or result publication')
