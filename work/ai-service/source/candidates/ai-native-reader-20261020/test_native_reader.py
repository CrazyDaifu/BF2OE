"""Actual RPM on artificial child memory; no game process/discovery/profile bypass."""
import json
from pathlib import Path
import subprocess
import sys
import unittest

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / 'ai-minimal-producer-20261020'),
               str(HERE.parent / 'ai-bulk-reader-20261020')]
from windows_reader import ProcessReader
from minimal_producer import Layout
from bulk_producer import read_raw_frame


class NativeFixture(unittest.TestCase):
    def setUp(self):
        self.children = []
        self.fixture = self.start([HERE / 'fixture_host.exe'])
        self.identity = json.loads(self.fixture.stdout.readline())
        self.assertEqual(self.identity['scope'], 'ARTIFICIAL_CROSS_PROCESS_FIXTURE')
        self.args = [str(self.identity[k]) for k in
                     ('pid', 'creation_ticks', 'exe_base', 'exe_size', 'aidll_base')]

    def start(self, args):
        p = subprocess.Popen([str(x) for x in args], stdin=subprocess.PIPE,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.children.append(p)
        return p

    def tearDown(self):
        for p in reversed(self.children):
            if p.poll() is None:
                p.stdin.close()
                try:
                    p.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
            for stream in (p.stdin, p.stdout, p.stderr):
                stream.close()

    def reader(self):
        p = self.start([HERE / 'native_reader.exe', *self.args])
        ready = json.loads(p.stdout.readline())
        self.assertEqual(ready['record'], 'ready')
        self.assertEqual(ready['scope'], 'EXTERNAL_NATIVE_RAW_CAPTURE')
        self.assertEqual(ready['creation_ticks'], self.identity['creation_ticks'])
        self.assertGreater(ready['qpc_frequency'], 0)
        return p

    def command(self, text):
        self.fixture.stdin.write(text + '\n')
        self.fixture.stdin.flush()
        self.assertEqual(json.loads(self.fixture.stdout.readline())['record'], 'changed')

    def capture(self, p, seq=1):
        p.stdin.write(f'1 {seq}\n')
        p.stdin.flush()
        r = json.loads(p.stdout.readline())
        self.assertEqual(r['record'], 'capture')
        self.assertLessEqual(r['capture_start_qpc'], r['capture_end_qpc'])
        return r

    def compare_python(self, native):
        i = self.identity
        with ProcessReader(i['pid']) as reader:
            py = read_raw_frame(reader, Layout(i['exe_base'], i['exe_size'], i['aidll_base']),
                                epoch=1, sequence=1, identity=i, profile_gates_passed=True)
        self.assertEqual(native['entities'], py['entities'])
        self.assertEqual(native['producer_rejected'], py['producer_rejected'])
        for k in ('bulk_attempts', 'bulk_successes', 'fallback_groups'):
            self.assertEqual(native['bulk_read_metrics'][k], py['bulk_read_metrics'][k])
        self.assertEqual(native['capture_read_metrics']['calls'], py['bulk_read_metrics']['calls'])
        self.assertEqual(native['capture_read_metrics']['requested_bytes'], py['bulk_read_metrics']['requested_bytes'])

    def test_exact_raw_semantics_and_mutation(self):
        p = self.reader()
        first = self.capture(p)
        self.assertEqual(len(first['entities']), 4)
        self.compare_python(first)
        self.command('move 1 -123.125 3.5 456.75')
        second = self.capture(p, 2)
        self.assertEqual(second['entities'][1]['position_xyz'], [-123.125, 3.5, 456.75])
        self.compare_python(second)
        self.command('move 0 0.1 -0.2 123.456')
        self.compare_python(self.capture(p, 3))

    def test_flags_and_getter_rejection(self):
        p = self.reader()
        self.command('flags 1 32')
        self.compare_python(self.capture(p))
        self.command('getter 0 0')
        r = self.capture(p, 2)
        self.assertEqual(r['entities'], [])
        self.assertEqual(r['producer_rejected']['position getter mismatch'], 3)
        self.compare_python(r)

    def test_unreadable_row_is_rejected(self):
        p = self.reader()
        self.command('guard_player 2')
        r = self.capture(p)
        self.assertEqual(len(r['entities']), 3)
        self.assertEqual(r['producer_rejected'], {'unreadable field': 1})
        self.assertEqual(r['capture_read_metrics']['failed_calls'], 1)
        self.compare_python(r)

    def test_creation_identity_rejected(self):
        args = list(self.args)
        args[1] = str(int(args[1]) + 1)
        p = self.start([HERE / 'native_reader.exe', *args])
        stdout, stderr = p.communicate(timeout=3)
        self.assertEqual(p.returncode, 1)
        self.assertEqual(stdout, '')
        self.assertIn('creation identity changed', stderr)

    def test_protocol_rejected(self):
        p = self.reader()
        stdout, stderr = p.communicate('1 1 junk\n', timeout=3)
        self.assertEqual(p.returncode, 1)
        self.assertEqual(stdout, '')
        self.assertIn('protocol', stderr)

    def test_target_exit_is_terminal(self):
        p = self.reader()
        self.fixture.communicate('exit\n', timeout=3)
        stdout, stderr = p.communicate('1 1\n', timeout=3)
        self.assertEqual(p.returncode, 1)
        self.assertEqual(stdout, '')
        self.assertIn('target exited', stderr)

    def test_eof_clean_exit(self):
        p = self.reader()
        self.capture(p)
        stdout, stderr = p.communicate('', timeout=3)
        self.assertEqual((p.returncode, stdout, stderr), (0, '', ''))

    def test_batch_failure_is_reported_without_reattachment(self):
        p = self.reader()
        self.command('manager 0')
        p.stdin.write('1 1\n')
        p.stdin.flush()
        r = json.loads(p.stdout.readline())
        self.assertEqual(r['record'], 'capture_error')
        self.assertEqual(r['error'], 'manager unavailable or mismatched')
        self.assertEqual(r['capture_read_metrics']['calls'], 1)
        self.assertLessEqual(r['capture_start_qpc'], r['capture_end_qpc'])
        self.command('manager 1')
        self.compare_python(self.capture(p, 2))

    def test_layout_wrap_rejected(self):
        args = list(self.args)
        args[2] = str(0xFFFFFF00)
        p = self.start([HERE / 'native_reader.exe', *args])
        stdout, stderr = p.communicate(timeout=3)
        self.assertEqual((p.returncode, stdout), (1, ''))
        self.assertIn('invalid target layout', stderr)


if __name__ == '__main__':
    unittest.main(verbosity=2)
