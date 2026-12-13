"""Offline joint-cluster receipt audit; never opens a process."""
from pathlib import Path
import hashlib
import json
import statistics
import struct
import sys

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent/'ai-cluster-pending-20261023'
sys.path.insert(0, str(SOURCE))
import run


def audit(folder):
    folder = Path(folder)
    capture = folder/'formal'
    # This is the jointly pinned owner, while all other files are the original
    # pending candidate. Keep the original exact identity gate and allowlist.
    run.observe.NATIVE = HERE/'cluster'/'observer_timed.exe'
    session = run.read(folder.parent/'SESSION.json')
    joint_owner_hash = hashlib.sha256(run.observe.NATIVE.read_bytes()).hexdigest()
    assert session['identity'][str(run.observe.NATIVE.relative_to(HERE.parent))] == joint_owner_hash
    source = (SOURCE/'audit_capture.py').read_text(encoding='utf-8')
    anchor = "expected=bytearray(run.payload.build(a['allocation_base'],m['aidll_base']))"
    assert source.count(anchor) == 1
    source = source.replace(anchor, anchor+"\n    struct.pack_into('<I',expected,0x58,1)")
    assert source.count("out/'CAPTURE_REVIEW.json'") == 1
    source = source.replace("out/'CAPTURE_REVIEW.json'", "out/'JOINT_CAPTURE_REVIEW.json'")
    namespace = {'__name__': 'joint_offline_cluster_audit'}
    exec(compile(source, str(SOURCE/'audit_capture.py'), 'exec'), namespace)
    report = namespace['audit'](folder)
    read = run.read
    summary = read(capture/'SUMMARY.json')
    requests = read(capture/'REQUESTS.json')
    publications = read(capture/'PUBLICATIONS.json')
    published_ids = {p['request_id'] for p in publications}
    events = read(capture/'STREAM_EVENTS.json')
    replies_not_published = []
    for r in requests:
        if 'reply' in r and r['request_id'] not in published_ids:
            releases = [e for e in events if e['kind'] == 7 and
                        e['w0'] == r['resource'] and e['w10'] == r['owner'] and
                        e['sequence_extended'] > r['request_id']]
            replies_not_published.append(dict(request_id=r['request_id'],
                retired=r.get('retired',False), handled=r.get('handled',False),
                status=r['reply']['status'], received=r['received'],
                matched_release_sequences=[e['sequence_extended'] for e in releases],
                reason='unhandled at stop/final worker drain' if not r.get('handled')
                       else r.get('not_published','stop-race publication rejection inferred from handled=true, no publication and no abort/packet rejection; exact response not persisted')))
    hz = read(capture/'CLOCK.json')['estimated_tsc_hz']
    active = {}; delays = []; pending = 0
    for e in events:
        if e['kind'] == 2 and e['w13']:
            active[e['w0']] = e
        elif e['kind'] == 4 and e['w0'] in active and e['w1'] == 1:
            pending += 1
        elif e['kind'] == 5 and e['w0'] in active:
            ready = active.pop(e['w0'])
            if e['aux'] == ready['aux'] and e['tsc'] >= ready['tsc']:
                delays.append((e['tsc']-ready['tsc'])*1e6/hz)
        elif e['kind'] == 7:
            active.pop(e['w0'],None)
    timing = dict(count=len(delays),median_us=statistics.median(delays),max_us=max(delays))
    for key,value in timing.items():
        assert value == summary['held_ready_to_output'][key]
    assert pending == summary['pending_return_events']
    quiescent = read(capture/'LOGGER_QUIESCENT.json')
    assert quiescent['logger_quiescent'] and not quiescent['any_adopted']
    recovery = read(capture/'recovery.json')
    assert len(recovery['patches']) == 8
    assert summary['reader_state']['final_drained_before_done']
    assert summary['reader_state']['missed'] == 0
    report.update(joint_header_58=1,async_allowlist=read(capture/'ASYNC_POLICY.json')['allowlist'],
        exact_joint_owner_sha256=joint_owner_hash,joint_owner_matches_session_identity=True,
        identity_scope='formal/IDENTITY.json records the base pending owner; SESSION.json separately binds the actual joint owner, checked here.',
        replies_not_published=replies_not_published,same_aux_ready_to_output=timing,
        pending_return_events=pending,logger_quiescent=quiescent,
        restore_patch_count=len(recovery['patches']),final_drain_confirmed=True,
        cancellation_scope='Matched owner release events verified; caller/reason not captured, so cancel cannot be separated from ordinary release.',
        timing_scope='Elapsed includes asynchronous waiting, hooks and scheduling; not pure CPU, timer units or FPS.')
    run.save(folder/'JOINT_CAPTURE_REVIEW.json',report)
    return report


if __name__ == '__main__':
    print(json.dumps(audit(sys.argv[1]),ensure_ascii=False,indent=2))
