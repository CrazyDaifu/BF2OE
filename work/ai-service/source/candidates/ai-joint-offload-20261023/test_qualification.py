"""Replay existing joint receipts and check zero-adoption/missing-DONE boundaries."""
import json
from pathlib import Path
from qualification import qualify


def main():
    root = Path(__file__).resolve().parent
    cases = {}
    for p in sorted((root/'fixture-results').glob('*/RESULT.json')):
        r = json.loads(p.read_text())
        cases[r['case']] = qualify(r['summary'], 2, r['case'] == 'stop')
    for name in ('normal', 'grow', 'empty'):
        assert cases[name]['functional_passed'], (name, cases[name])
    assert cases['stop']['status'] == 'stopped'
    for name in ('peer_failure_local', 'peer_failure_cluster'):
        assert cases[name]['status'] == 'failed'
    good = dict(errors=[], restore_free=dict(local=True, cluster=True),
                lanes={k:dict(passed=True, adopted=0) for k in ('local', 'cluster')},
                formal_overlap_seconds=2)
    assert qualify(good, 2)['status'] == 'insufficient'
    good['lanes']['local'] = None
    assert qualify(good, 2)['status'] == 'failed'
    print('6 saved joint results and 2 result-boundary cases passed; no native tests rerun.')


if __name__ == '__main__':
    main()
