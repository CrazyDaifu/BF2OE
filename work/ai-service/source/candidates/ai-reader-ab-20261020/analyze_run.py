"""Recheck completed ABBA ticks against the saved four-phase report."""
from collections import Counter
import json
from pathlib import Path
import sys
from compare_readers import comparison, stats


def main():
    root = Path(sys.argv[1]).resolve()
    original = json.loads((root/'READER_AB_RESULT.json').read_text(encoding='utf-8-sig'))
    assert original['exit_code'] == 0
    order = [p['backend'] for p in original['phases']]
    assert order in (['narrow', 'bulk', 'bulk', 'narrow'], ['bulk', 'native', 'native', 'bulk'])
    baseline, candidate = order[:2]
    first_identity = original['phases'][0]['live']['identity']
    phases = []
    total_decisions = Counter()
    for phase in original['phases']:
        assert phase['live']['identity'] == first_identity
        folder = root/Path(phase['directory']).name
        ticks = [json.loads(line) for line in (folder/'host-ticks.jsonl').read_text(encoding='utf-8').splitlines()]
        decisions = Counter(row['decision'] for row in ticks)
        checked = 0
        ages = []
        for row in ticks:
            if row['result_sequence'] is not None:
                assert row['same_batch_oracle'] is True and row['current_observed_oracle'] is True
                assert row['decision'] == 'RefinedDiagnostic'
                assert 0 <= row['capture_age_ms'] <= 100
                checked += 1
                ages.append(row['capture_age_ms'])
        assert dict(decisions) == phase['live']['decisions']
        assert len(ticks) == phase['live']['counters']['captured_batches']
        total_decisions.update(decisions)
        phases.append(dict(directory=str(folder), backend=phase['backend'], ticks=len(ticks),
                           checked=checked, decisions=dict(decisions), capture_age_ms=stats(ages),
                           producer_rejected=phase['live']['producer_rejected']))
    fresh = comparison(phases)
    assert fresh == original['comparison']
    old, new = fresh[baseline], fresh[candidate]
    prefix = candidate+'_over_'+baseline+'_median_'
    result = dict(scope='ACTUAL_GAME_ABBA_ANALYSIS', identity=first_identity, phases=phases,
                  decisions=dict(total_decisions), comparison=fresh,
                  baseline=baseline, candidate=candidate,
                  median_capture_reduction_percent=100*(1-fresh[prefix+'capture_time']),
                  median_read_call_reduction_percent=100*(1-fresh[prefix+'read_calls']),
                  requested_byte_ratio=new['requested_bytes']['sum']/old['requested_bytes']['sum'],
                  total_capture_wall_saving_ms=old['capture_ms']['sum']-new['capture_ms']['sum'],
                  verdict='All completed geometry/age gates passed; performance is listed separately for review.',
                  limits='Different live windows; no atomic snapshot proof, complete world coverage, CPU-time or FPS gain. No native AI work replaced.')
    if prefix+'capture_controller_time' in fresh:
        result['median_controller_reduction_percent'] = 100*(1-fresh[prefix+'capture_controller_time'])
        result['total_controller_wall_saving_ms'] = old['capture_controller_ms']['sum']-new['capture_controller_ms']['sum']
    (root/'LIVE_ANALYSIS.json').write_text(json.dumps(result, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    print(json.dumps({k: result[k] for k in ('decisions', 'median_capture_reduction_percent',
          'median_read_call_reduction_percent', 'requested_byte_ratio', 'total_capture_wall_saving_ms',
          'median_controller_reduction_percent', 'total_controller_wall_saving_ms') if k in result}, indent=2))


if __name__ == '__main__':
    main()
