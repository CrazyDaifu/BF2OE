"""Observe live request ownership and dispatch owned shadow jobs only."""
from collections import Counter
import struct
import importlib.util
from pathlib import Path
HERE=Path(__file__).resolve().parent
def _load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
config_owned=_load('_local_material_config_owned',HERE.parent/'ai-path-expanded-20261023/config_owned.py')
material=_load('_local_material_controller_helpers',HERE/'material.py')


retirement_event=_load('_local_retirement_event',HERE.parent/'ai-path-expanded-20261023/retirement_event.py')

class Tracker:
    def __init__(self,maps,module_base,config_reader=None):
        self.maps=maps;self.module_base=module_base
        self.config_reader=config_reader
        self.active={};self.requests={};self.events=[];self.replies=[]
        self.counters=Counter();self.next_batch=1;self.batches={}

    def process(self,events,submit,now):
        groups={}
        for e in events:
            self.events.append({k:v for k,v in e.items() if k!='raw'})
            k=e['kind'];resource=e['w0']
            if k==1:
                if resource in self.active:self.counters['new_input_before_clear']+=1
                rid=e['sequence_extended']
                r=dict(request_id=rid,generation=rid,resource=resource,owner=e['w1'],input=e['sequence'],
                    input_event={key:value for key,value in e.items() if key!='raw'},
                    tree=e['w3'],cost_object=e['w12'],start=e['w4'],goal=e['w5'],
                    xyz_bits=[e[f'w{x}'] for x in range(6,12)],
                    config2c=e['w13'],config30=e['w14'],flag34=e['w15'],slope_mode=1)
                self.active[resource]=r;self.requests[rid]=r
            elif k==2:
                r=self.active.get(resource)
                if r is None:self.counters['ready_without_input']+=1;continue
                r['ready_event']={key:value for key,value in e.items() if key!='raw'}
                key=(r['tree'],r['cost_object']);m=self.maps.get(key)
                reason=self._compatible(r,e,m)
                if reason:
                    r['not_dispatched']=reason;self.counters[reason]+=1;continue
                r['map_generation']=m['generation'];groups.setdefault(key,[]).append(r)
            elif k in (3,5,6,7):
                r=self.active.get(resource)
                if r is None:continue
                record={key:value for key,value in e.items() if key!='raw'}
                if k==3:r.setdefault('first_advance',record)
                elif k==5:r.setdefault('consume',record)
                elif k==6 and e['w11']==self.module_base+0xb2f02:r['canceled']=record
                elif k==7:
                    r['retired']=record
                    if retirement_event.matches(r,e):
                        r['retirement_evidence']=dict(kind=7,request_id=r['request_id'],generation=r['generation'],
                            resource=resource,owner=e['w10'],sequence=e['sequence_extended'])
                    retired_ids=getattr(self,'retired_ids',None)
                    if retired_ids is not None:retired_ids.append(r['request_id'])
                    self.active.pop(resource,None)
        for key,requests in groups.items():
            # A same-poll cancellation may already have retired a request.
            pending=[r for r in requests if self.active.get(r['resource']) is r and not r.get('canceled') and not r.get('retired')]
            self.counters['retired_before_enqueue']+=len(requests)-len(pending)
            if not pending:continue
            batch=self.next_batch;self.next_batch+=1
            jobs=[{k:r[k] for k in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode')} for r in pending]
            for job,r in zip(jobs,pending):
                job['alternate_goals']=r['alternate_goals'];job['allowed_regions']=r['allowed_regions']
                job['material_overrides']=[dict(p) for p in r['material_overrides']]
            stamp=now()
            if submit(key,batch,jobs):
                self.batches[batch]=dict(key=list(key),requests=[r['request_id'] for r in pending],submitted=stamp)
                for r in pending:r['batch_id']=batch;r['submitted']=stamp
                self.counters['dispatched']+=len(pending)
                self.counters['material_override_jobs']+=sum(bool(r['material_overrides']) for r in pending)
                self.counters['material_override_polygons']+=sum(len(r['material_overrides']) for r in pending)
            else:
                self.counters['queue_full_dropped']+=len(pending)
                for r in pending:r['not_dispatched']='queue_full'

    def _compatible(self,r,e,m):
        if m is None:return 'unprepared_map_or_cost'
        entry=m['entry']
        if (r['tree'],r['start'],r['goal'],r['cost_object'])!=(e['w1'],e['w5'],e['w6'],e['w13']):return 'ready_identity_changed'
        if (e['w2'],e['w3'],e['w4'])!=(entry['counts']['polygons'],entry['polygon_array'],entry['neighbor_array']):return 'map_descriptor_changed'
        try:overrides=material.from_ready(r,e,m)
        except material.MaterialError as exc:return str(exc)
        snapshots=r.setdefault('configuration_snapshots',{})
        for field,pointer,kind in (('alternate_goals',r['config2c'],'alt'),('allowed_regions',r['config30'],'region')):
            try:
                if field not in snapshots:
                    if pointer and self.config_reader is None:return 'configuration_snapshot_unavailable'
                    snapshots[field]=config_owned.capture(self.config_reader,pointer,kind)
                snapshot=snapshots[field]
                if snapshot['tree_pointer']!=pointer or snapshot['size']!=len(snapshot['keys']):return 'configuration_snapshot_identity'
                r[field]=snapshot['keys']
            except (ValueError,OSError,RuntimeError) as exc:
                r['configuration_capture_error']=str(exc);return 'configuration_snapshot_unavailable'
        r['material_overrides']=overrides
        return None

    def receive(self,key,envelope):
        result=envelope['result'];batch=result.get('batch_id')
        if result.get('error'):raise ValueError(f'worker error: {result}')
        if batch not in self.batches:raise ValueError('unknown response batch')
        record=self.batches[batch]
        if record['key']!=list(key):raise ValueError('batch map mismatch')
        if result['graph_generation']!=self.maps[key]['generation']:raise ValueError('response graph mismatch')
        if [r['request_id'] for r in result['results']]!=record['requests']:raise ValueError('batch request echo mismatch')
        for answer in result['results']:
            r=self.requests[answer['request_id']]
            geometry=self.maps[key]
            echoed=material.canonical(answer.get('material_overrides'),r['start'],r['goal'],geometry['rows'],len(geometry['cost_bits']))
            if echoed!=r['material_overrides']:raise ValueError('request material_overrides echo mismatch')
            for field in ('generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode','alternate_goals','allowed_regions','material_overrides'):
                if field not in answer:raise ValueError(f'request {field} echo missing')
                if answer[field]!=r[field]:raise ValueError(f'request {field} echo mismatch')
            active=self.active.get(r['resource']) is r and not r.get('canceled') and not r.get('retired')
            r['reply']=answer;r['received']=envelope['received'];r['active_when_host_processed']=active
            self.replies.append(dict(request_id=r['request_id'],batch_id=batch,active_when_host_processed=active,
                received=envelope['received'],result=answer))
            self.counters['replies']+=1
            if not active:self.counters['inactive_when_host_processed']+=1

    def summary(self,hz):
        received_lead=[];compute_lead=[];roundtrip=[];same_aux_receipts=0;same_aux_compute=0
        for r in self.requests.values():
            if r.get('received') and r.get('submitted'):
                roundtrip.append((r['received']['host_ns']-r['submitted']['host_ns'])/1000)
            target=r.get('first_advance')
            if target and r.get('received'):
                stamp=r['received']
                if stamp['aux']==target['aux']:
                    same_aux_receipts+=1;received_lead.append((target['tsc']-stamp['tsc'])*1e6/hz)
                answer=r['reply']
                if answer.get('finished_aux')==target['aux']:
                    same_aux_compute+=1;compute_lead.append((target['tsc']-answer['finished_tsc'])*1e6/hz)
        def stats(a):
            if not a:return dict(count=0)
            a=sorted(a)
            return dict(count=len(a),before_first_advance=sum(x>0 for x in a),median_us=a[len(a)//2],min_us=a[0],max_us=a[-1])
        latency=sorted(roundtrip)
        latency_stats=dict(count=0) if not latency else dict(count=len(latency),median_us=latency[len(latency)//2],
            p95_us=latency[int((len(latency)-1)*.95)],max_us=latency[-1])
        return dict(counters=dict(self.counters),requests_seen=len(self.requests),batches=len(self.batches),
            same_aux_received_lead=stats(received_lead),same_aux_compute_lead=stats(compute_lead),
            host_submit_to_full_reply=latency_stats,
            limitations=['Only same-AUX RDTSCP comparisons; cross-AUX excluded.',
                'active_when_host_processed is a host observation, not a native lifetime pin.',
                'Owned initial map and endpoint checks are not full live material/config epoch.',
                'External found/finite negative-goal results are subject to original-owner adoption and matched release; this tracker alone is not adoption evidence.'])
