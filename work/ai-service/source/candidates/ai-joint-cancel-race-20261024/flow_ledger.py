"""One explicit publisher decision per observed request, without engine reads."""
from collections import Counter
import time

FINAL = frozenset(('adopted_success','adopted_terminal','native_fallback_returned','owner_rejected','native_retired_unused','inactive_before_publish',
    'unsupported_result','pack_rejected','resource_busy_skipped','publisher_rejected',
    'proof_invalid','transport_uncertain','stopped_prepared'))
WAITING = frozenset(('queued','deferred_resource','packing','publish_pending',
    'awaiting_publication_retirement'))
STATES = FINAL | WAITING | frozenset(('published_awaiting_proof','stopped_queued',
    'reply_unoffered_at_owner_stop','reply_unoffered_after_publisher_close',
    'dispatched_without_reply_after_close','not_dispatched'))


class FlowLedger:
    def __init__(self):
        self.rows={};self.transitions=Counter();self.stop_observed_ns=None;self.finalized=False

    def stop_observed(self):
        if self.stop_observed_ns is None:self.stop_observed_ns=time.perf_counter_ns()

    def mark(self,request,state,reason=None,**detail):
        if self.finalized:raise RuntimeError('request flow is already finalized')
        if state not in STATES:raise ValueError('unknown publisher flow state')
        if isinstance(request,dict):
            rid=request['request_id'];row=self.rows.setdefault(rid,dict(request_id=rid,
                generation=request.get('generation'),resource=request.get('resource'),
                async_held=bool(request.get('async_held'))))
            if (row['generation'],row['resource'])!=(request.get('generation'),request.get('resource')):
                raise ValueError('request flow identity changed')
        else:
            rid=request;row=self.rows[rid]
        if row.get('state')!=state or row.get('reason')!=reason:self.transitions[state]+=1
        row.update(state=state,reason=reason,**detail)
        return row

    def finalize(self,tracker,*,publisher_done,pending_ids=()):
        if self.finalized:raise RuntimeError('request flow finalized twice')
        if not publisher_done:raise RuntimeError('request flow finalized before publisher closure')
        pending=set(pending_ids)
        for rid,r in tracker.requests.items():
            row=self.rows.get(rid);state=row.get('state') if row else None
            # Closing the publisher does not confirm native retirement of a
            # generation that changed before a packet could be published.
            if state in FINAL or state in ('published_awaiting_proof','awaiting_publication_retirement'):pass
            elif state in WAITING or rid in pending:
                self.mark(r,'stopped_queued','owner_stop' if self.stop_observed_ns is not None else 'publisher_closed')
            elif 'reply' in r:
                received=r.get('received',{}).get('host_ns')
                after=(received>self.stop_observed_ns if isinstance(received,int) and self.stop_observed_ns is not None else None)
                self.mark(r,'reply_unoffered_at_owner_stop' if self.stop_observed_ns is not None else 'reply_unoffered_after_publisher_close',
                    'not_observed_by_publisher_before_closure',received_after_stop=after)
            elif 'batch_id' in r:
                self.mark(r,'dispatched_without_reply_after_close','no_retained_worker_reply')
            else:
                reason=r.get('not_dispatched') or ('no_ready_event' if 'ready_event' not in r else 'no_enqueued_batch_record')
                self.mark(r,'not_dispatched',reason)
            r['publication_outcome']=dict(self.rows[rid])
        if set(self.rows)-set(tracker.requests):raise ValueError('publisher flow without observed request')
        self.finalized=True
        return self.snapshot()

    def snapshot(self):
        counts=Counter(row['state'] for row in self.rows.values())
        unclosed=sum(counts[k] for k in ('published_awaiting_proof','awaiting_publication_retirement','transport_uncertain',
            'proof_invalid','dispatched_without_reply_after_close'))
        return dict(schemaVersion=1,finalized=self.finalized,requests=len(self.rows),
            counts=dict(counts),transitionCounts=dict(self.transitions),unclosed=unclosed,
            stopObservedNs=self.stop_observed_ns,
            records=[dict(self.rows[rid]) for rid in sorted(self.rows)],
            scope='Actual publisher decisions and final host closure; no inferred native completion or worker timing.')
