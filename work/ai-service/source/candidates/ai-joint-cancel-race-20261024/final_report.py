"""Read-only combined report after the native owners and debugger have ended."""
from collections import Counter
import json
from pathlib import Path


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def collect(root, diagnostic):
    root = Path(root)
    sessions = []
    for value in diagnostic['lifecycle_results']:
        path = Path(value)
        if not (path/'RESULT.json').exists():
            continue
        result = read(path/'RESULT.json')
        for entry in result.get('rounds', []):
            session = Path(entry['session'])
            if not (session/'COVERAGE.json').exists():
                sessions.append(dict(session=str(session), status=entry.get('status'), coverage_available=False))
                continue
            coverage = read(session/'COVERAGE.json')
            for lane in ('local', 'cluster'):
                folder = session/lane
                formal = folder/('capture' if lane == 'local' else 'formal')
                summary = read(folder/'SUMMARY.json')
                data = coverage['lanes'][lane]
                allocation = read(formal/'ALLOCATED.json')
                data['allocation_base'] = allocation['allocation_base']
                data['above_2g'] = allocation['allocation_base'] >= 0x80000000
                data['missed_ring_slots'] = summary['reader_state'].get('missed', 0)
                if lane == 'local':
                    events = read(folder/'STREAM_EVENTS.json')
                    requests = read(folder/'STREAM_REQUESTS.json')
                    data['navigation_cancel_entries'] = sum(e['kind'] == 8 for e in events)
                    data['canceled_requests'] = sum(bool(r.get('canceled')) for r in requests)
                    data['slot_reuses'] = summary['adoption']['slot_reuses']
                else:
                    publications = read(formal/'PUBLICATIONS.json')
                    counts = Counter(p['slot'] for p in publications)
                    data['slot_reuses'] = sum(max(0, n-1) for n in counts.values())
                    data['pending_advance_skips'] = summary['hold_advance_skips']
            sessions.append(dict(session=str(session), status=entry['status'], coverage_available=True, **coverage))
    debugger_file = root/'debugger/CAPTURE.json'
    debugger = read(debugger_file) if debugger_file.exists() else None
    av = [read(p) for p in (root/'debugger').glob('exception_*.json') if read(p).get('code') == 0xC0000005]
    passed = (bool(sessions) and all(s['status'] == 'passed' and s['coverage_available'] for s in sessions)
        and diagnostic['lifecycle_exit'] == 0 and diagnostic['collector_exit'] == 0
        and diagnostic['target_alive'] is True and not diagnostic['capture_lost'] and not av
        and bool(debugger and debugger.get('detach_ok')))
    return dict(passed=passed, sessions=sessions, access_violation_records=len(av),
        debugger_detached=bool(debugger and debugger.get('detach_ok')), target_alive=diagnostic['target_alive'],
        limitation='Finite joint functional/communication exercise. Rare branches require observed counters; no FPS or seamless map lifecycle acceptance.')
