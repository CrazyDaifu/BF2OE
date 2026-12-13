"""Persistent, pointer-free observation membership for an AI shadow worker.

Tokens identify continuous membership reported by a producer, NOT native lifetime.
No process reads, engine calls, or permission to apply worker output are provided.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
from pathlib import Path
import sys
import uuid

ROOT = Path(__file__).resolve().parents[3]


def load_normalizer():
    path = ROOT / 'temp/runs/async-ai-capture-20261020/snapshot_adapter.py'
    spec = importlib.util.spec_from_file_location('trusted_observation_normalizer', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.normalize


class ObservationStream:
    """One ordered producer stream; only current membership is retained.

    Invalid records leave state untouched. An epoch change retires all tokens.
    Even within an epoch, absence/reappearance receives a new token. A native
    object recycled under the same source_key without a reported gap cannot be
    detected here; output remains diagnostic-only for exactly this reason.
    """

    def __init__(self, *, allow_fixture=False, normalizer=None):
        self.stream_id = str(uuid.uuid4())
        self.allow_fixture = allow_fixture
        self.normalize = normalizer or load_normalizer()
        self.epoch = None
        self.sequence = None
        self.capture_start = None
        self.capture_end = None
        self.producer = None
        self.members = {}
        self.next_token = 1

    def push(self, raw):
        normalized = self.normalize(raw, allow_fixture=self.allow_fixture)
        batch = normalized['worker_input']
        epoch, sequence = batch['capture_epoch'], batch['sequence']
        producer = (batch['scope'], json.dumps(normalized['host_metadata']['identity'],
                                              sort_keys=True, allow_nan=False))
        same_epoch = self.epoch == epoch
        if self.epoch is not None:
            if epoch < self.epoch:
                raise ValueError('capture epoch regressed')
            if same_epoch:
                if sequence <= self.sequence:
                    raise ValueError('sequence must increase within epoch')
                if producer != self.producer:
                    raise ValueError('producer changed without a new epoch')
                if (batch['capture_start_ns'] < self.capture_start or
                        batch['capture_end_ns'] < self.capture_end):
                    raise ValueError('capture clock regressed within epoch')

        previous = self.members if same_epoch else {}
        members, rows, source_keys = {}, [], {}
        next_token = self.next_token
        for row in batch['entities']:
            key = normalized['host_metadata']['source_key_map'][str(row['sample_id'])]
            token = previous.get(key)
            if token is None:
                if next_token > 0xFFFFFFFF:
                    raise ValueError('observation token exhausted; open a new stream')
                token, next_token = next_token, next_token + 1
            members[key] = token
            source_keys[str(token)] = key
            rows.append({'observation_token': token, 'team': row['team'],
                         'x': row['x'], 'z': row['z']})

        output = {
            'schema_version': 1,
            'scope': 'OBSERVATION_STREAM_SHADOW',
            'engine_apply_allowed': False,
            'worker_batch': {
                'stream_id': self.stream_id, 'capture_epoch': epoch,
                'sequence': sequence, 'source_scope': batch['scope'],
                'capture_start_ns': batch['capture_start_ns'],
                'capture_end_ns': batch['capture_end_ns'],
                'identity_semantics': 'continuous_observation_membership_not_native_lifetime',
                'query_semantics': batch['query_semantics'],
                'entities': rows,
            },
            'host_metadata': {
                'source_key_map': source_keys,
                'rejected': normalized['host_metadata']['rejected'],
                'retired_tokens': sorted(set(self.members.values()) - set(members.values())),
                'native_lifetime_confirmed': False,
                'allowed_consumer': 'diagnostic_shadow_only',
            },
        }
        # Raw current-profile fields stay on the host side; never send these
        # addresses or unconfirmed team encodings to the computation process.
        metadata = normalized['host_metadata']
        if 'raw_fields' in metadata:
            output['host_metadata']['raw_fields_by_token'] = {
                str(members[metadata['source_key_map'][sample]]): fields
                for sample, fields in metadata['raw_fields'].items()
            }
        for key in ('producer_rejected', 'query_group_semantics', 'source_scope'):
            if key in metadata:
                output['host_metadata'][key] = metadata[key]
        if 'capture_clock' in raw:
            output['worker_batch']['capture_clock'] = raw['capture_clock']
        # Commit only after full validation and output construction.
        self.epoch, self.sequence = epoch, sequence
        self.capture_start = batch['capture_start_ns']
        self.capture_end = batch['capture_end_ns']
        self.producer, self.members, self.next_token = producer, members, next_token
        return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path, help='ordered raw observations, one JSON per line')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--allow-fixture', action='store_true')
    args = parser.parse_args()
    if args.input.resolve() == args.output.resolve():
        parser.error('input and output must differ')
    stream = ObservationStream(allow_fixture=args.allow_fixture)
    # Exclusive creation prevents accidentally overwriting an existing capture.
    with args.input.open(encoding='utf-8-sig') as source, args.output.open('x', encoding='utf-8') as target:
        for line_number, line in enumerate(source, 1):
            if not line.strip():
                continue
            try:
                value = stream.push(json.loads(line))
            except (ValueError, TypeError, KeyError) as error:
                raise ValueError(f'line {line_number}: {error}') from error
            target.write(json.dumps(value, ensure_ascii=False, allow_nan=False) + '\n')
    print(json.dumps({'scope': 'OFFLINE_STREAM_CONVERSION', 'output': str(args.output),
                      'stream_id': stream.stream_id, 'engine_apply_allowed': False}))


if __name__ == '__main__':
    main()
