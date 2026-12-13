"""Real native collector and RPM, artificial target; no BF2 profile/runtime proof."""
import json
import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent/'ai-native-reader-20261020'),
               str(HERE.parent/'ai-shadow-host-20261020'),
               str(HERE.parent/'ai-shadow-p1-20261020')]
from test_native_reader import NativeFixture
from native_capture_bridge import NativeCapture
import testkit
import runtime_gate
import windows_reader
import raw_normalize
from windows_reader import ProcessReader
from minimal_producer import Layout
from bulk_producer import read_raw_frame
from game_test import summarize


class BridgeTests(unittest.TestCase):
    def setUp(self):
        self.fixture = NativeFixture()
        self.fixture.setUp()
        self.addCleanup(self.fixture.tearDown)
        self.metadata = dict(self.fixture.identity, status='ready')
        with ProcessReader(self.metadata['pid']) as reader:
            self.metadata['process_started_utc'] = reader.process_started_utc
        self.metadata.update(exe_path='ARTIFICIAL_FIXTURE/BF2.exe', aidll_path='ARTIFICIAL_FIXTURE/AIDLL.dll')
        self.identity = dict(self.metadata, profile_id='BF2-2907+V022-E896', exe_sha256=raw_normalize.EXE,
                             aidll_sha256=raw_normalize.PROFILES['BF2-2907+V022-E896'])
        self.layout = Layout(self.metadata['exe_base'], self.metadata['exe_size'], self.metadata['aidll_base'])

    def test_bridge_semantics_qpc_metrics_and_gate(self):
        with ProcessReader(self.metadata['pid']) as reader, NativeCapture(self.metadata, reader.creation_ticks) as native:
            self.fixture.command('move 1 1.1 -2.2 3.3')
            counted = testkit.CountingReader(reader)
            with self.assertRaises(ValueError):
                native.read_raw_frame(counted, self.layout, epoch=1, sequence=1,
                                      identity=self.identity, profile_gates_passed=False)
            actual = native.read_raw_frame(counted, self.layout, epoch=1, sequence=1,
                                           identity=self.identity, profile_gates_passed=True)
            expected = read_raw_frame(reader, self.layout, epoch=1, sequence=1,
                                      identity=self.identity, profile_gates_passed=True)
            self.assertEqual(actual['entities'], expected['entities'])
            self.assertEqual(actual['producer_rejected'], expected['producer_rejected'])
            self.assertEqual(counted.metrics['calls'], expected['bulk_read_metrics']['calls'])
            self.assertLessEqual(actual['capture_start_ns'], actual['capture_end_ns'])
        self.assertEqual(native.process.returncode, 0)

    def test_native_capture_to_actual_p1_worker_with_total_age(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            # Only discovery/signature gates are mocked. All target memory is
            # our fixture, both native children and actual RPM execute normally.
            with patch.object(windows_reader, 'discover', return_value=self.metadata), \
                 patch.object(runtime_gate, 'attach', return_value=(self.identity, [])), \
                 patch.object(runtime_gate, 'recheck'):
                live = testkit.live(out, pid=self.metadata['pid'], seconds=.35, hz=20,
                                    variant='p1', capture_backend='native')
            report = summarize(out, live)
            self.assertEqual(report['status'], 'observation_test_passed')
            self.assertGreater(report['current_geometry_accepted_with_capture_age'], 0)
            ticks = [json.loads(line) for line in (out/'host-ticks.jsonl').read_text().splitlines()]
            for tick in ticks:
                self.assertGreater(tick['capture_read_metrics']['calls'], 0)
                self.assertGreaterEqual(tick['stage_wall_ms']['capture_controller']+.001,
                                        tick['stage_wall_ms']['capture_read'])

    def test_abba_native_entry(self):
        sys.path.insert(0, str(HERE.parent/'ai-reader-ab-20261020'))
        import compare_readers
        original_live = testkit.live
        def short_fixture_live(out, **kwargs):
            kwargs['seconds'] = .2
            return original_live(out, **kwargs)
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)/'run'
            with patch.object(sys, 'argv', ['compare_readers', '--compare-native', '--out-dir', str(out)]), \
                 patch.object(windows_reader, 'discover', return_value=self.metadata), \
                 patch.object(runtime_gate, 'attach', return_value=(self.identity, [])), \
                 patch.object(runtime_gate, 'recheck'), patch.object(testkit, 'live', short_fixture_live), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(compare_readers.main(), 0)
            result = json.loads((out/'READER_AB_RESULT.json').read_text())
            self.assertEqual([p['backend'] for p in result['phases']], ['bulk','native','native','bulk'])
            self.assertIn('native_over_bulk_median_capture_controller_time', result['comparison'])
            self.assertEqual(result['comparison']['native']['read_calls']['median'],
                             result['comparison']['bulk']['read_calls']['median'])


if __name__ == '__main__':
    unittest.main()
