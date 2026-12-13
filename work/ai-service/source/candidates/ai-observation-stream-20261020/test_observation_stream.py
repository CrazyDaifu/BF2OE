import copy
import unittest

from observation_stream import ObservationStream


def record(sequence=1, keys=('a', 'b'), epoch=1):
    return {'scope': 'fixture', 'capture_epoch': epoch, 'sequence': sequence,
            'capture_start_ns': sequence * 100, 'capture_end_ns': sequence * 100 + 10,
            'roster_stable': True,
            'entities': [{'source_key': key, 'team': 1 + i % 2, 'sample_valid': True,
                          'position_xyz': [i * 10, 0, i * 20]}
                         for i, key in enumerate(keys)]}


def tokens(output):
    return {key: int(token) for token, key in output['host_metadata']['source_key_map'].items()}


class StreamTests(unittest.TestCase):
    def setUp(self):
        self.stream = ObservationStream(allow_fixture=True)

    def test_stable_membership_with_reorder_and_movement(self):
        first = tokens(self.stream.push(record()))
        second = record(2, ('b', 'a'))
        second['entities'][0]['position_xyz'] = [300, 0, -500]
        self.assertEqual(first, tokens(self.stream.push(second)))

    def test_gap_retires_and_reappearance_never_revives(self):
        old = tokens(self.stream.push(record()))
        gap = self.stream.push(record(2, ('b',)))
        self.assertEqual(gap['host_metadata']['retired_tokens'], [old['a']])
        new = tokens(self.stream.push(record(3)))
        self.assertGreater(new['a'], old['a'])
        self.assertEqual(new['b'], old['b'])

    def test_epoch_retires_all_and_allows_sequence_clock_reset(self):
        old = tokens(self.stream.push(record(50)))
        output = self.stream.push(record(1, epoch=2))
        self.assertEqual(output['host_metadata']['retired_tokens'], sorted(old.values()))
        self.assertTrue(set(tokens(output).values()).isdisjoint(old.values()))

    def test_sequence_or_epoch_regression_rejected_without_state_change(self):
        self.stream.push(record(2, epoch=2))
        before = copy.deepcopy(self.stream.__dict__)
        for raw in (record(2, epoch=2), record(1, epoch=2), record(3, epoch=1)):
            with self.assertRaises(ValueError):
                self.stream.push(raw)
            self.assertEqual(before, self.stream.__dict__)

    def test_bad_capture_does_not_retire_members(self):
        old = tokens(self.stream.push(record()))
        broken = record(2, ()) | {'roster_stable': False}
        with self.assertRaises(ValueError):
            self.stream.push(broken)
        self.assertEqual(old, tokens(self.stream.push(record(2))))

    def test_invalid_row_retires_only_observation_membership(self):
        old = tokens(self.stream.push(record()))
        raw = record(2)
        raw['entities'][0]['sample_valid'] = False
        output = self.stream.push(raw)
        self.assertEqual(output['host_metadata']['retired_tokens'], [old['a']])
        self.assertEqual(output['host_metadata']['rejected'], {'invalid_sample': 1})

    def test_clock_regression(self):
        self.stream.push(record(3))
        bad = record(4) | {'capture_start_ns': 200, 'capture_end_ns': 250}
        with self.assertRaises(ValueError):
            self.stream.push(bad)

    def test_producer_change_requires_epoch(self):
        self.stream.push(record())
        # Fixture metadata is still bound consistently; not an identity verifier.
        bad = record(2) | {'identity': {'producer': 'different'}}
        with self.assertRaises(ValueError):
            self.stream.push(bad)
        self.stream.push(bad | {'capture_epoch': 2})

    def test_empty_batch_retires_members(self):
        old = tokens(self.stream.push(record()))
        output = self.stream.push(record(2, ()))
        self.assertEqual(output['worker_batch']['entities'], [])
        self.assertEqual(output['host_metadata']['retired_tokens'], sorted(old.values()))

    def test_token_exhaustion_is_transactional(self):
        self.stream.next_token = 0xFFFFFFFF
        with self.assertRaises(ValueError):
            self.stream.push(record())
        self.assertEqual(self.stream.next_token, 0xFFFFFFFF)
        self.assertEqual(self.stream.members, {})

    def test_new_stream_never_matches_previous_session(self):
        other = ObservationStream(allow_fixture=True)
        self.assertNotEqual(self.stream.stream_id, other.stream_id)

    def test_no_native_lifetime_or_apply_claim(self):
        output = self.stream.push(record())
        self.assertFalse(output['engine_apply_allowed'])
        self.assertFalse(output['host_metadata']['native_lifetime_confirmed'])
        self.assertNotIn('source_key', str(output['worker_batch']))
        self.assertNotIn('generation', str(output['worker_batch']['entities']))
        self.assertNotIn('alive', str(output['worker_batch']['entities']))

    def test_fixture_opt_in_and_current_runtime_profile_stays_rejected(self):
        with self.assertRaises(ValueError):
            ObservationStream().push(record())
        with self.assertRaises(ValueError):
            self.stream.push(record() | {'scope': 'runtime_external_observation',
                                         'identity': {'exe_sha256': '2907AED2'}})


if __name__ == '__main__':
    unittest.main()
