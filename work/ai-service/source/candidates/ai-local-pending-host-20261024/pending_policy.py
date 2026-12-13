"""Pure local-pending decisions; held metadata is not an object lifetime pin."""

# Host interpretation of the existing numeric GEN/HELD observations. The
# native ABI does not contain these strings. Producers and Guard share this
# classification; only confirmed native observations can discharge unowned scope.
class RegistrationStatus:
    HELD='held'
    UNREGISTERED='unregistered'
    NATIVE_SCOPE='native_scope'
    RETIRED_OR_REUSED='retired_or_reused'
    STOPPING='stopping'
    SNAPSHOT_UNAVAILABLE='snapshot_unavailable'
    INVALID_REGISTRATION='invalid_registration'

REGISTRATION_DISPOSITIONS={
    RegistrationStatus.HELD:'held',
    RegistrationStatus.UNREGISTERED:'native',
    RegistrationStatus.NATIVE_SCOPE:'native',
    RegistrationStatus.RETIRED_OR_REUSED:'unresolved',
    RegistrationStatus.STOPPING:'stopping',
    RegistrationStatus.SNAPSHOT_UNAVAILABLE:'unresolved',
    RegistrationStatus.INVALID_REGISTRATION:'unresolved'}
DISPATCH_FIELDS=('batch_id','batch','submitted','attempts')

def native_registration_status(registration):
    if not isinstance(registration,dict) or registration.get('held') is not False:return None
    status=registration.get('status')
    return status if REGISTRATION_DISPOSITIONS.get(status)=='native' else None

def native_scope_not_dispatched(lane,reason):
    if lane=='local':return 'unprepared_map_or_cost'
    if lane=='cluster':
        return RegistrationStatus.NATIVE_SCOPE if reason==RegistrationStatus.NATIVE_SCOPE else 'native_fallback_'+reason
    raise ValueError('unknown native scope lane')

def record_native_scope(lane,request,reason,counters):
    # Called only by the producer's explicit original-native path, before submit.
    if request.get('async_held') is not False or any(k in request for k in DISPATCH_FIELDS):
        raise ValueError('native scope cannot contain held or dispatched work')
    if not isinstance(reason,str) or not reason:raise ValueError('native scope reason')
    if lane=='local' and native_registration_status(request.get('pending_registration'))!=reason:
        raise ValueError('native scope registration is not confirmed')
    request['not_dispatched']=native_scope_not_dispatched(lane,reason)
    request['native_fallback_reason']=reason
    if not request.get('native_fallback_counted'):
        counters['native_fallback_requests']+=1;counters['native_fallback_'+reason]+=1
        request['native_fallback_counted']=True

def native_scope_reason(lane,request):
    if not isinstance(request,dict) or not isinstance(request.get('ready_event'),dict):return None
    if request.get('async_held') is not False or any(k in request for k in DISPATCH_FIELDS):return None
    if request.get('native_fallback_counted') is not True:return None
    reason=request.get('native_fallback_reason')
    if not isinstance(reason,str) or not reason:return None
    if lane=='local' and native_registration_status(request.get('pending_registration'))!=reason:return None
    if request.get('not_dispatched')!=native_scope_not_dispatched(lane,reason):return None
    return reason


HEADER_FIELDS=('protocol','active','maps','ready_count','skip_count','fault',
               'fault_resource','fault_reason','stopping')

def active_held(request,active):
    return bool(request.get('async_held') and active.get(request['resource']) is request
        and not request.get('canceled') and not request.get('retired'))

def failure(reason,*,request=None,stage=None,detail=None):
    record=dict(reason=reason)
    if stage is not None:record['stage']=str(stage)
    if detail is not None:record['detail']=str(detail)
    if request is not None:
        record['request']={key:request[key] for key in
            ('request_id','generation','resource','tree','cost_object','async_held') if key in request}
        ready=request.get('ready_event',{})
        record['request']['ready_sequence']=ready.get('sequence_extended',ready.get('sequence'))
        record['request']['tid']=ready.get('tid')
    return record

def native_failure(header):
    if not header.get('fault'):return None
    return dict(reason='native_pending_fault',fault=header['fault'],
        resource=header['fault_resource'],native_reason=header['fault_reason'])

def request_failure(request,active):
    if not active_held(request,active):return None
    host=request.get('pending_host_failure')
    if host is not None:
        if not isinstance(host,dict) or not isinstance(host.get('reason'),str):
            raise ValueError('invalid held-request host failure metadata')
        return failure('held_host_rejected',request=request,stage=host.get('stage'),detail=host['reason'])
    if request.get('not_dispatched'):
        return failure('held_not_dispatched',request=request,detail=request['not_dispatched'])
    return None

def header_summary(state):
    return {key:state[key] for key in HEADER_FIELDS if key in state}
