"""Pack diagnostic observation-stream JSONL for the persistent native service demo."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import struct
import uuid

HEADER = struct.Struct('<8sII')
BATCH = struct.Struct('<IIIIQQ')
ROW = struct.Struct('<IIff')
SCOPES = {'fixture': 1, 'runtime_external_observation': 2}


def integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'invalid {name}')
    return value


def pack(records):
    if not 1 <= len(records) <= 10000:
        raise ValueError('batch count outside 1..10000')
    payload = bytearray(HEADER.pack(b'B2STRM01', 1, len(records)))
    stream_id, last_epoch, last_sequence, last_start, last_end = None, 0, 0, 0, 0
    live_tokens, retired_tokens = set(), set()
    source_scope = None
    for record in records:
        if (record.get('schema_version') != 1 or record.get('scope') != 'OBSERVATION_STREAM_SHADOW'
                or record.get('engine_apply_allowed') is not False):
            raise ValueError('unsupported stream envelope/apply boundary')
        batch = record['worker_batch']
        current_stream = str(uuid.UUID(batch['stream_id']))
        if stream_id is not None and current_stream != stream_id:
            raise ValueError('mixed producer streams')
        stream_id = current_stream
        if (batch.get('identity_semantics') != 'continuous_observation_membership_not_native_lifetime'
                or batch.get('query_semantics') != 'xz_proximity_only_not_alive_visible_or_reachable'):
            raise ValueError('unsupported observation semantics')
        epoch = integer(batch['capture_epoch'], 1, 0xFFFFFFFF, 'epoch')
        sequence = integer(batch['sequence'], 1, 0xFFFFFFFF, 'sequence')
        if epoch < last_epoch or epoch == last_epoch and sequence <= last_sequence:
            raise ValueError('unordered stream')
        start = integer(batch['capture_start_ns'], 0, 2**63-1, 'capture start')
        end = integer(batch['capture_end_ns'], start, 2**63-1, 'capture end')
        if epoch == last_epoch and (start < last_start or end < last_end):
            raise ValueError('capture clock regressed')
        scope = SCOPES.get(batch.get('source_scope'))
        if scope is None:
            raise ValueError('unsupported source scope')
        if epoch == last_epoch and scope != source_scope:
            raise ValueError('source scope changed without epoch')
        rows = batch['entities']
        if not isinstance(rows, list) or len(rows) > 256:
            raise ValueError('entity count outside capacity')
        packed_rows, current_tokens = bytearray(), set()
        for row in rows:
            token = integer(row['observation_token'], 1, 0xFFFFFFFF, 'observation token')
            team = integer(row['team'], 1, 2, 'team')
            if token in current_tokens:
                raise ValueError('duplicate observation token')
            if token in retired_tokens or (epoch != last_epoch and token in live_tokens):
                raise ValueError('retired observation token reused')
            current_tokens.add(token)
            x, z = row['x'], row['z']
            if any(type(v) not in (float, int) or not math.isfinite(v) or abs(v) > 1e6 for v in (x, z)):
                raise ValueError('invalid coordinates')
            packed_rows.extend(ROW.pack(token, team, x, z))
        retired_tokens |= live_tokens - current_tokens
        payload.extend(BATCH.pack(epoch, sequence, len(rows), scope, start, end))
        payload.extend(packed_rows)
        live_tokens = current_tokens
        last_epoch, last_sequence, last_start, last_end = epoch, sequence, start, end
        source_scope = scope
    return bytes(payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    records = [json.loads(line) for line in args.input.read_text(encoding='utf-8-sig').splitlines() if line.strip()]
    payload = pack(records)
    with args.output.open('xb') as output:
        output.write(payload)
    print(json.dumps({'scope': 'OFFLINE_STREAM_PACK', 'bytes': len(payload),
                      'batches': len(records), 'engine_apply_allowed': False}))


if __name__ == '__main__':
    main()
