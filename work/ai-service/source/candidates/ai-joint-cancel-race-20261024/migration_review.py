"""Post-stop migration coverage from existing ledgers, never a live sampler.

Request counts, publication attempts and timed owner intervals have different
denominators. None is a CPU share, skipped native cost, or FPS measurement.
"""
from collections import Counter
import json
from pathlib import Path
from flow_ledger import STATES as PUBLISHER_STATES

LANES=('local','cluster')

def _read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))

def _integer(value,label):
    if isinstance(value,bool) or not isinstance(value,int) or value<0:
        raise ValueError('migration review invalid '+label)
    return value

def _require(condition,label):
    if not condition:raise ValueError('migration review ledger mismatch: '+label)

def _key(row):
    return (_integer(row['request_id'],'request_id'),_integer(row['slot'],'slot'),
            _integer(row['cookie'],'cookie'))

def _distribution(values,unknown=0):
    values=sorted(_integer(n,'path node count') for n in values)
    bins=Counter()
    for n in values:
        label=('zero' if n==0 else 'one' if n==1 else '2_to_32' if n<=32 else
               '33_to_64' if n<=64 else '65_to_128' if n<=128 else
               '129_to_201' if n<=201 else '202_to_512' if n<=512 else 'over_512')
        bins[label]+=1
    return dict(known=len(values),unknown=unknown,unit='path_nodes',histogram=dict(bins),
        minimum=values[0] if values else None,median=values[len(values)//2] if values else None,
        maximum=values[-1] if values else None,sum=sum(values))

def _dispatches(lane,r):
    if lane=='local':return int('batch_id' in r)
    # The final request retains only the latest reply, but all successful
    # submissions are retained in attempts, including enabled-overlay retries.
    # batch is assigned before Service.submit() can reject. Only attempts
    # records successful enqueues; a first queue-full request has no attempts.
    return len(r.get('attempts',[]))

def _no_dispatch(r):
    if r.get('not_dispatched'):return str(r['not_dispatched'])
    if 'ready_event' not in r:return 'no_ready_event'
    if r.get('canceled') or r.get('retired'):return 'ready_retired_without_recorded_dispatch'
    return 'reason_not_recorded'

def _reply_class(lane,reply):
    status=reply.get('status')
    if status=='found':
        n=len(reply['polygon_path'] if lane=='local' else reply['nodes'])
        cap=201 if lane=='local' else 512
        if n<2:return 'found_less_than_two_nodes'
        if n>cap:return 'found_over_'+str(cap)+'_node_mailbox_capacity'
        if lane=='local' and reply.get('prepared_status')!='ready':
            return 'found_preparation_not_ready'
        return 'supported_found_shape'
    if status in (('negative_goal',) if lane=='local' else ('disabled_goal','unreachable_cut')):
        return 'supported_finite_terminal_shape'
    return 'not_adoptable_worker_status:'+str(status)

def _analyze(lane,requests,events,publications,proofs,summary,*,
             publication_counters=None,publication_rejections=(),pack_failures=None):
    _require(lane in LANES,'lane')
    by_id={r['request_id']:r for r in requests}
    _require(len(by_id)==len(requests),'duplicate request identity')
    for rid in by_id:_integer(rid,'request identity')
    flow_rows=[r['publication_outcome'] for r in requests if 'publication_outcome' in r]
    if flow_rows:
        _require(lane=='local' and len(flow_rows)==len(requests),'partial or unexpected publisher flow')
        for r in requests:
            flow=r['publication_outcome']
            _require((flow['request_id'],flow['generation'],flow['resource'])==
                (r['request_id'],r.get('generation'),r.get('resource')),'publisher flow request identity')
            _require(flow['state'] in PUBLISHER_STATES,'publisher flow state')
    counters=summary['counters'];observed=len(requests)
    dispatches=sum(_dispatches(lane,r) for r in requests)
    dispatched_requests=sum(_dispatches(lane,r)>0 for r in requests)
    reply_rows=[r for r in requests if 'reply' in r]
    reply_messages=_integer(counters.get('replies',0),'replies')
    _require(dispatches==counters.get('dispatched',0),lane+' dispatch messages')
    _require(observed==summary['requests_seen'],lane+' observed requests')
    _require(len(reply_rows)<=reply_messages<=dispatches,lane+' retained replies/messages')
    event_kinds=Counter(str(e['kind']) for e in events)
    _require(event_kinds.get('1',0)==observed,lane+' input event/request count')
    pubs={_key(p):p for p in publications};proof_index={_key(p):p for p in proofs}
    _require(len(pubs)==len(publications),lane+' duplicate publication')
    _require(len(proof_index)==len(proofs),lane+' duplicate proof')
    _require(set(proof_index)<=set(pubs),lane+' proof without publication')
    _require(all(k[0] in by_id for k in pubs),lane+' publication without observed request')
    proof_by_request={};pub_by_request={};adopted_by_request={}
    for key,p in pubs.items():pub_by_request.setdefault(key[0],[]).append(p)
    for key,p in proof_index.items():
        proof_by_request.setdefault(key[0],[]).append(p)
        if p['adopted']:adopted_by_request.setdefault(key[0],[]).append(p)
        _require(not p.get('native_returned') or p.get('kind')=='native_return',
            'native return requires dedicated proof kind')
        request=by_id[key[0]];flow=request.get('publication_outcome')
        if p.get('kind')=='native_return':
            _require(lane=='local' and not p['adopted'] and not p.get('output') and p['state']==5,
                'native return cannot count as adoption')
            if p.get('native_returned'):
                evidence=request.get('native_returned',{})
                _require(p['reject_reason'] in (256,257) and not p.get('native_retired_unused')
                    and all(evidence.get(k)==p[k] for k in ('slot','cookie','reject_reason')),
                    'native return acknowledgement binding')
        if flow:
            expected=('adopted_terminal' if p.get('kind')=='negative_goal' else 'adopted_success') if p['adopted'] else (
                'native_fallback_returned' if p.get('native_returned') else
                'native_retired_unused' if p.get('native_retired_unused') else 'owner_rejected')
            if p.get('native_retired_unused'):
                _require(not p['adopted'] and p['state']==5 and (p['reject_reason']==10 or
                    (p.get('kind')=='native_return' and p['reject_reason']==11)),
                    'native retired packet cannot count as adoption')
            _require(flow['state']==expected and (flow.get('slot'),flow.get('cookie'))==(p['slot'],p['cookie']),
                'publisher flow verified proof binding')
    _require(all(len(v)==1 for v in adopted_by_request.values()),lane+' request adopted more than once')
    def terminal(p):return p.get('kind')=='negative_goal' if lane=='local' else p['result_kind'] in (1,2)
    success=[p for p in proofs if p['adopted'] and not terminal(p)]
    terminals=[p for p in proofs if p['adopted'] and terminal(p)]
    if lane=='local':
        publication_counters=publication_counters or {}
        _require(publication_counters.get('native_fallback_returned',0)==
            sum(bool(p.get('native_returned')) for p in proofs),lane+' native return fallback counter')
        adoption=summary['adoption']
        totals=dict(successAdopted=len(success),successConsumed=sum(bool(p['output']) for p in success),
            successReleased=publication_counters.get('released',0),terminalAdopted=len(terminals),
            terminalConsumed=publication_counters.get('terminal_consumed',0),
            terminalReleased=publication_counters.get('terminal_released',0))
        expected=dict(successAdopted=adoption['adopted'],successConsumed=adoption['output_verified'],
            successReleased=publication_counters.get('released',0),terminalAdopted=adoption['terminal_adopted'],
            terminalConsumed=adoption['terminal_consumed'],terminalReleased=adoption['terminal_released'])
        _require(publication_counters.get('adopted',0)==len(success),lane+' publisher success counter')
        _require(publication_counters.get('terminal_adopted',0)==len(terminals),lane+' publisher terminal counter')
        expected_published=adoption['published']
    else:
        totals=dict(successAdopted=len(success),successConsumed=sum(p['consumed'] for p in success),
            successReleased=sum(p['released'] for p in success),terminalAdopted=len(terminals),
            terminalConsumed=sum(p['terminal_consumed'] for p in terminals),terminalReleased=sum(p['released'] for p in terminals))
        expected={name:summary[key] for name,key in (('successAdopted','adopted'),
            ('successConsumed','output_verified'),('successReleased','released'),
            ('terminalAdopted','terminal_adopted'),('terminalConsumed','terminal_consumed'),('terminalReleased','terminal_released'))}
        expected_published=summary['published']
    _require(totals==expected,lane+' adopted/consume/release evidence')
    _require(len(publications)==expected_published,lane+' published count')
    _require(totals['successAdopted']==totals['successConsumed']==totals['successReleased'],lane+' successful lifecycle')
    _require(totals['terminalAdopted']==totals['terminalConsumed']==totals['terminalReleased'],lane+' terminal lifecycle')
    no_dispatch=Counter(_no_dispatch(r) for r in requests if not _dispatches(lane,r))
    statuses=Counter(str(r['reply'].get('status')) for r in reply_rows)
    reply_classes=Counter(_reply_class(lane,r['reply']) for r in reply_rows)
    reply_paths=[len(r['reply']['polygon_path'] if lane=='local' else r['reply']['nodes'])
                 for r in reply_rows if r['reply'].get('status')=='found']
    rejected_by_request={r['request_id'] for r in publication_rejections}
    failures=pack_failures or dict(total=0,retained=0,droppedDetails=0,counts={},recent=[])
    failed_by_request={r['requestId']:r for r in failures['recent']}
    reasons=Counter();unclosed=Counter()
    def reason(r):
        rid=r['request_id'];pp=proof_by_request.get(rid,[])
        if pp:
            last=pp[-1]
            if last.get('native_returned'):return 'native_fallback_returned'
            return ('proof_retired_unused' if last['state']==4 and not last['reject_reason'] else
                    'proof_rejected_reason_'+str(last['reject_reason']))
        if rid in pub_by_request:return 'published_without_retained_proof'
        if not _dispatches(lane,r):return 'not_dispatched:'+_no_dispatch(r)
        if r.get('publication_outcome'):
            flow=r['publication_outcome']
            return 'publisher_flow:'+flow['state']+(':'+str(flow['reason']) if flow.get('reason') else '')
        if rid in failed_by_request:return 'pack_failure:'+failed_by_request[rid]['stage']+':'+failed_by_request[rid]['errorType']
        if rid in rejected_by_request:return 'publisher_rejected'
        if r.get('not_published'):return 'packet_rejected'
        if 'reply' not in r:return 'dispatched_without_retained_reply'
        shape=_reply_class(lane,r['reply'])
        if not shape.startswith('supported_'):return shape
        if r.get('active_when_host_processed') is False:return 'inactive_when_reply_processed'
        return 'reply_not_published_reason_unrecorded'
    for r in requests:
        if r['request_id'] in adopted_by_request:continue
        label=reason(r);reasons[label]+=1
        if label in ('published_without_retained_proof','dispatched_without_retained_reply',
                     'reply_not_published_reason_unrecorded','not_dispatched:reason_not_recorded'):
            unclosed[label]+=1
    _require(sum(reasons.values())+len(success)+len(terminals)==observed,lane+' request outcome partition')
    published_paths=[];published_unknown=0;adopted_paths=[]
    for key,p in pubs.items():
        proof=proof_index.get(key)
        is_terminal=(p.get('kind')=='negative_goal' if lane=='local' else proof['result_kind'] in (1,2) if proof else None)
        if is_terminal is True or p.get('kind')=='native_return':continue
        n=p.get('node_count') if lane=='local' else proof.get('node_count') if proof else None
        if n is None:published_unknown+=1
        else:
            published_paths.append(n)
            if proof and proof['adopted']:adopted_paths.append(n)
    return dict(observedRequests=observed,dispatchedRequests=dispatched_requests,
        dispatchedMessages=dispatches,notDispatchedRequests=observed-dispatched_requests,
        notDispatchedByReason=dict(no_dispatch),replyMessages=reply_messages,
        latestReplyRequests=len(reply_rows),latestReplyStatuses=dict(statuses),latestReplyShapeClasses=dict(reply_classes),
        replyMessageStatusesNotRetained=reply_messages-len(reply_rows),
        publications=len(publications),publicationRequests=len(pub_by_request),proofs=len(proofs),
        nativeFallbackReturned=sum(bool(p.get('native_returned')) for p in proofs),
        rejectedProofs=sum(not p['adopted'] and not p.get('native_returned') for p in proofs),publicationsWithoutRetainedProof=len(pubs)-len(proof_index),
        actual=totals,notAdoptedRequests=sum(reasons.values()),notAdoptedByReason=dict(reasons),
        publisherFlow=dict(recordedRequests=len(flow_rows),counts=dict(Counter(row['state'] for row in flow_rows)),
            everyObservedRequestRecorded=bool(flow_rows) and len(flow_rows)==observed),
        unclosedAttribution=dict(unclosed),eventKindCounts=dict(event_kinds),
        pathSizes=dict(latestFoundReplies=_distribution(reply_paths),
            publishedSuccessCandidates=_distribution(published_paths,published_unknown),adoptedSuccess=_distribution(adopted_paths)),
        packFailureEvidence=dict(total=failures['total'],retained=failures['retained'],
            droppedDetails=failures['droppedDetails'],counts=failures['counts']),
        knownChecks=['input events = observed requests','dispatch messages = recorded attempts',
            'proof keys belong to exact request/slot/cookie publications','successful and terminal consumer/release counts match',
            'observed requests partition into success, finite terminal, and explicitly classified non-adoption'])

def _next_directions():
    identity='V022 E896 SHA256 E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81; PE32/i386; RVA'
    return [dict(priority=1,target='local_owned_material_cost_refresh',kind='extend_actual_game_search_coverage',
        current='Owned local A* and successful numeric node preparation already execute in workers; alternate goals/allowed regions are supported owned inputs.',
        entry='48120 -> C97C0/D9900 ready; D9370 material and DA680 selected cost reads; original-owner generation gate',
        missing='Capture a coherent per-request material/cost revision, distinguish material-only from topology/region edits, refresh worker-owned inputs and revalidate original-owner current readset. Endpoint equality is not a full-map epoch.',
        costNeeded='Original 4B4E0 PRE/POST intervals for specifically row/cost-rejected request identities, iteration counts and call frequency; unbound intervals must remain unbound.',
        dictionary=dict(identity=identity,claims=['AI:C494','AI:C495'],level='BYTE/STATIC',
            boundary='Tree owner/destruction, whole material/cost epoch and service provider identity remain incomplete. SOURCE OpenBF2MaterialEpoch is a separate reference.')),
        dict(priority=2,target='bounded_failed_or_late_local_search_contract',kind='research_before_new_terminal_or_pending_policy',
        current='Local is opportunistic and does not hold native searches. Only strict current-state negative_goal is an adopted failure terminal; general blocked/disconnected/limits are not.',
        entry='4B4E0 -> 4B140/44080/A5D0 frontier, D9370 classification, D8EE0 updates; 46C70/B4150 original failure consumer',
        missing='Close native frontier refill/tie/parent-update and finite-failure conditions or establish an independent conservative certificate; bind ready/cancel/owner/release and material revision before any broader terminal or pending hold. Global-min double model is not exact native x87/frontier.',
        costNeeded='Per-status residual original expansion intervals and iteration totals for the same bound request; measure failed/long workload incidence before implementation. Cluster iteration/depth and disconnected without a valid independently owner-checked cut remain unsupported; certified current closure is a fail-fast exception.',
        dictionary=dict(identity=identity,claims=['AI:C495','AI:C496','AI:C497'],level='BYTE/STATIC',
            boundary='No assertion of full native search equivalence, fixed budget latency, new worker safety, or CPU/FPS benefit.'))]

def summarize(session,joint):
    """Read final existing JSON evidence once. Does not write or contact game."""
    session=Path(session);local=session/'local';cluster=session/'cluster/formal'
    lsummary=_read(local/'SUMMARY.json');publication=_read(local/'PUBLISHER.json')
    local_requests=_read(local/'STREAM_REQUESTS.json')
    flow=_read(local/'REQUEST_FLOW.json')
    _require(flow.get('finalized') is True,'publisher flow not finalized')
    flow_index={row['request_id']:row for row in flow['records']}
    expected_flow={r['request_id']:r.get('publication_outcome') for r in local_requests}
    _require(len(flow_index)==len(flow['records'])==flow['requests']==len(local_requests),
        'publisher flow complete request partition')
    _require(flow_index==expected_flow,'publisher flow differs from retained requests')
    _require(flow['counts']==dict(Counter(row['state'] for row in flow['records'])),
        'publisher flow final state counts')
    _require(flow['unclosed']==0,'publisher flow has unresolved response/proof')
    _require(publication['request_flow']['finalized'] is True and
        publication['request_flow']['requests']==flow['requests'] and
        publication['request_flow']['counts']==flow['counts'],'publisher flow summary mismatch')
    local_report=_analyze('local',local_requests,_read(local/'STREAM_EVENTS.json'),
        publication['publications'],publication['proofs'],lsummary,publication_counters=publication['counters'],
        publication_rejections=publication['publication_rejections'],pack_failures=_read(local/'PACK_FAILURES.json'))
    cluster_report=_analyze('cluster',_read(cluster/'REQUESTS.json'),_read(cluster/'STREAM_EVENTS.json'),
        _read(cluster/'PUBLICATIONS.json'),_read(cluster/'PROOFS.json'),_read(cluster/'SUMMARY.json'),
        publication_rejections=_read(cluster/'PUBLISH_REJECTIONS.json'))
    review_path=local/'ADOPTION_REVIEW.json'
    if review_path.exists():
        review=_read(review_path)
        local_report['recordedOriginalAdvanceIntervals']={key:review[key] for key in
            ('instrumented_advance_elapsed','residual_native_by_worker_reply','observed_iteration_deltas','advance_interval_exclusions') if key in review}
        local_report['recordedOriginalAdvanceIntervalScope']='Existing same-AUX paired owner-hook wall intervals, including instrumentation and scheduling. Not pure AI CPU, entire-search cost, or a skipped-work counterfactual; unbound stays unbound.'
    return dict(schemaVersion=1,passed=True,sourceKind='reference-postrun',
        session=str(session),formalOverlapSeconds=joint.get('formal_overlap_seconds'),
        lanes=dict(local=local_report,cluster=cluster_report),nextDirections=_next_directions(),
        alreadyMigrated=['worker local polygon/portal A* candidate search','worker local portal/slope/cost/F32 numeric path preparation',
            'worker cluster selector/portal/pair-cost A* with owned enabled revision','narrow negative_goal/disabled_goal and independent directed-closure certificates subject to current original-owner gates'],
        transportOnly=['dirty-page packet copies','batch operation mutex reuse','proof transport and post-stop analysis'],
        limitations=['Coverage counts are observed requests/messages/proofs, never CPU share, fraction of all AI migrated, or FPS.',
            'A missing reply/proof or unknown non-publication reason is not evidence that native search finished.',
            'Latest retained request reply is not a complete per-revision reply-status history after cluster refresh.',
            'Simple success shapes require local 2..201 or cluster 2..512 nodes; same-polygon and out-of-capacity results are distinct from algorithm failure.',
            'All full validation and original owner/lifetime checks remain; this post-stop module creates no live hooks, polling, fallback, or game writes.'])

def _self_test():
    def row(rid,status=None,*,dispatch=True,nodes=2,lane='local'):
        r=dict(request_id=rid,resource=rid+100)
        if dispatch:r['batch_id' if lane=='local' else 'batch']=rid
        if status:
            r['reply']=dict(status=status,prepared_status='ready',**{('polygon_path' if lane=='local' else 'nodes'):list(range(nodes))})
        return r
    def pub(rid,cookie=None):return dict(request_id=rid,slot=0,cookie=cookie or rid,node_count=2,kind='found')
    def proof(rid,*,terminal=False,adopted=True,cookie=None):
        return dict(request_id=rid,slot=0,cookie=cookie or rid,kind='negative_goal' if terminal else 'found',
            adopted=adopted,output=adopted and not terminal,state=4 if adopted else 5,reject_reason=0 if adopted else 10)
    rows=[row(1,'found'),row(2,'negative_goal',nodes=0),row(3,'disconnected'),
        row(4,dispatch=False),row(5,'found',nodes=1),row(6),row(7,'found'),row(8,'found')]
    rows[3]['not_dispatched']='endpoint_row_changed'
    pubs=[pub(1),dict(pub(2),kind='negative_goal',node_count=0),pub(8)]
    proofs=[proof(1),proof(2,terminal=True),proof(8,adopted=False)]
    summary=dict(requests_seen=8,counters=dict(dispatched=7,replies=6),adoption=dict(
        published=3,adopted=1,output_verified=1,terminal_adopted=1,terminal_consumed=1,terminal_released=1))
    counters=dict(adopted=1,released=1,terminal_adopted=1,terminal_consumed=1,terminal_released=1)
    failures=dict(total=1,retained=1,droppedDetails=0,counts={'success_packet:ValueError':1},
        recent=[dict(requestId=7,stage='success_packet',errorType='ValueError')])
    result=_analyze('local',rows,[dict(kind=1) for r in rows],pubs,proofs,summary,publication_counters=counters,pack_failures=failures)
    assert result['notAdoptedRequests']==6 and result['actual']['successAdopted']==result['actual']['terminalAdopted']==1
    assert result['notAdoptedByReason']['found_less_than_two_nodes']==1
    assert result['unclosedAttribution']=={'dispatched_without_retained_reply':1}
    assert result['notDispatchedByReason']=={'endpoint_row_changed':1}
    # Two publications/replies for one refreshed cluster request, not two searches adopted.
    rr=[row(1,'found',lane='cluster'),row(2,dispatch=False,lane='cluster')]
    rr[0]['attempts']=[{'batch':1},{'batch':2}]
    pp=[dict(pub(1),cookie=1),dict(pub(1),cookie=2)]
    ff=[dict(proof(1,adopted=False),result_kind=0,node_count=2,consumed=0,released=0,terminal_consumed=0),
        dict(proof(1,cookie=2),result_kind=0,node_count=2,consumed=1,released=1,terminal_consumed=0)]
    ss=dict(requests_seen=2,counters=dict(dispatched=2,replies=2),published=2,adopted=1,
        output_verified=1,released=1,terminal_adopted=0,terminal_consumed=0,terminal_released=0)
    cr=_analyze('cluster',rr,[dict(kind=1),dict(kind=1)],pp,ff,ss)
    assert cr['dispatchedRequests']==1 and cr['dispatchedMessages']==2 and cr['replyMessageStatusesNotRetained']==1
    assert cr['notAdoptedByReason']=={'not_dispatched:no_ready_event':1}
    queued=row(1,dispatch=True,lane='cluster')
    queued.update(ready_event={},not_dispatched='worker_queue_full')
    qs=dict(requests_seen=1,counters={},published=0,adopted=0,output_verified=0,released=0,
        terminal_adopted=0,terminal_consumed=0,terminal_released=0)
    qr=_analyze('cluster',[queued],[dict(kind=1)],[],[],qs)
    assert qr['dispatchedMessages']==qr['dispatchedRequests']==0
    assert qr['notDispatchedByReason']=={'worker_queue_full':1}
    assert _distribution([])['maximum'] is None and _distribution([0,1,201,512,513])['histogram']['over_512']==1
    try:_analyze('cluster',rr,[dict(kind=1),dict(kind=1)],pp,ff,dict(ss,adopted=2))
    except ValueError:pass
    else:raise AssertionError('inconsistent ledger accepted')
    return dict(passed=True,checks=['mixed success/terminal/non-dispatch/unsupported/unknown partition',
        'cluster refresh message/request distinction','initial cluster queue-full batch is not an enqueue',
        'zero/empty/capacity distributions','inconsistent lifecycle evidence rejected'])

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--self-test',action='store_true');parser.add_argument('--session',type=Path)
    args=parser.parse_args()
    if args.self_test:print(json.dumps(_self_test(),ensure_ascii=False))
    elif args.session:print(json.dumps(summarize(args.session,_read(args.session/'SUMMARY.json')),ensure_ascii=False,indent=2))
    else:parser.error('use --self-test or --session RESULTS_ROUND')
