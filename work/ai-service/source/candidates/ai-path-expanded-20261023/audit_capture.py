"""Audit persisted live continuous pool adoption evidence; never opens the game process."""
import argparse
from collections import Counter
from pathlib import Path
import struct
import run


def audit(out):
    summary=run.read(out/'SUMMARY.json');capture=Path(summary['capture'])
    cap=run.read(capture/'CAPTURE.json');analysis=run.read(capture/'ANALYSIS.json')
    assert cap['restored'] and cap['freed'] and not cap['error'] and not cap['cleanup_error']
    assert run.read(capture/'RESTORE_READBACK.json')['original_windows_match']
    assert not analysis['errors'] and not analysis['pending_at_end'] and not analysis['fxsave_unavailable']
    identity=run.read(capture/'EXPECTATION.json')['identity'];allocation=run.read(capture/'ALLOCATED.json')
    assert run.read(capture/'EXPECTATION.json')['candidate_identity']==run.native.identity()
    assert (capture/'payload.bin').read_bytes()==run.native.payload.build(allocation['allocation_base'],identity['aidll_base'])
    raw=(capture/'events.bin').read_bytes();first=struct.unpack_from('<I',raw)[0] if raw else 1
    stream=run.read(out/'STREAM_EVENTS.json');byseq={e['sequence_extended']:e for e in stream}
    assert len(byseq)==len(stream)
    assert [e['sequence_extended'] for e in stream]==list(range(1,2*len(stream),2))
    assert summary['reader_state']['missed']==0
    last_live=max(byseq,default=0);disk_tail=[];overlap=0
    for i,w in enumerate(struct.iter_unpack('<32I',raw)):
        assert w[0]==first+2*i and w[16]==first+2*i+1
        assert all(w[j]==w[j+16] for j in (1,2,3,4,5,7))
        assert w[1] in run.native.payload.SITES and w[7]==run.native.payload.SITES[w[1]]['rva']
        e=byseq.get(w[0])
        if e is None:
            assert w[0]>last_live,'gap inside live stream'
            e=dict(index=(w[0]-1)//2,sequence=w[0],sequence_extended=w[0],kind=w[1],tid=w[4],
                   rva=w[7],tsc=w[2]+(w[3]<<32),aux=w[22],**dict(zip(run.native.payload.PAYLOAD_FIELDS,w[8:16]+w[24:32])))
            disk_tail.append(e)
        else:overlap+=1
        assert (w[0],w[1],w[4],w[7],w[2]+(w[3]<<32),w[22])==(e['sequence'],e['kind'],e['tid'],e['rva'],e['tsc'],e['aux'])
        assert list(w[8:16]+w[24:32])==[e[f'w{k}'] for k in range(16)]
        byseq[e['sequence_extended']]=e
    assert len(disk_tail)==summary['stream_verification']['disk_not_seen_live']
    assert overlap==summary['stream_verification']['overlap_identical']
    assert len(raw)//128==summary['stream_verification']['disk_retained']
    assert sorted(byseq)==list(range(1,cap['counter'],2))
    # A retained raw ring can begin at release-clear after overwriting its pre.
    # Accept only this exact boundary, backed by the earlier live pre record.
    boundary={}
    if analysis['unmatched']:
        assert first>1 and analysis['unmatched']=={'clear_without_check':1}
        a,b=byseq[first-2],byseq[first]
        assert (a['kind'],b['kind'])==(6,7)
        assert (a['tid'],a['w0'],a['w10'],a['w11'],a['w12']-8)==(b['tid'],b['w0'],b['w10'],b['w11'],b['w12'])
        assert a['w3']==a['w10']
        boundary=dict(release_pre_sequence=first-2,clear_sequence=first,verified=True)
    pending_release={};release_pairs=0
    for e in sorted(byseq.values(),key=lambda e:e['sequence_extended']):
        key=(e['tid'],e['w0'])
        if e['kind']==6 and e['w3']==e['w10']:
            assert key not in pending_release
            pending_release[key]=e
        elif e['kind']==7:
            pre=pending_release.pop(key,None);assert pre is not None
            assert (pre['w10'],pre['w11'],pre['w12']-8)==(e['w10'],e['w11'],e['w12'])
            release_pairs+=1
    assert not pending_release
    before=run.read(out/'before/SNAPSHOT.json');after=run.read(out/'after/SNAPSHOT.json')
    for snap in (before,after):
        assert snap['threads_resumed'] and (snap['pid'],snap['creation_ticks'])==(allocation['pid'],allocation['creation_ticks'])
    maps={}
    for i,e in enumerate(before['maps']):
        rows=(out/'before'/e['files']['polygons']).read_bytes();costs=(out/'before'/e['files']['costs']).read_bytes()
        maps[e['tree'],e['cost_object']]=dict(entry=e,generation=i+1,
            rows=[struct.unpack_from('<BBHI',rows,j) for j in range(0,len(rows),20)],cost_bits=[x[0] for x in struct.iter_unpack('<I',costs)])
    tracker=run.Tracker(maps,identity['aidll_base'])
    requests=run.read(out/'STREAM_REQUESTS.json');replies=run.read(out/'STREAM_REPLIES.json')
    tracker.requests={r['request_id']:r for r in requests}
    tracker.events=stream
    tracker.counters=Counter(summary['counters']);tracker.batches={int(k):v for k,v in run.read(out/'STREAM_BATCHES.json').items()}
    replied=set()
    for r in requests:
        e=byseq[r['request_id']]
        assert e==r['input_event'] and e['kind']==1
        assert (r['resource'],r['tree'],r['cost_object'],r['start'],r['goal'])==(e['w0'],e['w3'],e['w12'],e['w4'],e['w5'])
        assert r['xyz_bits']==[e[f'w{x}'] for x in range(6,12)]
        if r.get('submitted'):
            ready=r['ready_event'];assert ready==byseq[ready['sequence_extended']]
            assert tracker._compatible(r,ready,maps.get((r['tree'],r['cost_object']))) is None
    for envelope in replies:
        rid=envelope['request_id'];r=tracker.requests[rid];answer=envelope['result']
        assert rid not in replied;replied.add(rid)
        assert answer==r['reply'] and envelope['received']==r['received']
        assert r['batch_id']==envelope['batch_id'] and rid in tracker.batches[r['batch_id']]['requests']
        for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
            assert answer[key]==r[key]
    assert len(replied)==summary['counters']['replies']==summary['counters']['dispatched']
    recomputed=tracker.summary(run.read(capture/'CLOCK.json')['estimated_tsc_hz'])
    for key in ('same_aux_received_lead','same_aux_compute_lead','host_submit_to_full_reply'):
        assert recomputed[key]==summary[key]
    versions=run.compare_snapshots(out/'before',out/'after')
    assert versions==summary['map_versions']
    native=run.compare_native(tracker,capture,out,versions)
    assert native==summary['native_comparison']
    inactive=[dict(request_id=r['request_id'],native_epoch=r.get('native_epoch'),canceled=bool(r.get('canceled')),
        retired=bool(r.get('retired')),status=r['reply']['status']) for r in requests if r.get('active_when_host_processed') is False]
    review=dict(passed=True,capture_seconds=cap['elapsed_seconds'],raw_events_checked=len(raw)//128,live_events=len(stream),
        raw_live_overlap_checked=overlap,disk_only_tail_events=len(disk_tail),complete_event_union=len(byseq),
        older_live_events_overwritten_on_disk=sum(e['sequence_extended']<first for e in stream),
        retained_ring_boundary=boundary,complete_release_pairs=release_pairs,
        payload_reconstruction=True,restore_free_readback=True,reply_echo_checked=len(replies),
        batch_count=len(tracker.batches),timings_recomputed=True,bookends_recomputed=True,native_comparison_recomputed=True,
        reply_statuses=dict(Counter(r['result']['status'] for r in replies)),inactive_replies=inactive,
        limits='Pool output/release and every reused-slot proof verified. No native strategy equivalence, FPS or full material epoch acceptance.')
    review['adoption']=run.review_adoption(out,capture,run.read(out/'PUBLISHER.json'),tracker)
    # JSON object keys (slot indices) are strings in the persisted summary.
    review['adoption']=run.read(out/'ADOPTION_REVIEW.json')
    assert review['adoption']==summary['adoption']
    run.save(out/'CAPTURE_REVIEW.json',review);return review



if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path);print(audit(p.parse_args().folder))
