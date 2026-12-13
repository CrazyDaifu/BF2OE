"""Artificial process memory through actual P1 worker and four-phase controller."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'ai-bulk-reader-20261020'))
import test_bulk_producer as fixtures
import compare_readers as compare
import windows_reader
import runtime_gate
import raw_normalize


class ComparisonTests(unittest.TestCase):
    def test_four_phases_use_both_readers_and_native_worker(self):
        fixture = fixtures.BulkTests()
        fixture.setUp()
        layout = fixture.f.layout
        identity = dict(pid=123, process_started_utc='artificial-fixture-only', exe_path='fixture/BF2.exe',
                        aidll_path='fixture/AIDLL.dll', exe_base=layout.exe_base, aidll_base=layout.aidll_base,
                        profile_id='BF2-2907+V022-E896', exe_sha256=raw_normalize.EXE,
                        aidll_sha256=raw_normalize.PROFILES['BF2-2907+V022-E896'])
        metadata = dict(identity, status='ready', exe_size=layout.exe_size, aidll_size=0x18E000)

        class Reader(fixtures.DenseReader):
            def __init__(self, *args, **kwargs):
                super().__init__(fixture.f.r.memory)
            def __enter__(self): return self
            def __exit__(self, *args): pass
            def alive(self): return True

        original_live = compare.testkit.live
        def fixture_live(folder, **kwargs):
            kwargs['seconds'] = .2
            return original_live(folder, **kwargs)

        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)/'run'
            with patch.object(sys, 'argv', ['compare_readers', '--out-dir', str(out), '--phase-seconds', '5']), \
                 patch.object(windows_reader, 'discover', return_value=metadata), \
                 patch.object(windows_reader, 'ProcessReader', Reader), \
                 patch.object(runtime_gate, 'attach', return_value=(identity, [])), \
                 patch.object(runtime_gate, 'recheck'), patch.object(compare.testkit, 'live', fixture_live), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(compare.main(), 0)
            report = json.loads((out/'READER_AB_RESULT.json').read_text(encoding='utf-8'))
            self.assertEqual([p['backend'] for p in report['phases']], ['narrow','bulk','bulk','narrow'])
            self.assertEqual(report['comparison']['narrow']['read_calls']['median'], 35)
            self.assertEqual(report['comparison']['bulk']['read_calls']['median'], 27)
            for phase in report['phases']:
                self.assertGreater(phase['summary']['current_geometry_accepted_with_capture_age'], 0)

    def test_no_game_does_not_pass_or_run_other_phases(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)/'run'
            with patch.object(sys, 'argv', ['compare_readers', '--out-dir', str(out)]), \
                 patch.object(windows_reader, 'discover', return_value={'status':'deferred','reason':'fixture_no_game'}), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertNotEqual(compare.main(), 0)
            report = json.loads((out/'READER_AB_RESULT.json').read_text(encoding='utf-8'))
            self.assertEqual(report['status'], 'incomplete')
            self.assertEqual(len(report['phases']), 1)
            self.assertNotIn('comparison', report)


if __name__ == '__main__':
    unittest.main()
