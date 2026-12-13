"""Fixture memory -> minimal raw producer -> persistent host; no game process."""
import json
from pathlib import Path
import sys
import time
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'ai-minimal-producer-20261020'))
import test_minimal_producer as producer_fixture
from minimal_producer import read_raw_frame
from raw_normalize import normalize
from testkit import Host, ObservationStream


class RawHostTest(unittest.TestCase):
    def test_raw_team_unclassified_and_two_holder_chains_round_trip(self):
        fixture = producer_fixture.ProducerTests()
        fixture.setUp()
        stream = ObservationStream(allow_fixture=True, normalizer=normalize)
        host = Host('process')
        decisions = []
        try:
            for seq in range(1, 17):
                team_raw = 0 if seq < 8 else 0xFFFFFFFF
                fixture.r.put(fixture.player+0xD8, '<I', team_raw)
                raw = read_raw_frame(fixture.r, fixture.layout, epoch=1, sequence=seq,
                                     identity={'fixture': True}, profile_gates_passed=True)
                # This is a fake Reader, explicitly downgraded before normalization.
                raw['scope'] = 'fixture_raw'
                value = stream.push(raw)
                self.assertEqual(value['worker_batch']['source_scope'], 'fixture')
                self.assertEqual(value['worker_batch']['query_semantics'], 'unclassified_xz_proximity_no_team_semantics')
                self.assertEqual(value['worker_batch']['entities'][0]['team'], 1)
                token = str(value['worker_batch']['entities'][0]['observation_token'])
                fields = value['host_metadata']['raw_fields_by_token'][token]
                self.assertEqual(fields['team_raw'], team_raw)
                self.assertNotEqual(fields['host_chain']['roster_holder'], fields['host_chain']['controlled_holder'])
                tick = host.tick(value)
                self.assertFalse(tick['engine_apply_allowed'])
                decisions.append(tick['decision'])
                time.sleep(.01)
        finally:
            host.close()
        self.assertEqual(host.process.returncode, 0)
        self.assertIn('DiagnosticAccepted', decisions)
        # Raw field changes do not introduce faction filtering into geometry.
        self.assertNotIn('Team', decisions)


if __name__ == '__main__':
    unittest.main()
