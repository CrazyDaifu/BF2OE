"""Poll-time bounds for one prepared context set, not a map epoch/watchdog.

Create after owning the map input. It only requests cooperative session STOP;
the existing native owner retains release, pin, restore and free authority.
"""
from collections import deque
from pathlib import Path
import runpy

_PENDING_POLICY=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-local-pending-host-20261024/pending_policy.py'))


DEFAULT_LIMITS=dict(max_requests=8192,max_events=131072,
                    max_replies=8192,max_publications=8192)
INVALID_SNAPSHOTS=frozenset(('word_mismatch','guarded_read_fault',
                           'unsafe_range','descriptor_mismatch'))
INVALID_COST_SNAPSHOTS=frozenset(('mismatch','guarded_read_fault','bounds'))
REQUEST_FIELDS=('request_id','resource','owner','manager','generation','ready_sequence',
                'tree','cost_object','graph','selector','start','goal','async_held',
                'not_dispatched','native_fallback_reason','native_fallback_counted','pending_registration')
PROOF_FIELDS=('request_id','slot','cookie','kind','state','adopted','reject_reason')


def _count(value,name):
    if isinstance(value,bool) or not isinstance(value,int) or value<0:
        raise ValueError(name+' must be a nonnegative integer')
    return value


class SessionGuard:
    def __init__(self,lane,maps,session,out,save,limits=None):
        if lane not in ('local','cluster'):
            raise ValueError('SessionGuard lane must be local or cluster')
        self.lane=lane
        self.session,self.out=Path(session),Path(out)
        self.save=save
        self.limits=dict(DEFAULT_LIMITS)
        if limits is not None:
            if set(limits)-set(DEFAULT_LIMITS):
                raise ValueError('unknown SessionGuard limit')
            self.limits.update(limits)
        for name,value in self.limits.items():_count(value,name)
        self.context_field='tree' if lane=='local' else 'graph'
        # Only the first member has the context role. A changed cost object or
        # selector does not by itself prove a new map/context.
        self.owned_context_ids=frozenset(key[0] for key in maps)
        self._seen_requests=set()
        self._proof_cursor=0
        self._pending_unowned=deque()
        self._pending_unowned_ids=set()
        self.native_returned_count=0;self.native_return_duplicate_count=0
        self.native_fallback_count=0
        self.retired_before_ready_count=0
        self.native_fallback_examples=deque(maxlen=32)
        self.record=None

    @property
    def triggered(self):return self.record is not None

    def _trigger(self,reason,actual,*,request=None,proof=None,limit=None):
        if self.record is not None:return self.record
        if callable(actual):actual=actual()
        req={key:request[key] for key in REQUEST_FIELDS if key in request} if request is not None else None
        pr={key:proof[key] for key in PROOF_FIELDS if key in proof} if proof is not None else None
        if pr is not None and 'owner_snapshot' in proof:
            snapshot=proof['owner_snapshot']
            pr['owner_snapshot']={key:snapshot[key] for key in ('status','fault_code','fault_address',
                'cost_status','cost_fault_code','cost_fault_address','cost_phase','cost_bad_index') if key in snapshot}
        self.record=dict(schemaVersion=1,lane=self.lane,reason=reason,limit=limit,
            caps=dict(self.limits),actual=dict(actual),request=req,proof=pr,
            ownedContextField=self.context_field,ownedContextIds=sorted(self.owned_context_ids),
            cooperativeStop=True,
            limitations=['ordinary poll check, not an independent watchdog',
                'finite per-batch overshoot is recorded; not unbounded resident memory',
                'observed context membership is not a complete epoch; address ABA unresolved',
                'no automatic map rebuild, release, pin clearing or free'])
        try:
            # The caller supplies the joint's atomic save; errors are visible.
            self.save(self.out/'SESSION_GUARD.json',self.record)
        except Exception:
            (self.session/'STOP').touch()
            raise
        (self.session/'STOP').touch()
        return self.record

    def _native_fallback(self,request):
        return _PENDING_POLICY['native_scope_reason'](self.lane,request) is not None

    def _record_unowned(self,request,disposition,reason):
        row=dict(request_id=request.get('request_id'),context=request.get(self.context_field),
            resource=request.get('resource'),disposition=disposition,reason=reason)
        if disposition=='native_fallback':self.native_fallback_count+=1
        else:self.retired_before_ready_count+=1
        self.native_fallback_examples.append(row)

    def _queue_unowned(self,request_id):
        if request_id not in self._pending_unowned_ids:
            self._pending_unowned.append(request_id)
            self._pending_unowned_ids.add(request_id)

    def _resolve_unowned(self,requests,actual):
        for _ in range(len(self._pending_unowned)):
            request_id=self._pending_unowned.popleft()
            request=requests.get(request_id)
            if request is None:
                self._pending_unowned_ids.discard(request_id)
                continue
            if self._native_fallback(request):
                self._record_unowned(request,'native_fallback',request.get('native_fallback_reason'))
                self._pending_unowned_ids.discard(request_id)
                continue
            if request.get('ready_event') is not None or any(
                    key in request for key in ('batch_id','batch','submitted','attempts')):
                return self._trigger('unowned_'+self.context_field,actual,request=request)
            if request.get('canceled') or request.get('retired'):
                self._record_unowned(request,'retired_before_ready','no_ready_event_no_dispatch')
                self._pending_unowned_ids.discard(request_id)
                continue
            self._pending_unowned.append(request_id)
        return None

    def _return_proof(self,proof,request,actual):
        if proof.get('kind')!='native_return' and not proof.get('native_returned'):return None
        if proof.get('native_returned'):
            evidence=request.get('native_returned') if isinstance(request,dict) else None
            expected={k:proof.get(k) for k in ('slot','cookie','reject_reason')}
            if (self.lane!='local' or proof.get('kind')!='native_return'
                    or proof.get('state')!=5 or proof.get('adopted') or proof.get('output')
                    or proof.get('reject_reason') not in (256,257)
                    or not isinstance(evidence,dict)
                    or any(evidence.get(k)!=v for k,v in expected.items())):
                return self._trigger('native_return_proof_invalid',actual,request=request,proof=proof)
            self.native_returned_count+=1
            self.native_return_duplicate_count+=int(proof['reject_reason']==257)
        return None

    def summary(self):
        return dict(schemaVersion=1,lane=self.lane,triggered=self.triggered,
            triggerReason=self.record.get('reason') if self.record else None,
            ownedContextField=self.context_field,ownedContextIds=sorted(self.owned_context_ids),
            unownedNativeFallbackRequests=self.native_fallback_count,
            heldNativeReturnAcknowledged=self.native_returned_count,
            heldNativeReturnDuplicates=self.native_return_duplicate_count,
            unownedRetiredBeforeReady=self.retired_before_ready_count,
            unresolvedUnownedContexts=len(self._pending_unowned),
            examples=list(self.native_fallback_examples),
            scope='Unowned contexts remain native only after exact non-held/no-dispatch fallback evidence.')

    def check(self,tracker,publisher=None,published=None,proofs=None,stream_count=0,*,enforce_limits=True):
        if self.record is not None:return self.record
        requests=tracker.requests
        rolling=bool(getattr(tracker,'rolling_history',False))
        counters=getattr(tracker,'counters',None)
        if counters is None:counters=getattr(tracker,'counts',{})
        if proofs is None:proofs=publisher.proofs if publisher is not None else ()
        stream_count=_count(stream_count,'stream_count')
        def actual_counts():
            replies=(_count(tracker.pending_reply_count(),'replies') if rolling else
                max(_count(counters.get('replies',0),'replies'),len(getattr(tracker,'replies',()))))
            if published is not None:
                publication_count=len(published)
            elif publisher is not None:
                publication_count=_count(publisher.counters.get('published',0),'published')
            else:publication_count=0
            event_count=len(tracker.events) if rolling else max(len(tracker.events),stream_count)
            return dict(requests=len(requests),events=event_count,
                replies=replies,publications=publication_count,proofs=len(proofs),
                tracker_events=len(tracker.events),stream_count=stream_count)
        # Rolling callers validate fresh request/proof ownership before and
        # after publication, then enforce quotas once after compaction. Those
        # ownership-only passes need exact counts only when recording a failure.
        actual=actual_counts if rolling and not enforce_limits else actual_counts()
        if rolling:
            # Inspect new identities before the caller compacts terminal rows.
            while tracker.new_request_ids:
                rid=tracker.new_request_ids.popleft()
                request=requests.get(rid)
                if request is not None and request.get(self.context_field) not in self.owned_context_ids:
                    self._queue_unowned(rid)
            result=self._resolve_unowned(requests,actual)
            if result is not None:return result
            # Local proof rows are consumed once, before a retired request may archive.
            if self.lane=='local' and publisher is not None:
                while getattr(publisher,'new_proofs',()):
                    proof=publisher.new_proofs.popleft();snapshot=proof.get('owner_snapshot',{})
                    rid=proof.get('request_id');request=requests.get(rid)
                    result=self._return_proof(proof,request,actual)
                    if result is not None:return result
                    if snapshot.get('cost_status') in INVALID_COST_SNAPSHOTS:
                        return self._trigger('owner_cost_snapshot_invalid',actual,request=request,proof=proof)
                    if snapshot.get('status') in INVALID_SNAPSHOTS:
                        return self._trigger('owner_snapshot_invalid',actual,request=request,proof=proof)
            if enforce_limits:
                for limit,field in (('max_requests','requests'),('max_events','events'),
                                    ('max_replies','replies'),('max_publications','publications')):
                    if actual[field]>self.limits[limit]:
                        last=next(reversed(requests),None)
                        return self._trigger(limit+'_exceeded',actual,
                            request=requests[last] if last is not None else None,limit=limit)
            return None

        for limit,field in (('max_requests','requests'),('max_events','events'),
                            ('max_replies','replies'),('max_publications','publications')):
            if actual[field]>self.limits[limit]:
                last=next(reversed(requests),None)
                return self._trigger(limit+'_exceeded',actual,
                    request=requests[last] if last is not None else None,limit=limit)

        # Requests are append-ordered. Only inspect the new suffix, stopping at
        # the newest previously inspected request rather than rescanning all.
        new=[]
        for rid in reversed(requests):
            if rid in self._seen_requests:break
            new.append(rid)
        for rid in reversed(new):
            self._seen_requests.add(rid)
            request=requests[rid]
            if request.get(self.context_field) not in self.owned_context_ids:
                self._queue_unowned(rid)
        result=self._resolve_unowned(requests,actual)
        if result is not None:return result

        if len(proofs)<self._proof_cursor:
            raise ValueError('proof history shrank; construct a new session guard')
        for index in range(self._proof_cursor,len(proofs)):
            proof=proofs[index]
            self._proof_cursor=index+1
            snapshot=proof.get('owner_snapshot')
            result=self._return_proof(proof,requests.get(proof.get('request_id')),actual)
            if result is not None:return result
            if (self.lane=='local' and isinstance(snapshot,dict)
                    and snapshot.get('cost_status') in INVALID_COST_SNAPSHOTS):
                rid=proof.get('request_id')
                return self._trigger('owner_cost_snapshot_invalid',actual,
                    request=requests.get(rid),proof=proof)
            if (self.lane=='local' and isinstance(snapshot,dict)
                    and snapshot.get('status') in INVALID_SNAPSHOTS):
                rid=proof.get('request_id')
                return self._trigger('owner_snapshot_invalid',actual,
                    request=requests.get(rid),proof=proof)
        return None
