"""Audit persisted live asynchronous evidence; never opens the game process."""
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
    assert not analysis['errors'] and not analysis['unmatched'] and not analysis['pending_at_end'] and not analysis['fxsave_unavailable']
    identity=run.read(capture/'EXPECTATION.json')['identity'];allocation=run.read(capture/'ALLOCATED.json')
    assert (capture/'payload.bin').read_bytes()==run.native.payload.build(allocation['allocation_base'],identity['aidll_base'])
    raw=(capture/'events.bin').read_bytes();first=struct.unpack_from('<I',raw)[0]
    stream=run.read(out/'STREAM_EVENTS.json');assert len(raw)==len(stream)*128
    byseq={}
    for i,w in enumerate(struct.iter_unpack('<32I',raw)):
        e=stream[i]
        assert w[0]==first+2*i and w[16]==first+2*i+1
        assert all(w[j]==w[j+16] for j in (1,2,3,4,5,7))
        assert (w[0],w[1],w[4],w[7],w[2]+(w[3]<<32),w[22])==(e['sequence'],e['kind'],e['tid'],e['rva'],e['tsc'],e['aux'])
        assert list(w[8:16]+w[24:32])==[e[f'w{k}'] for k in range(16)]
        byseq[e['sequence_extended']]=e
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
    review=dict(passed=True,capture_seconds=cap['elapsed_seconds'],raw_events_checked=len(stream),
        payload_reconstruction=True,restore_free_readback=True,reply_echo_checked=len(replies),
        batch_count=len(tracker.batches),timings_recomputed=True,bookends_recomputed=True,native_comparison_recomputed=True,
        reply_statuses=dict(Counter(r['result']['status'] for r in replies)),inactive_replies=inactive,
        limits='Only same-AUX deadline evidence; no path adoption, native exactness, FPS or full material epoch acceptance.')
    run.save(out/'CAPTURE_REVIEW.json',review);return review


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path);print(audit(p.parse_args().folder))
