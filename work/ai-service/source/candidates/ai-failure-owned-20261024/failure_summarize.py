"""Pure offline coverage from committed variant26 local events.

No game access, no code generation or hooks. Worker statuses describe the owned
model, and are deliberately separate from original resource raw-status fields.
The current ring does not capture the branch into 4B6BA: its failure cause is
unknown even when a captured limit happens to equal the counter.
"""
from collections import Counter


def _seq(event):
    for key in ('sequence_extended', 'sequence'):
        if key in event:
            return int(event[key])
    raise ValueError('committed stream event lacks sequence')


def summarize(requests, events):
    """Return JSON-ready coverage; caller inputs are never changed.

    Inputs are STREAM_REQUESTS.json and STREAM_EVENTS.json arrays. Request IDs
    are bound to their original input-event sequence, not just reusable resource
    pointers/owner tokens. Unassociated beginning/end records stay unknown.
    """
    rows, by_input = {}, {}
    for request in requests:
        rid = int(request['request_id'])
        if rid in rows:
            raise ValueError('duplicate request identity')
        input_sequence = _seq(request['input_event'])
        if input_sequence in by_input:
            raise ValueError('duplicate input sequence')
        reply = request.get('reply') or {}
        if reply and (int(reply['request_id']) != rid or
                      int(reply['generation']) != int(request['generation'])):
            raise ValueError('worker reply identity mismatch')
        row = dict(request_id=rid, input_sequence=input_sequence,
            resource=int(request['resource']), worker_status=reply.get('status','no_reply'),
            start=request.get('start'), goal=request.get('goal'),
            config2c=request.get('config2c'), config30=request.get('config30'),
            selected_start_cost_bits=(request.get('ready_event') or {}).get('w11'),
            selected_goal_cost_bits=(request.get('ready_event') or {}).get('w12'),
            native_advance_pairs=0, captured_iteration_delta=0,
            native_path_expand_calls=0, output_status_observations=[],
            observed_raw3=False, observed_raw4=False,
            canceled=False, retired=False,
            last_observed=None, failure_reason='unknown')
        rows[rid] = row
        by_input[input_sequence] = request
    active, pending = {}, {}
    unbound, anomalies = Counter(), Counter()
    previous = -1

    def identity_ok(event, request):
        inp = request['input_event']
        same = (event['w0'],event.get('w7'),event.get('w8')) == (
            request['resource'],inp.get('w2'),inp.get('w3'))
        return same and (event['kind']==7 or event.get('w3')==inp.get('w1'))

    for event in events:
        seq, kind = _seq(event), int(event['kind'])
        if seq <= previous:
            raise ValueError('events must have strictly increasing committed sequence')
        previous = seq
        if kind == 8:  # navigation object, not resource; binding is in request.canceled
            continue
        resource = int(event['w0'])
        if kind == 1:
            request = by_input.get(seq)
            if request is None:
                active.pop(resource,None); unbound['input'] += 1; continue
            if resource != request['resource']:
                raise ValueError('input event resource identity mismatch')
            if resource in active:
                anomalies['new_input_without_observed_clear'] += 1
            active[resource] = request
        request = active.get(resource)
        if request is None:
            unbound[str(kind)] += 1; continue
        row = rows[request['request_id']]
        if kind in (3,4,5,6,7,9) and not identity_ok(event,request):
            anomalies['resource_manager_tree_changed'] += 1; continue
        if kind in (3,4,5,6,7,9):
            # These are captured fields, not a failure/cancellation cause proof.
            row['last_observed'] = dict(sequence=seq,kind=kind,
                raw_status=int(event['w1']),iteration=int(event['w2']),
                max_iterations=int(event.get('w5',0)),max_depth=int(event.get('w6',0)),
                result_pointer=int(event.get('w4',0)))
            row['observed_raw3'] |= event['w1']==3
            row['observed_raw4'] |= event['w1']==4
        if kind == 3:
            key=(int(event['tid']),resource,int(event['w12']))
            if key in pending: anomalies['overlapping_advance'] += 1
            pending[key]=(request['request_id'],event)
        elif kind == 4:
            key=(int(event['tid']),resource,int(event['w12']))
            before=pending.pop(key,None)
            if before is None or before[0] != request['request_id']:
                unbound['advance_post'] += 1; continue
            row['native_advance_pairs'] += 1
            row['captured_iteration_delta'] += (int(event['w2'])-int(before[1]['w2']))&0xFFFFFFFF
        elif kind == 5:
            row['native_path_expand_calls'] += 1
        elif kind == 9:
            row['output_status_observations'].append(int(event['w1']))
        elif kind == 6:
            canceled=request.get('canceled')
            if canceled and _seq(canceled)==seq:
                # The controller already binds the cancel caller; require its
                # exact committed release-check record in this generation.
                if all(canceled.get(k)==event.get(k) for k in ('kind','w0','w1','w2','w3','w7','w8','w10','w11')):
                    row['canceled']=True
                else:
                    anomalies['cancel_binding_mismatch'] += 1
        elif kind == 7:
            row['retired']=True
            active.pop(resource,None)

    failures=[r for r in rows.values() if r['worker_status'] in ('blocked','disconnected')]
    by_worker={}
    for status in sorted({r['worker_status'] for r in rows.values()}):
        selected=[r for r in rows.values() if r['worker_status']==status]
        last=Counter(str(r['last_observed']['raw_status']) if r['last_observed'] else 'unknown' for r in selected)
        by_worker[status]=dict(requests=len(selected),last_observed_raw=dict(last),
            canceled=sum(r['canceled'] for r in selected),retired=sum(r['retired'] for r in selected),
            observed_raw3=sum(r['observed_raw3'] for r in selected),observed_raw4=sum(r['observed_raw4'] for r in selected),
            path_expand_calls=sum(r['native_path_expand_calls'] for r in selected),
            advance_pairs=sum(r['native_advance_pairs'] for r in selected),
            captured_iteration_delta=sum(r['captured_iteration_delta'] for r in selected))
    return dict(schema=1,request_count=len(rows),event_count=len(events),by_worker_status=by_worker,
        model_failures=failures,unbound_event_counts=dict(unbound),anomalies=dict(anomalies),
        pending_advance_pairs=len(pending),
        observed_native_success_after_model_failure=sum(r['native_path_expand_calls']>0 for r in failures),
        raw3_failure_causes='unknown: no 4B6BA branch reason is captured; limit equality alone is not a cause proof',
        limits=['Coverage from committed local ring and bound request identities only',
                'Worker blocked/disconnected is not a native terminal status or permission to adopt failure',
                'Canceled while raw1 is not proof of eventual native failure',
                'raw4 wrapper return can occur without writing resource.status=4; absence in the ring does not exclude it',
                'No complete material/cost/geometry epoch, independent native search equivalence or FPS conclusion'])

