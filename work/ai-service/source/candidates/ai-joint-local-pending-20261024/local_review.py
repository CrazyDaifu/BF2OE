"""Reconstruct every external route and verify persisted slot retirement proofs."""
from collections import Counter
import struct
from pathlib import Path
import bridge_support
import runtime_components
HERE=Path(__file__).resolve().parent

def advance_group(pre,post,request,adopted):
    """A bound raw1 hold is distinct from both native and final adoption."""
    if (request.get('async_held') and pre['w1']==post['w1']==1
            and pre['w2']==post['w2']==0):
        return 'pending'
    if adopted:return 'adopted'
    return 'native'

publisher=bridge_support.load('review_local_publisher',HERE/'publisher.py')
RECORD,plan_module,verify_proof=publisher.RECORD,publisher.plan_module,publisher.verify_proof
plan_module=bridge_support.load('review_cost_plan',runtime_components.path('local','plan'))
terminal_mailbox=publisher.terminal_mailbox
mailbox=bridge_support.load('review_local_mailbox',runtime_components.path('local','mailbox'))
mailbox.REASONS.update(runtime_components.MAILBOX_REASONS)


def records(path):
    blob=path.read_bytes();stride=RECORD.size+mailbox.SIZE
    if len(blob)%stride:raise ValueError('incomplete pool journal')
    result={}
    for off in range(0,len(blob),stride):
        slot,cookie,rid=RECORD.unpack_from(blob,off)
        if not 0<=slot<mailbox.SLOT_COUNT or not cookie or rid in result:raise ValueError('invalid/duplicate journal identity')
        data=blob[off+RECORD.size:off+stride]
        if struct.unpack_from('<I',data,4)[0]!=cookie:raise ValueError('journal cookie differs from packet')
        result[rid]=dict(slot=slot,cookie=cookie,request_id=rid,data=data)
    return result


def review_pool(out,folder,publication,tracker):
    import run
    packets=records(out/'PACKETS.bin');proofs=records(out/'PROOFS.bin')
    expected={p['request_id']:p for p in publication['publications']}
    assert set(packets)==set(expected),'packet/published ledger mismatch'
    assert set(proofs).issubset(expected),'unpublished proof'
    final=(folder/'SLOTS.bin').read_bytes()
    assert len(final)==mailbox.SLOT_COUNT*mailbox.SLOT_STRIDE
    pending={e['slot']:e for e in publication['unharvested']};stopped=[]
    for slot in range(mailbox.SLOT_COUNT):
        data=final[slot*mailbox.SIZE:(slot+1)*mailbox.SIZE]
        state,cookie=struct.unpack_from('<2I',data)
        if slot not in pending:
            assert state==0,'unexpected final occupied slot'
            continue
        e=pending[slot];rid=e['request_id'];assert cookie==e['cookie']
        assert rid not in proofs
        if state in (4,5):proofs[rid]=dict(slot=slot,cookie=cookie,request_id=rid,data=data)
        elif state==2:
            assert not struct.unpack_from('<I',data,0xcc)[0]
            stopped.append(rid)
        else:raise ValueError(f'unsafe/incomplete final slot: {slot}, state {state}')
    assert set(expected)==set(proofs)|set(stopped)
    snap=run.read(out/'before/SNAPSHOT.json');geometry={}
    for i,e in enumerate(snap['maps']):geometry[e['tree'],e['cost_object']]=plan_module.load_geometry(out/'before',i)
    base=run.read(folder/'ALLOCATED.json')['allocation_base'];details=[];reasons=Counter();per_slot=Counter()
    adopted=outputs=nodes=terminal_adopted=terminal_consumed=terminal_released=0
    snapshots=words_verified=0
    for rid,packet in packets.items():
        record=expected[rid];assert (record['slot'],record['cookie'])==(packet['slot'],packet['cookie'])
        r=tracker.requests[rid];slot=packet['slot'];per_slot[slot]+=1
        if terminal_mailbox.is_terminal(packet['data']):
            r=publisher.terminal_request(r)
            data=packet['data'];d=terminal_mailbox.decode_terminal(data);answer=r['reply']
            assert record['kind']=='negative_goal' and answer['status']=='negative_goal'
            assert r['start']!=r['goal'] and r['config2c']==r['config30']==0
            assert d['resource']==r['resource'] and d['owner']==r['owner']
            assert d['start']==r['start'] and d['goal']==r['goal']
            assert d['ready_sequence']==r['ready_event']['sequence'] and d['tid']==r['ready_event']['tid']
            assert d['goal_material']==answer['goal_material'] and d['goal_cost_bits']==answer['goal_cost_bits']
            assert d['node_count']==d['result_node']==0
            assert all(struct.unpack_from('<I',data,off)[0]==0 for off in (0x80,0x9c,0xa0,0xa4,0xcc,0xdc,0xec))
            if rid in stopped:
                details.append(dict(request_id=rid,slot=slot,kind='negative_goal',outcome='stopped_unused'));continue
            proof=proofs[rid];assert (proof['slot'],proof['cookie'])==(slot,packet['cookie'])
            final_data=proof['data']
            assert data[4:0x80]==final_data[4:0x80] and data[0xc4:0xcc]==final_data[0xc4:0xcc]
            assert data[0x4400:0x440c]==final_data[0x4400:0x440c]
            assert data[0x441c:0x4420]==final_data[0x441c:0x4420]
            d=terminal_mailbox.verify_terminal(final_data,answer)
            if d['adopt_committed']:
                assert d['release_owner']==r['owner'],d
                terminal_adopted+=1;terminal_consumed+=d['terminal_consumed'];terminal_released+=d['release_count']
                details.append(dict(request_id=rid,slot=slot,kind='negative_goal',outcome='terminal_adopted',
                    terminal_consumed=d['terminal_consumed'],terminal_release_return_pc=d['terminal_release_return_pc']))
            else:
                reasons[d['reject_name']]+=1
                details.append(dict(request_id=rid,slot=slot,kind='negative_goal',outcome='rejected',reason=d['reject_name']))
            continue
        plan=plan_module.build_plan(r,r['reply'],geometry[r['tree'],r['cost_object']],
                                  mailbox.slot_address(base,slot)+mailbox.NODES,r['map_generation'])
        data=packet['data'];u=lambda off:struct.unpack_from('<I',data,off)[0]
        image=bytes.fromhex(plan['node_bytes_hex'])
        assert data[mailbox.NODES:mailbox.NODES+len(image)]==image
        assert u(0x10)==r['ready_event']['sequence'] and u(0xc)==r['ready_event']['tid']
        assert all(u(off)==0 for off in (0x80,0x9c,0xa0,0xa4,0xcc,0xdc,0xec))
        assert [u(mailbox.COSTS+i*8+4) for i in range(u(0x38))]==plan['full_cost_bits']
        words={}
        for span in plan_module.validation_spans(plan)['spans']:
            raw=bytes.fromhex(span['expected_hex'])
            for j in range(0,len(raw),4):words[span['address']+j]=struct.unpack_from('<I',raw,j)[0]
        for pointer,poly,xyz in ((u(0x54),r['start'],r['xyz_bits'][:3]),(u(0x58),r['goal'],r['xyz_bits'][3:])):
            words[pointer+0x10]=poly
            for j,v in enumerate(xyz):words[pointer+0x20+j*4]=v
        assert sorted(words.items())==mailbox.decode_checks(data)
        if rid in stopped:
            details.append(dict(request_id=rid,slot=slot,outcome='stopped_unused'));continue
        proof=proofs[rid];assert (proof['slot'],proof['cookie'])==(slot,packet['cookie'])
        final_data=proof['data']
        assert data[4:0x80]==final_data[4:0x80] and data[0x100:mailbox.OUTPUT_ROWS]==final_data[0x100:mailbox.OUTPUT_ROWS]
        assert data[mailbox.ALT_KEYS:mailbox.REGION_KEYS+mailbox.MAX_CONFIG_KEYS*4]==final_data[mailbox.ALT_KEYS:mailbox.REGION_KEYS+mailbox.MAX_CONFIG_KEYS*4]
        assert u(0xa8)==struct.unpack_from('<I',final_data,0xa8)[0] and u(0xb4)==struct.unpack_from('<I',final_data,0xb4)[0]
        d=verify_proof(final_data,plan,mailbox)
        snapshot=mailbox.verify_snapshot(final_data,mailbox.prepare(plan,r,data))
        snapshots+=int(snapshot['verified']);words_verified+=snapshot.get('word_count',0)
        if d['adopt_committed']:
            adopted+=1;nodes+=plan['node_count'];outputs+=int(d['consume_post_count']>0)
            details.append(dict(request_id=rid,slot=slot,node_count=plan['node_count'],
                                outcome='adopted_output_verified' if d['consume_post_count'] else 'adopted_retired_without_output',
                                consume_count=d['consume_post_count'],adoption_iteration=d['adoption_iteration'],
                                configured=bool(r['config2c'] or r['config30']),
                                alternate_terminal=r['reply']['polygon_path'][-1]!=r['goal'],
                                negative_start=bool(r['ready_event']['w11'] & 0x80000000)))
        else:
            reasons[d['reject_name']]+=1
            details.append(dict(request_id=rid,slot=slot,outcome='rejected',reason=d['reject_name']))
    def timing(key,values):
        a=sorted(p[key] for p in values)
        return dict(count=0) if not a else dict(count=len(a),median_us=a[len(a)//2],p95_us=a[int((len(a)-1)*.95)],max_us=a[-1])
    # These intervals include hooks and scheduling. They are not pure native
    # CPU time, nor a same-request counterfactual for the skipped search.
    adopted_ids={d['request_id'] for d in details if d['outcome'].startswith('adopted_') or d['outcome']=='terminal_adopted'}
    latest={};starts={};elapsed={'adopted':[],'native':[],'pending':[]};iteration_deltas={'adopted':[],'native':[],'pending':[]}
    residual={};last_native={}
    def category(rid):
        r=tracker.requests.get(rid,{})
        reply=r.get('reply',{})
        if reply.get('status')=='found':
            n=len(reply['polygon_path'])
            return 'found_2_32' if n<=32 else 'found_33_64' if n<=64 else 'found_65_128' if n<=128 else 'found_129_201' if n<=201 else 'found_over_201'
        return reply.get('status','unbound')
    hz=run.read(folder/'CLOCK.json')['estimated_tsc_hz'];excluded=Counter()
    for e in tracker.events:
        resource=e['w0'];key=(e['tid'],resource,e['w12'])
        if e['kind']==1:latest[resource]=e['sequence_extended']
        elif e['kind']==3:starts[key]=(e,latest.get(resource))
        elif e['kind']==4:
            pair=starts.pop(key,None)
            if pair is None:excluded['orphan_post']+=1;continue
            pre,rid=pair;group=advance_group(pre,e,tracker.requests.get(rid,{}),rid in adopted_ids)
            last_native[rid]=dict(status=e['w1'],iteration=e['w2'])
            if e['aux']!=pre['aux'] or e['tsc']<pre['tsc']:excluded['cross_aux_or_backwards']+=1;continue
            usec=(e['tsc']-pre['tsc'])*1e6/hz
            elapsed[group].append(usec)
            if group=='native':residual.setdefault(category(rid),[]).append(usec)
            if e['w2']>=pre['w2']:iteration_deltas[group].append(e['w2']-pre['w2'])
    def interval_stats(a):
        a=sorted(a)
        return dict(count=0) if not a else dict(count=len(a),median_us=a[len(a)//2],p95_us=a[int((len(a)-1)*.95)],
                                               max_us=a[-1],sum_us=sum(a))
    blocked=[]
    for rid,r in tracker.requests.items():
        if r.get('reply',{}).get('status')!='blocked':continue
        ready=r.get('ready_event',{})
        blocked.append(dict(request_id=rid,start=r['start'],goal=r['goal'],config2c=r['config2c'],config30=r['config30'],
            ready_start_cost_bits=ready.get('w11'),ready_goal_cost_bits=ready.get('w12'),
            last_observed_native=last_native.get(rid),canceled=bool(r.get('canceled')),retired=bool(r.get('retired'))))
    report=dict(passed=True,published=len(expected),adopted=adopted,output_verified=outputs,
        owner_snapshots_verified=snapshots,owner_snapshot_words_verified=words_verified,
        terminal_adopted=terminal_adopted,terminal_consumed=terminal_consumed,terminal_released=terminal_released,
        expanded_coverage={k:sum(bool(d.get(k)) for d in details) for k in ('adoption_iteration','configured','alternate_terminal','negative_start')},
        adopted_without_output=adopted-outputs,adopted_nodes=nodes,rejected=sum(reasons.values()),
        rejection_reasons=dict(reasons),stopped_unused=len(stopped),proofs_checked=len(proofs),
        per_slot_publications=dict(per_slot),slot_reuses=sum(max(0,n-1) for n in per_slot.values()),
        adoption_fraction_of_published=adopted/len(expected) if expected else None,
        adoption_fraction_of_dispatched=adopted/tracker.counters['dispatched'] if tracker.counters['dispatched'] else None,
        supported_found_replies=sum('reply' in r and r['reply']['status']=='found' and 2<=len(r['reply']['polygon_path'])<=mailbox.MAX_NODES
                                for r in tracker.requests.values()),
        candidate_pack=timing('pack_us',publication['publications']),publisher_rpc=timing('publish_rpc_us',publication['publications']),
        harvest_rpc=timing('harvest_rpc_us',publication['proofs']),
        harvest_rpc_during_sampling=timing('harvest_rpc_us',[p for p in publication['proofs'] if not p['stopping']]),
        instrumented_advance_elapsed={k:interval_stats(v) for k,v in elapsed.items()},
        residual_native_by_worker_reply={k:interval_stats(v) for k,v in residual.items()},
        blocked_request_diagnostics=blocked,
        observed_iteration_deltas={k:dict(count=len(v),sum=sum(v),nonzero=sum(x!=0 for x in v)) for k,v in iteration_deltas.items()},
        advance_interval_exclusions=dict(excluded),
        limits='Route output/release and reuse proofs. No full-map epoch, exact native strategy, CPU savings or FPS acceptance.')
    run.save(out/'ADOPTION_RECORDS.json',details);run.save(out/'ADOPTION_REVIEW.json',report)
    return report
