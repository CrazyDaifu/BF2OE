"""Check test outcome boundaries, not native BF2 behavior."""
import json
from pathlib import Path
import tempfile
import time
import unittest
from game_test import summarize, testkit


class SummaryTests(unittest.TestCase):
    def summarize(self, rows, status='window_completed'):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            (out/'host-ticks.jsonl').write_text(''.join(json.dumps(r)+'\n' for r in rows), encoding='utf-8')
            return summarize(out, {'status': status, 'host_exit_code': 0})

    def row(self, decision='RefinedDiagnostic', age=60):
        return dict(decision=decision, same_batch_oracle=True, current_observed_oracle=True,
                    capture_age_ms=age, refine_wall_us=108, current_oracle_wall_us=126,
                    worker_build_wall_us=45)

    def test_deferred_and_zero_results_are_not_passes(self):
        for status in ('deferred', 'window_completed'):
            self.assertEqual(self.summarize([], status)['status'], 'needs_review')

    def test_early_stop_is_not_completed(self):
        self.assertEqual(self.summarize([self.row()], 'user_interrupted')['status'], 'needs_review')

    def test_expired_oracle_does_not_count_as_accepted(self):
        result = self.summarize([self.row(), self.row('CaptureExpired', 101)])
        self.assertEqual(result['status'], 'observation_test_passed')
        self.assertEqual(result['current_geometry_checks'], 2)
        self.assertEqual(result['current_geometry_accepted_with_capture_age'], 1)

    def test_missing_or_invalid_acceptance_proof_fails(self):
        for key, value in (('capture_age_ms', 101), ('capture_age_ms', -1),
                           ('capture_age_ms', None), ('current_observed_oracle', False)):
            row = self.row()
            row[key] = value
            with self.assertRaises(ValueError):
                self.summarize([row])

    def test_native_pipe_with_qpc_capture_age_reaches_summary(self):
        # Artificial input through actual native P1 worker; no game attached.
        stream = testkit.ObservationStream(allow_fixture=True)
        age = testkit.CaptureAge()
        host = testkit.Host('process', variant='p1')
        rows = []
        try:
            for frame in range(24, 40):
                time.sleep(.01)
                raw = testkit.raw_fixture(frame)
                raw['capture_start_ns'] = raw['capture_end_ns'] = time.perf_counter_ns()
                normalized = stream.push(raw)
                tick = host.tick(normalized)
                rows.append(age.observe(normalized['worker_batch'], tick, time.perf_counter_ns()))
        finally:
            host.close()
        self.assertEqual(host.process.returncode, 0)
        result = self.summarize(rows)
        self.assertEqual(result['status'], 'observation_test_passed')
        self.assertGreater(result['current_geometry_accepted_with_capture_age'], 0)


if __name__ == '__main__':
    unittest.main()
