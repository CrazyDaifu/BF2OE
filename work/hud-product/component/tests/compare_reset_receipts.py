"""Offline HUD / Lens receipt comparison. A match is evidence, never draw authority."""
import argparse
import json
from pathlib import Path


def records(lines):
    for line in lines:
        if line.startswith('hud_device/v1 ') or 'stage=lens_Reset' in line:
            yield dict(word.split('=', 1) for word in line.split() if '=' in word)


def addresses(row):
    return {int(row.get(k, '0'), 16) for k in ('wrapperDevice', 'device', 'nativeDevice')} - {0}


def compare(hud, lens):
    events = {}
    for row in records(lens):
        if row.get('stage') not in ('lens_Reset_request', 'lens_Reset_return',
                                    'lens_ResetEx_request', 'lens_ResetEx_return'):
            continue
        session = row['PID'] + '_' + row['processStartFileTime']
        for address in addresses(row):
            events.setdefault((session, address), []).append(row)
    for row in records(hud):
        if row.get('stage') != 'first_primary_draw':
            continue
        out = dict(session=row['session'], observation=row['observation'], qpc=row['qpc'],
                   device=row['device'], viewport=row['viewport'], candidate=None)
        pid, created = map(int, row['session'].split('_'))
        prior = sorted((e for e in events.get((row['session'], int(row['device'], 16)), [])
                        if int(e['qpc']) <= int(row['qpc'])), key=lambda e: int(e['qpc']))
        if pid and created and len(prior) >= 2:
            request, result = prior[-2:]
            keys = ('deviceEpoch', 'attempt', 'wrapperDevice', 'device', 'nativeDevice', 'tid')
            if (result['stage'].endswith('_return') and
                    request['stage'] == result['stage'].replace('_return', '_request') and
                    all(request.get(k) == result.get(k) for k in keys) and
                    0 < int(request['qpc']) < int(result['qpc']) < int(row['qpc']) and
                    result['tid'] == row['tid'] and request['nested'] == result['nested'] == '0' and
                    int(result['hr'], 16) == 0 and int(result['generation']) == int(request['generation']) + 1 and
                    int(result['deviceEpoch']) > 0 and int(result['attempt']) > 0 and
                    int(result['back'], 16) == int(row['target'], 16) == int(result['color'], 16) != 0 and
                    result['viewport'] == '0,0,' + row['viewport'].replace('x', ',') and
                    row['ready'] == row['fallbackSafe'] == '1' and row['lost'] == row['quarantined'] == '0'):
                out['candidate'] = {k: result[k] for k in ('deviceEpoch', 'generation', 'attempt', 'qpc', 'depth')}
        yield out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hud', type=Path)
    parser.add_argument('lens', type=Path)
    args = parser.parse_args()
    with args.hud.open(encoding='utf-8-sig', errors='replace') as h, args.lens.open(encoding='utf-8-sig', errors='replace') as l:
        for receipt in compare(h, l):
            print(json.dumps(receipt))
