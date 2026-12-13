import copy
import unittest
from minimal_producer import read_raw_frame
from raw_normalize import normalize, PROFILES, EXE, QUERY
import test_minimal_producer as fixture


class RawTests(unittest.TestCase):
    setUp = fixture.ProducerTests.setUp

    def raw(self):
        identity = {'profile_id': 'BF2-2907+STOCK-4F56', 'exe_sha256': EXE,
                    'aidll_sha256': PROFILES['BF2-2907+STOCK-4F56'],
                    'pid': 123, 'exe_base': self.layout.exe_base,
                    'aidll_base': self.layout.aidll_base, 'process_started_utc': 'test',
                    'exe_path': 'fixture.exe', 'aidll_path': 'fixture.dll'}
        ticks = iter([100, 200])
        return read_raw_frame(self.r, self.layout, epoch=1, sequence=1,
                              identity=identity, profile_gates_passed=True,
                              clock=lambda: next(ticks))

    def test_raw_does_not_filter_team_or_merge_holders(self):
        self.r.put(self.player+0xD8, '<I', 0xFFFFFFFF)
        raw = self.raw()
        self.assertEqual(raw['entities'][0]['team_raw'], 0xFFFFFFFF)
        chain = raw['entities'][0]['host_chain']
        self.assertNotEqual(chain['roster_holder'], chain['controlled_holder'])
        forbidden = self.holder+4
        self.assertFalse(any(a <= forbidden < a+n for a, n in self.r.calls))
        out = normalize(raw)
        self.assertEqual(out['worker_input']['entities'][0]['team'], 1)
        self.assertEqual(out['worker_input']['query_semantics'], QUERY)
        self.assertEqual(out['host_metadata']['raw_fields']['1']['team_raw'], 0xFFFFFFFF)

    def test_each_exact_profile_and_no_cross_pair(self):
        for profile, dll in PROFILES.items():
            raw = self.raw()
            raw['identity'].update(profile_id=profile, aidll_sha256=dll)
            self.assertEqual(len(normalize(raw)['worker_input']['entities']), 1)
            raw['identity']['aidll_sha256'] = '0'*64
            with self.assertRaises(ValueError):
                normalize(raw)

    def test_raw_requires_gates_and_rejects_old_or_interpreted_inputs(self):
        raw = self.raw()
        for mutation in ({'scope': 'runtime_external_observation'},
                         {'profile_gates_passed': False}, {'engine_apply_allowed': True}):
            with self.assertRaises(ValueError):
                normalize(raw | mutation)
        bad = copy.deepcopy(raw)
        bad['entities'][0]['team'] = 1
        out = normalize(bad)
        self.assertEqual(out['worker_input']['entities'], [])
        self.assertIn('raw row contains interpreted native fields', out['host_metadata']['rejected'])

    def test_raw_fixture_optin_and_producer_reject_retention(self):
        raw = self.raw() | {'scope': 'fixture_raw', 'producer_rejected': {'unreadable field': 2}}
        with self.assertRaises(ValueError):
            normalize(raw)
        out = normalize(raw, allow_fixture=True)
        self.assertEqual(out['worker_input']['scope'], 'fixture')
        self.assertEqual(out['host_metadata']['producer_rejected'], {'unreadable field': 2})


if __name__ == '__main__':
    unittest.main()
