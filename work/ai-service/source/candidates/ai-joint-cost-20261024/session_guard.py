"""Poll-time bounds for one prepared context set, not a map epoch/watchdog.

Create after owning the map input. It only requests cooperative session STOP;
the existing native owner retains release, pin, restore and free authority.
"""
from pathlib import Path


DEFAULT_LIMITS=dict(max_requests=8192,max_events=131072,
                    max_replies=8192,max_publications=8192)
INVALID_SNAPSHOTS=frozenset(('word_mismatch','guarded_read_fault',
                           'unsafe_range','descriptor_mismatch'))
INVALID_COST_SNAPSHOTS=frozenset(('mismatch','guarded_read_fault','bounds'))
REQUEST_FIELDS=('request_id','resource','owner','manager','generation','ready_sequence',
                'tree','cost_object','graph','selector','start','goal')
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
        self.record=None

    @property
    def triggered(self):return self.record is not None

    def _trigger(self,reason,actual,*,request=None,proof=None,limit=None):
        if self.record is not None:return self.record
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

    def check(self,tracker,publisher=None,published=None,proofs=None,stream_count=0):
        if self.record is not None:return self.record
        requests=tracker.requests
        counters=getattr(tracker,'counters',None)
        if counters is None:counters=getattr(tracker,'counts',{})
        replies=max(_count(counters.get('replies',0),'replies'),len(getattr(tracker,'replies',())))
        if published is not None:
            publication_count=len(published)
        elif publisher is not None:
            publication_count=_count(publisher.counters.get('published',0),'published')
        else:publication_count=0
        if proofs is None:proofs=publisher.proofs if publisher is not None else ()
        stream_count=_count(stream_count,'stream_count')
        actual=dict(requests=len(requests),events=max(len(tracker.events),stream_count),
            replies=replies,publications=publication_count,proofs=len(proofs),
            tracker_events=len(tracker.events),stream_count=stream_count)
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
                return self._trigger('unowned_'+self.context_field,actual,request=request)

        if len(proofs)<self._proof_cursor:
            raise ValueError('proof history shrank; construct a new session guard')
        for index in range(self._proof_cursor,len(proofs)):
            proof=proofs[index]
            self._proof_cursor=index+1
            snapshot=proof.get('owner_snapshot')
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
