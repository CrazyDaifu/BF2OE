"""Material tracker plus owned native local-pending admission metadata."""
from collections import Counter
import importlib.util
from pathlib import Path

HERE=Path(__file__).resolve().parent

def _load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

_base=_load('_local_pending_base_tracker',HERE.parent/'ai-local-material-20261024/controller.py')
policy=_load('_local_pending_policy',HERE/'pending_policy.py')
components=_load('_local_pending_components',HERE.parent/'ai-joint-cancel-race-20261024/runtime_components.py')
hold_state=_load('_local_pending_owned_state',components.path('local','hold'))

class Tracker(_base.Tracker):
    def __init__(self,maps,module_base,config_reader=None):
        super().__init__(maps,module_base,config_reader)
        self._pending_allocation=None
        self._pending_snapshot=None
        self._pending_header={}
        self._pending_header_fresh=False
        self._pending_read_error=None
        self._pending_fatal=None
        self._pending_stopping=False
        self._pending_final_header=False
        self._pending_counts=Counter()

    def bind(self,allocation):
        base=allocation['allocation_base'] if isinstance(allocation,dict) else allocation
        if type(base) is not int or base%4 or not 0x10000<=base<=0xFFFFFFFF-0x490000:
            raise ValueError('local pending allocation bounds')
        if self._pending_allocation is not None and self._pending_allocation!=base:
            raise ValueError('construct a fresh tracker for a different pending allocation')
        if self.config_reader is None:raise ValueError('local pending needs an owned shared reader')
        self._pending_allocation=base
        return self

    def stop_pending(self):
        """Close admission before the final drain; an existing fatal remains."""
        self._pending_stopping=True

    def _snapshot(self):
        if self._pending_allocation is None:raise ValueError('bind local pending allocation before processing')
        self._pending_counts['snapshot_batches']+=1
        try:
            state=hold_state.read_state(self.config_reader,self._pending_allocation)
        except (ValueError,OSError,RuntimeError) as exc:
            self._pending_read_error=policy.failure('pending_snapshot_unavailable',stage='ready_snapshot',detail=exc)
            self._pending_counts['snapshot_errors']+=1
            return None
        self._pending_header=policy.header_summary(state)
        self._pending_header_fresh=True
        return state

    def process(self,events,submit,now):
        events=list(events)
        if self._pending_allocation is None:raise ValueError('bind local pending allocation before processing')
        self._pending_snapshot=None
        if not self._pending_stopping and any(e['kind']==2 for e in events):
            self._pending_snapshot=self._snapshot()
        try:
            super().process(events,submit,now)
        finally:
            self._pending_snapshot=None

    def _compatible(self,request,event,map_data):
        request['async_held']=False
        if self._pending_stopping:
            self._pending_counts['stopping_ready']+=1
            request['pending_registration']=dict(held=False,status=policy.RegistrationStatus.STOPPING)
            return 'pending_stopping'
        if self._pending_snapshot is None:
            request['pending_registration']=dict(held=False,status=policy.RegistrationStatus.SNAPSHOT_UNAVAILABLE)
            return 'pending_snapshot_unavailable'
        try:
            registration=hold_state.match_state(self._pending_snapshot,request,event)
        except (ValueError,OSError,RuntimeError) as exc:
            request['pending_registration']=dict(held=False,status=policy.RegistrationStatus.INVALID_REGISTRATION,error=str(exc))
            request['pending_registration_error']=str(exc)
            return 'pending_registration_invalid'
        request['pending_registration']=registration
        request['async_held']=registration['held']
        if registration['held'] and not request.get('async_held_counted'):
            self._pending_counts['actual_held_requests']+=1
            request['async_held_counted']=True
        self._pending_counts['held_ready' if registration['held'] else 'native_scope_ready']+=1
        # Preserve the existing shadow-job admission, but label native fallback
        # only when this request actually remains unsubmitted in native scope.
        reason=super()._compatible(request,event,map_data)
        status=policy.native_registration_status(registration)
        if status is not None and reason==policy.native_scope_not_dispatched('local',status):
            policy.record_native_scope('local',request,status,self._pending_counts)
        return reason

    def reject_pending(self,request_id,stage,reason):
        if request_id not in self.requests:raise ValueError('unknown pending request identity')
        if not isinstance(reason,str) or not reason:raise ValueError('pending rejection reason')
        self.requests[request_id]['pending_host_failure']=dict(stage=str(stage),reason=reason)

    def pending_failure(self,*,stopping=False):
        if self._pending_fatal is not None:return self._pending_fatal
        if stopping:self.stop_pending()
        if self._pending_allocation is None:raise ValueError('local pending tracker is unbound')
        if self._pending_stopping:
            # No new read after the caller has closed admission/unmapped the
            # final view. A fault already read in the last ready batch remains.
            fault=policy.native_failure(self._pending_header) if self._pending_header_fresh else None
            self._pending_header_fresh=False
            if fault:self._pending_fatal=fault
            return self._pending_fatal
        if self._pending_header_fresh:
            self._pending_counts['header_reused']+=1
            self._pending_header_fresh=False
        else:
            self._pending_counts['header_polls']+=1
            try:self._pending_header=policy.header_summary(hold_state.read_header(self.config_reader,self._pending_allocation))
            except (ValueError,OSError,RuntimeError) as exc:
                self._pending_fatal=policy.failure('pending_header_unavailable',stage='poll',detail=exc)
                self._pending_counts['header_errors']+=1
                return self._pending_fatal
        fault=policy.native_failure(self._pending_header)
        if fault:self._pending_fatal=fault;return fault
        if self._pending_header.get('stopping'):
            self.stop_pending();return None
        if self._pending_read_error is not None:
            self._pending_fatal=self._pending_read_error;return self._pending_fatal
        for request in self.active.values():
            error=request.get('pending_registration_error')
            if error and not request.get('canceled') and not request.get('retired'):
                self._pending_fatal=policy.failure('pending_registration_invalid',request=request,detail=error)
                return self._pending_fatal
            result=policy.request_failure(request,self.active)
            if result:self._pending_fatal=result;return result
        return None

    def pending_summary(self):
        held=[r for r in self.requests.values() if r.get('async_held')]
        return dict(schemaVersion=1,protocol='local-pending-host-v1',bound=self._pending_allocation is not None,
            allocation_base=self._pending_allocation,stopping=self._pending_stopping,
            held_requests=len(held),active_held=sum(policy.active_held(r,self.active) for r in held),
            actual_held_requests=self._pending_counts['actual_held_requests'],held_ready=self._pending_header.get('ready_count',0),
            held_skip=self._pending_header.get('skip_count',0),fault_counts=self._pending_header.get('fault',0),
            final_header_observed=self._pending_final_header,
            counters=dict(self._pending_counts),native=dict(self._pending_header),failure=self._pending_fatal,
            scope='Owned registration observations; no engine scan, object pin, full-map epoch or native-algorithm equivalence.')

    def observe_final_header(self,raw):
        """Decode the saved final base-relative header, never a freed address."""
        if self._pending_allocation is None:raise ValueError('local pending tracker is unbound')
        if not isinstance(raw,(bytes,bytearray)) or len(raw)<0xD0:
            raise ValueError('local pending final header is truncated')
        base=self._pending_allocation
        class SavedHeader:
            def read(self,address,size):
                offset=address-base
                if offset<0 or offset+size>len(raw):raise ValueError('saved pending header read bounds')
                return bytes(raw[offset:offset+size])
        self._pending_header=policy.header_summary(hold_state.read_header(SavedHeader(),base))
        self._pending_header_fresh=False
        self._pending_final_header=True
        self._pending_counts['final_header_observations']+=1
        fault=policy.native_failure(self._pending_header)
        if fault and self._pending_fatal is None:self._pending_fatal=fault
        return self.pending_summary()
