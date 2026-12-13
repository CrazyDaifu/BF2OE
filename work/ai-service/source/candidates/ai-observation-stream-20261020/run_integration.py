"""Offline multi-frame observations -> one persistent native worker per mode.

The driver simulates ticks and drains at shutdown. It is not a game callback.
The independent Python oracle checks completed batches against their own inputs.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import subprocess
import time

from observation_stream import ObservationStream, ROOT
from pack_stream import pack


def fixture():
    for frame in range(96):
        epoch, seq = 1 + frame // 48, 1 + frame % 48
        keys = list(range(64))
        if 16 <= frame % 48 < 24:
            keys.remove(5)
        if frame % 3 == 0:
            keys.reverse()
        rows = [{'source_key': f'artificial-{key}', 'sample_valid': True,
                 'team': 1 + (key + frame // 12) % 2,
                 'position_xyz': [((key * 37) % 300) - 150 + frame * .125,
                                  0, ((key * 53) % 300) - 150]}
                for key in keys]
        yield {'scope': 'fixture', 'capture_epoch': epoch, 'sequence': seq,
               'capture_start_ns': seq * 10000000, 'capture_end_ns': seq * 10000000 + 1000,
               'roster_stable': True, 'entities': rows}


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def oracle(batch):
    rows = [row | {'x': f32(row['x']), 'z': f32(row['z'])} for row in batch['entities']]
    result = []
    for actor in rows[:128]:
        friendly, enemy = [], []
        for row in rows:
            if row['observation_token'] == actor['observation_token']:
                continue
            distance = (row['x'] - actor['x']) ** 2 + (row['z'] - actor['z']) ** 2
            if distance <= 80**2:
                (friendly if row['team'] == actor['team'] else enemy).append(
                    (distance, row['observation_token']))
        result.append({'token': actor['observation_token'], 'friendly': len(friendly),
                       'enemy': len(enemy), 'nearest_friendly': min(friendly)[1] if friendly else 0,
                       'nearest_enemy': min(enemy)[1] if enemy else 0})
    return result


def verify(native, records):
    if (native.get('scope') != 'OFFLINE_PERSISTENT_STREAM' or
            native.get('native_integration') is not False):
        raise ValueError('native stream scope mismatch')
    inputs = {(r['worker_batch']['capture_epoch'], r['worker_batch']['sequence']): r['worker_batch']
              for r in records}
    accepted = {(b['epoch'], b['sequence']) for b in native['batches'] if b['submitted']}
    results = [b['completed_result'] for b in native['batches'] if b['completed_result'] is not None]
    if native['drained_result'] is not None:
        results.append(native['drained_result'])
    seen = set()
    for value in results:
        key = value['epoch'], value['sequence']
        if key not in accepted or key in seen:
            raise ValueError('duplicate or unsubmitted result')
        seen.add(key)
        source = inputs[key]
        if value['session'] != native['service_session'] or value['valid'] != 1:
            raise ValueError('session or result validity mismatch')
        if value['queries'] != oracle(source):
            raise ValueError(f'worker differs from independent same-batch oracle: {key}')
        if (value.get('capture_start_ns') != source['capture_start_ns'] or
                value.get('capture_end_ns') != source['capture_end_ns'] or
                value.get('source_scope') != {'fixture': 1, 'runtime_external_observation': 2}[source['source_scope']]):
            raise ValueError('original capture provenance lost')
    if (len(results) != native['completed'] or
            native['submitted'] != native['completed'] + native['stale_discarded'] or
            native['submitted'] + native['busy_dropped'] != len(records)):
        raise ValueError('stream accounting mismatch')
    if not results:
        raise ValueError('no results checked')
    return len(results)


def save(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + '\n', encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--fixture', action='store_true')
    source.add_argument('--input', type=Path, help='trusted raw observations JSONL, no memory collection')
    parser.add_argument('--allow-fixture', action='store_true')
    parser.add_argument('--out-dir', type=Path, required=True)
    args = parser.parse_args()
    out = args.out_dir
    out.mkdir(parents=True, exist_ok=False)
    raw = list(fixture()) if args.fixture else [json.loads(line) for line in
          args.input.read_text(encoding='utf-8-sig').splitlines() if line.strip()]
    stream = ObservationStream(allow_fixture=args.fixture or args.allow_fixture)
    records = [stream.push(row) for row in raw]
    for name, values in [('observations.jsonl', raw), ('stream.jsonl', records)]:
        (out / name).write_text(''.join(json.dumps(r, ensure_ascii=False, allow_nan=False) + '\n'
                                      for r in values), encoding='utf-8')
    wire = out / 'stream.bin'
    wire.write_bytes(pack(records))
    exe = ROOT / 'source/candidates/ai-spatial-service-20261020/demo.exe'
    checks = {}
    for mode in ('thread', 'process'):
        result = subprocess.run([str(exe), '--stream', str(wire.resolve()), mode],
                                check=True, capture_output=True, encoding='utf-8', timeout=30)
        native = json.loads(result.stdout)
        save(out / f'{mode}.json', native)
        count = verify(native, records)
        checks[mode] = {'completed_batches_oracle_checked': count,
                        'submitted': native['submitted'], 'busy_dropped': native['busy_dropped'],
                        'stale_discarded': native['stale_discarded']}
    report = {'scope': 'OFFLINE_PERSISTENT_SERVICE_INTEGRATION', 'input_batches': len(records),
              'stream_id': stream.stream_id, 'checks': checks, 'engine_apply_allowed': False,
              'runtime_collection_performed': False,
              'boundary': 'Artificial frames; native driver sleeps between ticks and drains at shutdown. '
                          'Ready means transport completion, not current native-object eligibility. '
                          'No native AI workload replaced or game performance measured.'}
    save(out / 'RESULT.json', report)
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main()
