"""Explicit loaded-map product entry. Merely creating/importing this file is inert.

No fixture qualification runs at product startup. Verify_Package remains the
separate development entry. No automatic map transition/reload safety claim.
"""
from pathlib import Path
import argparse
import json
import os
import queue
import sys
import threading
import time
import traceback

HERE=Path(__file__).resolve().parent
if str(HERE) not in sys.path:sys.path.insert(0,str(HERE))
from product_preparation import waiting_progress


def request_stop(session, *, pid, creation_ticks):
    """Request cooperative STOP only; never unmap, release, kill, or erase debt."""
    session=Path(session).resolve()
    config=json.loads((session/'SESSION.json').read_text(encoding='utf-8'))
    if (config.get('pid') != pid or str(config.get('creation_ticks')) != str(creation_ticks)
            or config.get('service_mode') is not True or config.get('resident') is not True):
        raise ValueError('STOP session PID/creation/product mode mismatch')
    try:
        with (session/'STOP').open('x',encoding='ascii') as file:
            file.write('explicit product STOP\n')
            file.flush();os.fsync(file.fileno())
    except FileExistsError:
        pass
    return dict(requested=True,retirement_confirmed=False,
                instruction='wait for both owner restored/freed and lane/worker exits before leaving or reloading map')


def start_service(*, pid, creation_ticks, session, native_event, host_identity=None,
                  controller_affinity=None, native_lifecycle=None, failure_callback=None,cleanup_callback=None):
    if not isinstance(native_event,dict) or native_event.get('type')!='map_ready':
        raise ValueError('start requires an exact native AIL2 MapReady event')
    if (native_event.get('abi')!=2 or native_event.get('pid')!=pid or
            native_event.get('creation_ticks')!=creation_ticks or
            type(native_event.get('generation')) is not int):
        raise ValueError('MapReady AIL2 identity/generation mismatch')
    for field in ('module_token','session_nonce','lease_id'):
        value=native_event.get(field)
        if (not isinstance(value,dict) or set(value)!= {'low','high'} or
                any(type(value[k]) is not int or not 0<=value[k]<=0xffffffff for k in ('low','high')) or
                (value['low']==0 and value['high']==0)):
            raise ValueError('MapReady AIL2 '+field+' is missing or invalid')
    if not isinstance(native_event.get('native_receipt'),str) or not native_event['native_receipt']:
        raise ValueError('MapReady requires the native completion receipt')
    if type(pid) is not int or pid <= 0 or type(creation_ticks) is not int or creation_ticks <= 0:
        raise ValueError('exact positive PID and FILETIME creation identity required')
    if (not isinstance(host_identity,dict) or set(host_identity)!={'pid','creation_ticks'}
            or type(host_identity['pid']) is not int or not 0<host_identity['pid']<=0xffffffff
            or host_identity['pid']==os.getpid()
            or type(host_identity['creation_ticks']) is not int
            or not 0<host_identity['creation_ticks']<=0xffffffffffffffff):
        raise ValueError('exact process PID/FILETIME identity required')
    if native_lifecycle is None or native_lifecycle.session is None or native_lifecycle.lease is None:
        raise RuntimeError('actual authenticated native AIL2 lease is required')
    # Lazy imports: source preparation/offline inspection does not load native
    # DLLs, open game processes, discover targets, or start any component.
    from product_live_adapter import ProductAdapter
    from product_binding_identity import LIVE_BINDING_SHA256
    from product_validation_mode import require_runtime_mode
    from process_guard import ProcessGuard
    import run
    session=Path(session).resolve()
    if session.exists():
        raise FileExistsError('use a new session directory; retained evidence is never overwritten')
    state_root=session.parent/'recovery'/f'{pid}_{creation_ticks}'
    if session.with_name(session.name+'.stop-request').exists():
        raise RuntimeError('pending start cancelled before admission; no allocation performed')
    host=ProcessGuard(**host_identity)
    primary_error=None
    try:
        native_lifecycle.begin_preflight()
        with ProductAdapter(HERE/'live_binding.json',trusted_digest=LIVE_BINDING_SHA256,
                pid=pid,creation_ticks=creation_ticks,recovery_root=state_root,
                mode_guard=require_runtime_mode) as adapter:
            adapter.native_lifecycle = native_lifecycle
            # Independently observed target identity must agree before allocation.
            config=run.preflight(pid)
            if not host.alive():raise RuntimeError('original Host exited during read-only preflight')
            if session.with_name(session.name+'.stop-request').exists():
                raise RuntimeError('pending start cancelled after read-only preflight; no allocation performed')
            if config['pid'] != pid or config['creation_ticks'] != creation_ticks:
                raise ValueError('preflight PID/creation changed')
            config.update(service_mode=True,resident=True,seconds=0,host_identity=host.identity(),
                          identity=run.identity(development=False),native_lifecycle_abi=2,
                          native_generation=native_event['generation'],
                          native_module_token=native_event['module_token'],
                          native_session_nonce=native_event['session_nonce'],
                          native_lease_id=native_event['lease_id'],
                          native_receipt=native_event.get('native_receipt'),
                          native_command_pipe=native_lifecycle.pipe_name,
                          native_lifecycle=dict(session=list(native_lifecycle.session),lease=list(native_lifecycle.lease)),
                          controller_affinity=controller_affinity)
            return run.execute(session,config,product_adapter=adapter,host_guard=host,native_lifecycle=native_lifecycle,
                               failure_callback=failure_callback)
    except BaseException as exc:
        primary_error=exc
        if failure_callback is not None:
            try:failure_callback(traceback.format_exc())
            except Exception:exc.diagnostic_write_error=traceback.format_exc()
        raise
    finally:
        try:
            native_lifecycle.end_preflight()
        except BaseException:
            cleanup=traceback.format_exc()
            if cleanup_callback is not None:
                try:cleanup_callback(cleanup)
                except Exception:
                    if primary_error is not None:primary_error.diagnostic_write_error=traceback.format_exc()
            if primary_error is None:raise
        finally:host.close()


def _write_watch_state(path, sequence, pid, creation_ticks, state, controller, affinity,
                      session=None, generation=None, first_stderr=None, debt=False, retryable=False,
                      activity=None, first_exception=None, stop_provenance=None,
                      generation_error=None, cleanup_error=None, pipe_error=None,record_write_error=None,
                      _previous=None):
    path=Path(path)
    disk_prior=None;read_error=None
    try:
        if path.exists():disk_prior=json.loads(path.read_text(encoding='utf-8-sig'))
    except OSError as exc:read_error=type(exc).__name__+': '+str(exc)
    for prior in (disk_prior,_previous):
        if prior is None:continue
        if (prior.get('schema')!='BF2OE_AI_SERVICE_WATCHER_V2' or prior.get('pid')!=pid or
                prior.get('creation_ticks')!=creation_ticks):
            raise ValueError('refusing to replace watcher state for a different PID/creation identity')
    prior=_previous if _previous is not None else disk_prior
    if prior is not None:
        previous=prior.get('first_stderr')
        if isinstance(previous,str) and previous.strip():
            first_stderr=previous
        elif not isinstance(first_stderr,str) or not first_stderr.strip():
            first_stderr=None
        previous_exception=prior.get('first_exception')
        if isinstance(previous_exception,str) and previous_exception.strip():
            first_exception=previous_exception
        elif not isinstance(first_exception,str) or not first_exception.strip():
            first_exception=None
        previous_stop=prior.get('stop_provenance')
        if stop_provenance is None and isinstance(previous_stop,dict):
            stop_provenance=previous_stop
    value=dict(schema='BF2OE_AI_SERVICE_WATCHER_V2',sequence=sequence,pid=pid,
        creation_ticks=creation_ticks,state=state,controller=controller,affinity=affinity,
        session=str(session) if session else None,generation=generation,first_stderr=first_stderr,
        first_exception=first_exception,stop_provenance=stop_provenance,
        generation_error=generation_error,cleanup_error=cleanup_error,pipe_error=pipe_error,
        record_write_error=record_write_error,watcher_write_error=read_error,
        target_resource_debt=bool(debt),retryable=bool(retryable),
        native_adapter='named-pipe-v2-contract-only',activity=activity,
        updated_utc=time.strftime('%Y-%m-%dT%H:%M:%SZ',time.gmtime()))
    if read_error is not None:return value  # do not replace an unreadable prior file
    try:
        temporary=path.with_suffix(path.suffix+'.tmp')
        temporary.write_text(json.dumps(value,ensure_ascii=False,sort_keys=True,indent=2)+'\n',encoding='utf-8')
        os.replace(temporary,path)
    except OSError as exc:value['watcher_write_error']=type(exc).__name__+': '+str(exc)
    return value


def _record_generation_error(session, pid, creation_ticks, generation, exception, *, cleanup=False):
    # A sibling record also works when admission failed before SESSION.json.
    # Keep the primary failure durable before entering potentially blocking cleanup.
    session=Path(session)
    path=session.with_name(session.name+('.cleanup-error.json' if cleanup else '.failure.json'))
    value=dict(schema='BF2OE_AI_GENERATION_ERROR_V1',pid=pid,creation_ticks=creation_ticks,
        generation=generation,session=str(session),phase='cleanup' if cleanup else 'execution',
        exception=exception,updated_utc=time.strftime('%Y-%m-%dT%H:%M:%SZ',time.gmtime()))
    try:
        session.parent.mkdir(parents=True,exist_ok=True)
        temporary=path.with_suffix(path.suffix+'.tmp')
        with temporary.open('w',encoding='utf-8') as file:
            json.dump(value,file,ensure_ascii=False,sort_keys=True,indent=2)
            file.write('\n');file.flush();os.fsync(file.fileno())
        os.replace(temporary,path)
    except OSError as exc:
        # Diagnostics must not replace the execution failure or skip cleanup.
        value['record_write_error']=type(exc).__name__+': '+str(exc)
    return value


def _retirement_proved(session,pid,creation_ticks):
    session=Path(session)
    try:summary=json.loads((session/'SUMMARY.json').read_text(encoding='utf-8-sig'))
    except (OSError,json.JSONDecodeError):return False
    restored=summary.get('restore_free');exits=summary.get('child_exit_codes')
    if not isinstance(restored,dict) or any(restored.get(x) is not True for x in ('local','cluster')):return False
    if not isinstance(exits,dict) or any(exits.get(x)!=0 for x in ('local','cluster')):return False
    for lane in ('local','cluster'):
        folder=session/lane
        try:
            capture=json.loads((folder/('capture' if lane=='local' else 'formal')/'CAPTURE.json').read_text(encoding='utf-8-sig'))
            done=json.loads((folder/'DONE.json').read_text(encoding='utf-8-sig'))
            worker=json.loads((folder/'WORKER_EXIT.json').read_text(encoding='utf-8-sig'))
        except (OSError,json.JSONDecodeError):return False
        if (capture.get('pid')!=pid or capture.get('creation_ticks')!=creation_ticks or
            capture.get('restored') is not True or capture.get('freed') is not True or
            capture.get('static_dispatch_inactive') is not True or capture.get('mapping_unmapped') is not True or
            done.get('passed') is not True):return False
        codes=worker.get('exit_codes');errors=worker.get('errors')
        if not isinstance(codes,list) or not codes or any(x!=0 for x in codes) or errors!=[]:return False
    return True


def _activity_snapshot(session):
    """Compact real service progress, separate from native retirement proof."""
    if not session:return None
    path=Path(session)/'telemetry'/'AI_MONITOR.json'
    try:value=json.loads(path.read_text(encoding='utf-8-sig'))
    except (OSError,json.JSONDecodeError):value={'state':'preparing','lanes':{}}
    try:config=json.loads((Path(session)/'SESSION.json').read_text(encoding='utf-8-sig'))
    except (OSError,json.JSONDecodeError):config={}
    result={'state':value.get('state'),'lanes':{}}
    lanes=value.get('lanes')
    if not isinstance(lanes,dict):
        result['stage']=_activity_stage(result)
        return result
    for name in ('local','cluster'):
        lane=lanes.get(name)
        if not isinstance(lane,dict):lane={}
        counters=lane.get('counters') if isinstance(lane.get('counters'),dict) else {}
        workers=lane.get('workers') if isinstance(lane.get('workers'),dict) else {}
        result['lanes'][name]={k:counters.get(k) for k in
            ('requestsObserved','dispatched','replies','published','successAdopted','successReleased','terminalAdopted',
             'terminalConsumed','terminalReleased','nativeSearchBypassed','nativeFallbackReturned',
             'nativeRetiredUnused','inactiveBeforePublish','proofRejected','planRejected','notAdopted')}
        result['lanes'][name]['rejections']=lane.get('rejections') if isinstance(lane.get('rejections'),dict) else {}
        result['lanes'][name]['timingUs']=lane.get('timingUs') if isinstance(lane.get('timingUs'),dict) else {}
        result['lanes'][name]['workerThreads']={'configured':workers.get('configuredThreads'),
            'live':workers.get('liveThreads'),'pendingBatches':workers.get('pendingBatches')}
        processes=workers.get('processes')
        if isinstance(processes,list):
            result['lanes'][name]['workerProcesses']=processes
            batches={}
            for source in ('sentBatches','completedBatches'):
                values=[row.get(source) if isinstance(row,dict) else None for row in processes]
                batches[source]=sum(values) if all(type(v) is int and v>=0 for v in values) else None
            result['lanes'][name]['workerBatches']=batches
        discovery=waiting_progress(session,name,config)
        if discovery is not None:
            result['lanes'][name]['preparation']=discovery
            if result['state']=='preparing':result['state']='waiting-for-requests'
        try:ready=json.loads((Path(session)/name/'READY.json').read_text(encoding='utf-8-sig'))
        except (OSError,json.JSONDecodeError):ready=None
        if isinstance(ready,dict):
            result['lanes'][name]['readiness']={k:ready.get(k) for k in
                ('async_ready','native_fallback_only','async_maps','worker_pids','worker_threads')}
    result['stage']=_activity_stage(result)
    return result


def _activity_stage(activity):
    """Expose progress without treating live workers or dispatch as adoption."""
    state=activity.get('state') if isinstance(activity,dict) else None
    if state=='preparing':return 'started'
    if state=='waiting-for-requests':return 'waiting-for-input'
    lanes=activity.get('lanes') if isinstance(activity,dict) else None
    lanes=lanes if isinstance(lanes,dict) else {}
    counters=[]
    for row in lanes.values():
        if not isinstance(row,dict):counters.append({});continue
        value=row.get('counters')
        counters.append(value if isinstance(value,dict) else row)
    def count(value):
        if type(value) is int and value>=0:return value
        if isinstance(value,str) and value.isascii() and value.isdecimal():return int(value)
        return 0
    adopted=sum(count(row.get('successAdopted'))+count(row.get('terminalAdopted')) for row in counters)
    dispatched=sum(count(row.get('dispatched')) for row in counters)
    if adopted>0:return 'adopted'
    if dispatched>0:return 'dispatched'
    return 'waiting-for-input' if state=='running' else 'started'


def _same_event_identity(left,right,*,include_stop=False):
    if not isinstance(left,dict) or not isinstance(right,dict):return False
    keys=('module_token','session_nonce','lease_id')+ (('stop_id',) if include_stop else ())
    return all(left.get(k)==right.get(k) for k in keys)


def _stop_provenance(client):
    if client is None:return None
    provenance=client.diagnostics().get('stopProvenance')
    if not isinstance(provenance,dict):return None
    if not provenance.get('nativeStopObserved') and not provenance.get('pythonRequest'):
        return None
    return provenance


def watch_service(*,pid,creation_ticks,session_root,pipe_name,service_root):
    """Process-bound watcher; it is a child of BF2, never owned by the GUI."""
    from process_guard import ProcessGuard,current_identity
    from native_lifecycle_pipe import NamedPipeServer
    import affinity_component
    from ail2_command_pipe import LifecycleClient, NativeRejected
    if type(pid) is not int or pid<=0 or type(creation_ticks) is not int or creation_ticks<=0:
        raise ValueError('exact target PID and FILETIME creation identity required')
    service_root=Path(service_root).resolve()
    if not (service_root/'PRODUCT_RUNTIME_MANIFEST.json').is_file():raise FileNotFoundError('AIService manifest is missing')
    if not (service_root/'source/candidates/ai-joint-cancel-race-20261024/live_binding.json').is_file():
        raise FileNotFoundError('AIService live binding is missing')
    root=Path(session_root).resolve();root.mkdir(parents=True,exist_ok=True)
    watcher_path=root/'WATCHER.json';events=queue.Queue();finished=threading.Event()
    guard=ProcessGuard(pid,creation_ticks);controller=current_identity();affinity=affinity_component.set_controller_affinity()
    sequence=0;seen_generation=0;resource_debt=False;last_stop=None;pending_release=None;pending_ready=None;last_activity=None
    last_pipe_error=None
    settled_stops=set()
    def event_stop_key(e):
        return tuple((e.get(k,{}).get('low'),e.get(k,{}).get('high')) for k in ('module_token','session_nonce','lease_id','stop_id'))
    def remember_unstarted_release(c,e):
        if c.released and c.stop_token is not None:
            complete=c.leased_event(e);complete['stop_id']=dict(low=c.stop_token[0],high=c.stop_token[1])
            settled_stops.add(event_stop_key(complete))
            c.transport.close()
    active=dict(session=None,generation=None,thread=None,result=None,error=None,cleanup_error=None,record_write_error=None,
                failure_reported=False,event=None,stop_event=None,native_client=None,native_state=None)
    last_watch_state=None
    def _publish(*args,**kwargs):
        nonlocal last_watch_state
        kwargs.setdefault('generation_error',active['error'])
        kwargs.setdefault('cleanup_error',active['cleanup_error'])
        kwargs.setdefault('pipe_error',last_pipe_error)
        kwargs.setdefault('record_write_error',active['record_write_error'])
        kwargs['_previous']=last_watch_state
        last_watch_state=_write_watch_state(*args,**kwargs)
    pipe=NamedPipeServer(pipe_name,pid=pid,creation_ticks=creation_ticks)
    def receive():
        while not finished.is_set():
            try:events.put(('event',pipe.receive()))
            except BaseException:
                if not finished.is_set():events.put(('pipe_error',traceback.format_exc()))
                if finished.wait(.1):return
    receiver=threading.Thread(target=receive,name='BF2OE-AIL2-Pipe',daemon=True);receiver.start()
    try:
        sequence+=1
        state='waiting-for-native-map-events' if affinity.get('status')=='confirmed' else 'degraded-affinity'
        _publish(watcher_path,sequence,pid,creation_ticks,state,controller,affinity)
        while True:
            target_alive=guard.alive()
            try:kind,payload=events.get(timeout=.5)
            except queue.Empty:kind,payload=None,None
            # Check completion on every turn, including a continuous stream of
            # pipe/native events. Failure is visible while cleanup is still running.
            if active['error'] is not None and not active['failure_reported']:
                active['failure_reported']=True
                resource_debt=True;sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,'failed',controller,affinity,
                    active['session'],active['generation'],active['error'],resource_debt,
                    first_exception=active['error'],stop_provenance=_stop_provenance(active.get('native_client')))
            thread=active['thread']
            if thread is not None and not thread.is_alive():
                resource_debt=True
                state='failed' if active['error'] is not None or active['cleanup_error'] is not None else 'stopping-awaiting-native-release'
                sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,state,controller,affinity,
                    active['session'],active['generation'],active['error'],resource_debt,
                    first_exception=active['error'],stop_provenance=_stop_provenance(active.get('native_client')))
                active['thread']=None
                if pending_release is not None:
                    events.put(('event',pending_release));pending_release=None
            if not target_alive and active['thread'] is None:break
            if kind=='pipe_error':
                last_pipe_error=payload
                # Transport trouble is diagnostic data, never a new lifecycle state.
                previous=last_watch_state
                state=previous['state']
                sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,state,controller,affinity,
                    previous.get('session'),previous.get('generation'),debt=resource_debt,
                    first_exception=active['error'],activity=previous.get('activity'),
                    generation_error=previous.get('generation_error'),cleanup_error=previous.get('cleanup_error'),
                    record_write_error=previous.get('record_write_error'))
            if kind!='event':
                if (active['session'] is not None and active['thread'] is not None and
                        active['thread'].is_alive() and active['error'] is None and
                        active['cleanup_error'] is None and active['stop_event'] is None):
                    activity=_activity_snapshot(active['session'])
                    if activity is not None:
                        activity=dict(activity)
                        client=active.get('native_client')
                        if client is not None:activity['nativeLifecycle']=client.diagnostics()
                        if active.get('native_state') is not None:activity['nativeState']=active['native_state']
                        # Preserve actual lane/affinity/worker telemetry; absent counters stay absent.
                        observed={}
                        lanes=activity.get('lanes',{})
                        for counter in ('requestsObserved','dispatched','replies','published','successAdopted',
                                        'terminalAdopted','nativeSearchBypassed','nativeFallbackReturned',
                                        'nativeRetiredUnused','inactiveBeforePublish','proofRejected',
                                        'planRejected','notAdopted'):
                            values=[lanes.get(lane,{}).get(counter) for lane in ('local','cluster')]
                            if all(type(v) is int and v>=0 for v in values):observed[counter]=sum(values)
                        activity['observedTotals']=observed
                    if activity is not None and activity!=last_activity:
                        last_activity=activity
                        current_state=('waiting-for-requests' if activity.get('state')=='waiting-for-requests' else
                            {'adopted':'running','dispatched':'running-awaiting-first-adoption',
                             'waiting-for-input':'running-no-work'}.get(activity.get('stage'))
                            if activity.get('state')=='running' else None)
                        if current_state and active['error'] is None and active['thread'] is not None and active['thread'].is_alive():
                            sequence+=1
                            _publish(watcher_path,sequence,pid,creation_ticks,current_state,controller,affinity,
                                active['session'],active['generation'],debt=resource_debt,activity=activity)
                continue
            event=payload;generation=event['generation'];kind=event['type']
            if generation==active['generation'] and 'native_state' in event:
                active['native_state']=event['native_state']
            if kind in ('stop_requested','module_lease_released') and event_stop_key(event) in settled_stops:
                continue
            if kind=='pre_admission_failed':
                if (generation<seen_generation or active['session'] is not None or resource_debt or
                        event.get('no_owner_hook_or_lease') is not True):
                    resource_debt=True;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-pre-admission-proof',controller,affinity,
                        active['session'],generation,'pre-admission event conflicts with retained session/resource debt',True)
                    continue
                seen_generation=max(seen_generation,generation);sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,'failed-pre-admission',controller,affinity,
                    generation=generation,first_stderr=event['first_stderr'],debt=False,retryable=True)
                continue
            if kind=='map_ready':
                if generation<=seen_generation:
                    continue  # duplicate/stale scheduling hint, not resource debt.
                if active['session'] is not None or active['thread'] is not None or resource_debt:
                    if pending_ready is None or generation>pending_ready['generation']:
                        pending_ready=event
                    continue  # retry after exact old release AND old thread exit.
                if affinity.get('status')!='confirmed':
                    seen_generation=generation;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-affinity',controller,affinity,
                        generation=generation,first_stderr='controller affinity could not be widened and verified; no workers started',debt=False,retryable=True)
                    continue
                client=LifecycleClient(pipe_name+'_Commands',pid,creation_ticks)
                session=root/'sessions'/('g%016x_%08x%08x'%(generation,event['session_nonce']['high'],event['session_nonce']['low']))
                try:
                    client.from_ready_event(event)
                except NativeRejected as exc:
                    error_text=type(exc).__name__+': '+str(exc)+'\n'+traceback.format_exc()
                    if client.acquire_rejected_without_debt:
                        seen_generation=max(seen_generation,generation)
                        client.transport.close()
                        continue  # STOP/new generation won before acquisition.
                    _record_generation_error(session,pid,creation_ticks,generation,error_text)
                    cleanup_error=None
                    try:client.finish_unstarted(source='product_controller.from_ready_event',
                        reason=error_text.split('\n',1)[0])
                    except Exception:
                        cleanup_error=traceback.format_exc()
                        _record_generation_error(session,pid,creation_ticks,generation,cleanup_error,cleanup=True)
                    remember_unstarted_release(client,event)
                    resource_debt=not client.released;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-native-acquire',controller,affinity,
                        generation=generation,first_stderr=error_text,first_exception=error_text,debt=resource_debt,
                        generation_error=error_text,cleanup_error=cleanup_error,stop_provenance=_stop_provenance(client))
                    continue
                except BaseException as exc:
                    error_text=type(exc).__name__+': '+str(exc)+'\n'+traceback.format_exc()
                    _record_generation_error(session,pid,creation_ticks,generation,error_text)
                    cleanup_error=None
                    try:client.finish_unstarted(source='product_controller.from_ready_event',
                        reason=error_text.split('\n',1)[0])
                    except Exception:
                        cleanup_error=traceback.format_exc()
                        _record_generation_error(session,pid,creation_ticks,generation,cleanup_error,cleanup=True)
                    remember_unstarted_release(client,event)
                    resource_debt=not client.released;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-native-acquire',controller,affinity,
                        generation=generation,first_stderr=error_text,first_exception=error_text,debt=resource_debt,
                        generation_error=error_text,cleanup_error=cleanup_error,stop_provenance=_stop_provenance(client))
                    continue
                event=client.leased_event(event)
                seen_generation=generation
                session=root/'sessions'/('g%016x_%08x%08x'%(generation,event['session_nonce']['high'],event['session_nonce']['low']))
                session.parent.mkdir(parents=True,exist_ok=True)
                active.update(session=session,generation=generation,result=None,error=None,cleanup_error=None,record_write_error=None,
                    failure_reported=False,event=event,stop_event=None,native_client=client,native_state=event.get('native_state'))
                last_activity=None
                resource_debt=True;sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,'preparing',controller,affinity,session,generation,debt=True,
                    activity=dict(nativeState=event.get('native_state'),nativeLifecycle=client.diagnostics()))
                def run_generation(e=event,s=session,c=client):
                    def failed(exception):
                        if active['error'] is not None:return
                        active['error']=exception
                        record=_record_generation_error(s,pid,creation_ticks,e['generation'],exception)
                        if record.get('record_write_error'):active['record_write_error']=record['record_write_error']
                        events.put(('generation_failed',record))
                    def cleanup_failed(exception):
                        previous=active['cleanup_error']
                        active['cleanup_error']=(previous+'\n' if previous else '')+exception
                        record=_record_generation_error(s,pid,creation_ticks,e['generation'],active['cleanup_error'],cleanup=True)
                        if record.get('record_write_error'):active['record_write_error']=record['record_write_error']
                        events.put(('generation_cleanup_failed',record))
                    try:
                        active['result']=start_service(pid=pid,creation_ticks=creation_ticks,session=s,
                            native_event=e,host_identity=dict(pid=pid,creation_ticks=creation_ticks),
                            controller_affinity=affinity,native_lifecycle=c,failure_callback=failed,cleanup_callback=cleanup_failed)
                        result=active['result']
                        if isinstance(result,dict) and result.get('passed') is False:
                            failed(result.get('first_exception') or '\n'.join(result.get('errors',())) or 'service generation failed')
                            if result.get('cleanup_errors'):
                                cleanup_failed('\n'.join(result['cleanup_errors']))
                            if result.get('failure_record_error'):active['record_write_error']=result['failure_record_error']
                    except BaseException as exc:
                        if getattr(exc,'diagnostic_write_error',None):active['record_write_error']=exc.diagnostic_write_error
                        failed(type(exc).__name__+': '+str(exc)+'\n'+traceback.format_exc())
                    finally:
                        if not c.owners and not c.released:
                            try:c.finish_unstarted(source='product_controller.run_generation.finally',
                                reason=(active.get('error') or 'start_service ended before any owner lane was claimed').split('\n',1)[0])
                            except BaseException as exc:
                                cleanup_failed(type(exc).__name__+': '+str(exc)+'\n'+traceback.format_exc())

                active['thread']=threading.Thread(target=run_generation,name='BF2OE-AI-Generation',daemon=False)
                active['thread'].start();continue
            if kind=='stop_requested':
                if active['session'] is None or generation!=active['generation']:
                    sequence+=1;_publish(watcher_path,sequence,pid,creation_ticks,'failed-stop-token-mismatch',
                        controller,affinity,active['session'],generation,'STOP does not identify the active generation',resource_debt)
                    continue
                if not _same_event_identity(event,active['event']):
                    resource_debt=True;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-stop-token-identity',controller,affinity,
                        active['session'],generation,'STOP token does not match the active module/session/lease',True)
                    continue
                if last_stop==event['stop_id']:continue
                active['native_client'].observe_native_stop(event)
                last_stop=event['stop_id'];active['stop_event']=event;session=Path(active['session'])
                if (session/'SESSION.json').is_file():request_stop(session,pid=pid,creation_ticks=creation_ticks)
                else:
                    marker=session.with_name(session.name+'.stop-request')
                    try:
                        with marker.open('x',encoding='ascii') as file:file.write('native AIL2 STOP before admission\n')
                    except FileExistsError:pass
                sequence+=1;_publish(watcher_path,sequence,pid,creation_ticks,'stopping',controller,affinity,
                    session,generation,debt=resource_debt,activity=dict(
                        nativeState=event.get('native_state'),nativeLifecycle=active['native_client'].diagnostics()),
                    stop_provenance=_stop_provenance(active['native_client']))
                continue
            if kind=='module_lease_released':
                stop_event=active.get('stop_event')
                if (active['session'] is None or generation!=active['generation'] or stop_event is None or
                        not _same_event_identity(event,stop_event,include_stop=True)):
                    resource_debt=True;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-retirement-proof',controller,affinity,
                        active['session'],generation,'native lease release token differs from the requested AIL2 STOP',True)
                    continue
                client=active.get('native_client')
                try:
                    if client is None:raise RuntimeError('missing native client')
                    client.observe_native_release(event)
                except (ValueError,RuntimeError) as exc:
                    resource_debt=True;sequence+=1
                    _publish(watcher_path,sequence,pid,creation_ticks,'failed-retirement-proof',controller,affinity,
                        active['session'],generation,str(exc),True)
                    continue
                if active['thread'] is not None and active['thread'].is_alive():
                    pending_release=event;continue
                settled_stops.add(event_stop_key(event))
                resource_debt=False
                retirement_activity=dict(nativeState=event.get('native_state'),nativeLifecycle=client.diagnostics())
                first_exception=active.get('error')
                stop_provenance=_stop_provenance(client)
                client.transport.close()
                active.update(session=None,generation=None,thread=None,result=None,error=None,cleanup_error=None,record_write_error=None,
                    failure_reported=False,event=None,stop_event=None,native_client=None,native_state=None)
                last_activity=None
                last_stop=None;sequence+=1
                _publish(watcher_path,sequence,pid,creation_ticks,'waiting-for-native-map-events',controller,affinity,
                    first_stderr=first_exception,first_exception=first_exception,stop_provenance=stop_provenance,
                    debt=False,activity=retirement_activity)
                if pending_ready is not None:
                    events.put(('event',pending_ready));pending_ready=None
        sequence+=1
        exited_client=active.get('native_client')
        target_exit_settled=(not target_alive and active['thread'] is None and exited_client is not None and
            exited_client.target_exit_confirmed and exited_client.released and
            exited_client.retired==set(exited_client.owners))
        final_state=('target-exited' if target_exit_settled else
            'target-exited-with-retained-debt' if resource_debt or active['session'] is not None else 'target-exited')
        final_debt=False if target_exit_settled else resource_debt
        final_exception=active.get('error')
        final_stop_provenance=_stop_provenance(active.get('native_client'))
        final_stderr=final_exception or ('BF2 exited; retained evidence was not rewritten' if final_debt else None)
        _publish(watcher_path,sequence,pid,creation_ticks,final_state,controller,affinity,
            active['session'],active['generation'],final_stderr,final_debt,
            first_exception=final_exception,stop_provenance=final_stop_provenance)
        return dict(watcher=str(watcher_path),sequence=sequence,state=final_state,runtimeExecuted=False,
                    watcherWriteError=last_watch_state.get('watcher_write_error'))
    finally:
        finished.set();pipe.close();guard.close()
        if receiver.is_alive():receiver.join(timeout=2)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command',choices=('watch','stop'))
    parser.add_argument('--pid',required=True,type=int)
    parser.add_argument('--creation-ticks',required=True,type=int)
    parser.add_argument('--session',type=Path)
    parser.add_argument('--session-root',type=Path)
    parser.add_argument('--service-root',type=Path)
    parser.add_argument('--pipe-name')
    args=parser.parse_args()
    if args.command=='stop':
        if args.session is None:raise ValueError('stop requires an exact session directory')
        result=request_stop(args.session,pid=args.pid,creation_ticks=args.creation_ticks)
    else:
        if args.session_root is None or args.service_root is None or not args.pipe_name:
            raise ValueError('watch requires session root, installed service root and native event pipe')
        result=watch_service(pid=args.pid,creation_ticks=args.creation_ticks,session_root=args.session_root,
            pipe_name=args.pipe_name,service_root=args.service_root)
    print(json.dumps(result,ensure_ascii=False,indent=2))
    if args.command=='watch' and result.get('state') not in ('target-exited','target-exited-with-retained-debt'):
        raise RuntimeError('watcher ended without an explicit target-exit state')


if __name__=='__main__': main()
