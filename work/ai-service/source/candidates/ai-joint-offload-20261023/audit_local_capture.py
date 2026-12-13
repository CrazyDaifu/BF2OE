"""Offline joint-local audit. Never opens a process or overwrites original reviews."""
import hashlib
import json
from pathlib import Path
import struct
import sys
from collections import Counter

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / 'ai-path-expanded-20261023'
sys.path.insert(0, str(SOURCE))
import run
import review


def audit(session):
    out = session / 'local'
    capture = out / 'capture'
    read = run.read
    summary = read(out / 'SUMMARY.json')
    config = read(session / 'SESSION.json')
    expectation = read(capture / 'EXPECTATION.json')
    allocation = read(capture / 'ALLOCATED.json')
    cap = read(capture / 'CAPTURE.json')
    analysis = read(capture / 'ANALYSIS.json')
    identity = expectation['identity']
    for obj in (cap, allocation):
        assert (obj['pid'], obj['creation_ticks']) == (config['pid'], config['creation_ticks'])
    assert identity['pid'] == config['pid']
    assert identity['aidll_base'] == config['metadata']['local']['aidll_base']
    assert cap['restored'] and cap['freed'] and not cap['error'] and not cap['cleanup_error']
    assert read(capture / 'RESTORE_READBACK.json') == dict(original_windows_match=True, hook_windows=9)
    assert not analysis['errors'] and not analysis['unmatched'] and not analysis['pending_at_end'] and not analysis['fxsave_unavailable']
    for name, expected in config['identity'].items():
        assert hashlib.sha256((HERE.parent / name).read_bytes()).hexdigest() == expected, name
    assert expectation['joint'] is True
    expected_identity = dict(payload_sha256=hashlib.sha256((SOURCE/'payload.py').read_bytes()).hexdigest(),
        owner_sha256=hashlib.sha256((HERE/'local/observer_timed.exe').read_bytes()).hexdigest(),
        mailbox_sha256=hashlib.sha256((SOURCE/'mailbox.py').read_bytes()).hexdigest())
    assert expectation['candidate_identity'] == expected_identity
    expected_payload = bytearray(run.native.payload.build(allocation['allocation_base'], identity['aidll_base']))
    struct.pack_into('<I', expected_payload, 0x58, 1)
    assert (capture/'payload.bin').read_bytes() == expected_payload
    stream = read(out/'STREAM_EVENTS.json')
    raw = (capture/'events.bin').read_bytes()
    assert len(raw) == len(stream)*128
    assert [e['sequence_extended'] for e in stream] == list(range(1, cap['counter'], 2))
    for e, w in zip(stream, struct.iter_unpack('<32I', raw)):
        assert w[0] == e['sequence_extended'] and w[16] == w[0]+1
        assert all(w[j] == w[j+16] for j in (1,2,3,4,5,7))
        assert w[1] in run.native.payload.SITES and w[7] == run.native.payload.SITES[w[1]]['rva']
        assert (w[0],w[1],w[4],w[7],w[2]+(w[3]<<32),w[22]) == (e['sequence'],e['kind'],e['tid'],e['rva'],e['tsc'],e['aux'])
        assert list(w[8:16]+w[24:32]) == [e[f'w{k}'] for k in range(16)]
    assert summary['reader_state']['missed'] == summary['reader_state']['logical_missed'] == 0
    assert summary['reader_state']['final_drained_before_done']
    assert summary['reader_state']['quiescent_counter'] == cap['counter']
    quiet = read(capture/'LOGGER_QUIESCENT.json')
    assert quiet['logger_quiescent'] and quiet['counter'] == cap['counter'] and not quiet['any_adopted']
    assert read(capture/'STOP_REQUESTED.json')['stop_requested']
    publication = read(out/'PUBLISHER.json')
    assert publication['publisher_pin_released']['publisher_done']
    requests = read(out/'STREAM_REQUESTS.json')
    replies = read(out/'STREAM_REPLIES.json')
    batches = {int(k):v for k,v in read(out/'STREAM_BATCHES.json').items()}
    tracker = run.Tracker({}, identity['aidll_base'])
    tracker.requests = {r['request_id']:r for r in requests}
    tracker.events = stream
    tracker.counters = Counter(summary['counters'])
    tracker.batches = batches
    assert len(replies) == len(requests) == summary['counters']['dispatched'] == summary['counters']['replies']
    seen = set()
    byseq = {e['sequence_extended']:e for e in stream}
    for r in requests:
        assert r['input_event'] == byseq[r['request_id']]
        assert r['ready_event'] == byseq[r['ready_event']['sequence_extended']]
    for envelope in replies:
        rid = envelope['request_id']; assert rid not in seen; seen.add(rid)
        r = tracker.requests[rid]; answer = envelope['result']
        assert answer == r['reply'] and envelope['received'] == r['received']
        assert r['batch_id'] == envelope['batch_id'] and rid in batches[r['batch_id']]['requests']
        for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
            assert answer[key] == r[key]
    # Reuse exact packet/plan/output/release verifier, intercept its two saves.
    saved = {}
    old_save = run.save
    run.save = lambda path, value: saved.update({Path(path).name: value})
    try:
        adoption = review.review_pool(out, capture, publication, tracker)
    finally:
        run.save = old_save
    assert json.loads(json.dumps(adoption)) == read(out/'ADOPTION_REVIEW.json') == summary['adoption']
    details = saved['ADOPTION_RECORDS.json']
    assert details == read(out/'ADOPTION_RECORDS.json')
    lengths = [d['node_count'] for d in details if d['outcome'] == 'adopted_output_verified']
    start = read(capture/'JOINT_START.json'); end = read(capture/'JOINT_END.json')
    result = dict(passed=True, pid=config['pid'], creation_ticks=config['creation_ticks'],
        persisted_session_candidate_identity_checked=True, joint_payload_reconstruction=True,
        joint_header_58=1, no_exe_hash=True, capture_seconds=cap['elapsed_seconds'],
        common_formal_seconds=(end['qpc']-start['qpc'])/start['frequency'],
        live_raw_events_checked=len(stream), missed=0, disk_only_tail=0,
        output_and_matching_release_proofs=adoption['output_verified'], published=adoption['published'],
        adopted=adoption['adopted'], nodes=sum(lengths), max_nodes=max(lengths),
        paths_over_32=sum(n>32 for n in lengths), paths_over_64=sum(n>64 for n in lengths),
        paths_over_128=sum(n>128 for n in lengths),
        path_ranges=dict(Counter('2_32' if n<=32 else '33_64' if n<=64 else '65_128' if n<=128 else '129_201' for n in lengths)),
        rejection_reasons=adoption['rejection_reasons'], slot_reuses=adoption['slot_reuses'],
        reply_statuses=dict(Counter(e['result']['status'] for e in replies)),
        cancellation_entries=analysis['cancellation_entries'], cancel_with_local_slot=analysis['cancel_entries_with_local_slot'],
        cancel_release_pairs=analysis['cancel_entry_to_clear_pairs'], complete_release_pairs=analysis['complete_release_pairs'],
        restore_free_readback=True, final_drained_and_quiescent=True, publisher_pin_released=True,
        expanded_coverage=adoption['expanded_coverage'],
        limits='No after snapshot exists; no bookend/map-version claim. Output is checked against external submitted plan, not independent native strategy or final movement route. No full material epoch, long-run/crash or FPS/CPU gain acceptance.')
    old_save(out/'JOINT_CAPTURE_REVIEW.json', result)
    return result


if __name__ == '__main__':
    print(json.dumps(audit(Path(sys.argv[1])), indent=2))
