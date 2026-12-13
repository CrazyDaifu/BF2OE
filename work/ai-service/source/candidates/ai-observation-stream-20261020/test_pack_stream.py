import copy
import math
import unittest

from observation_stream import ObservationStream
from pack_stream import pack, HEADER, BATCH, ROW
from test_observation_stream import record


class PackTests(unittest.TestCase):
    def records(self):
        stream = ObservationStream(allow_fixture=True)
        return [stream.push(record(1)), stream.push(record(2, ('b', 'a'))),
                stream.push(record(1, epoch=2))]

    def test_wire_shape_and_original_capture_time(self):
        records = self.records()
        payload = pack(records)
        self.assertEqual(HEADER.unpack_from(payload), (b'B2STRM01', 1, 3))
        self.assertEqual(BATCH.unpack_from(payload, HEADER.size), (1, 1, 2, 1, 100, 110))
        self.assertEqual(len(payload), HEADER.size + 3 * (BATCH.size + 2 * ROW.size))

    def test_reject_bad_metadata_without_emitting_partial_wire(self):
        for field, value in [('stream_id', 'bad'), ('source_scope', 'GAME_RUNTIME'),
                             ('sequence', 0), ('capture_end_ns', 0),
                             ('identity_semantics', 'native_generation')]:
            with self.subTest(field=field):
                records = self.records()
                records[0]['worker_batch'][field] = value
                with self.assertRaises(ValueError):
                    pack(records)

    def test_bad_rows(self):
        for field, value in [('team', 0), ('observation_token', 0), ('x', math.nan),
                             ('z', True), ('x', 1e7)]:
            with self.subTest(field=field, value=value):
                records = self.records()
                records[0]['worker_batch']['entities'][0][field] = value
                with self.assertRaises(ValueError):
                    pack(records)

    def test_mixed_streams_and_duplicate_batch_rejected(self):
        records = self.records()
        records[1]['worker_batch']['stream_id'] = ObservationStream().stream_id
        with self.assertRaises(ValueError):
            pack(records)
        with self.assertRaises(ValueError):
            pack([self.records()[0]] * 2)

    def test_duplicate_token(self):
        records = self.records()
        rows = records[0]['worker_batch']['entities']
        rows.append(copy.deepcopy(rows[0]))
        with self.assertRaises(ValueError):
            pack(records)

    def test_token_reuse_after_gap_rejected(self):
        records = self.records()
        records[1]['worker_batch']['entities'] = []
        records[2]['worker_batch']['entities'][0]['observation_token'] = 1
        with self.assertRaises(ValueError):
            pack(records)

    def test_native_apply_envelope_rejected(self):
        records = self.records()
        records[0]['engine_apply_allowed'] = True
        with self.assertRaises(ValueError):
            pack(records)


if __name__ == '__main__':
    unittest.main()
