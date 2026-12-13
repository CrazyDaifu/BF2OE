import unittest
from testkit import CaptureAge, CAPTURE_MAX_AGE_NS


def batch(seq, start):
    return {'capture_epoch': 1, 'sequence': seq, 'capture_start_ns': start}


def tick(seq=None, submitted=False, decision='DiagnosticAccepted'):
    return {'same_batch_oracle': seq is not None, 'result_sequence': seq,
            'submitted': submitted, 'decision': decision}


class AgeTests(unittest.TestCase):
    def test_transport_fresh_does_not_refresh_old_capture(self):
        age = CaptureAge()
        age.observe(batch(1, 10), tick(submitted=True), 10)
        result = age.observe(batch(2, 1000), tick(seq=1), CAPTURE_MAX_AGE_NS+11)
        self.assertEqual(result['decision'], 'CaptureExpired')
        self.assertEqual(result['transport_decision'], 'DiagnosticAccepted')

    def test_same_clock_cross_frame_fresh_capture(self):
        age = CaptureAge()
        age.observe(batch(1, 10), tick(submitted=True), 20)
        self.assertEqual(age.observe(batch(2, 30), tick(seq=1), 40)['decision'], 'DiagnosticAccepted')

    def test_future_capture_rejected(self):
        age = CaptureAge()
        age.observe(batch(1, 100), tick(submitted=True), 110)
        self.assertEqual(age.observe(batch(2, 120), tick(seq=1), 90)['decision'], 'CaptureFuture')

    def test_wrong_result_provenance_fails(self):
        age = CaptureAge()
        age.observe(batch(1, 100), tick(submitted=True), 110)
        with self.assertRaisesRegex(ValueError, 'provenance'):
            age.observe(batch(2, 120), tick(seq=2), 130)


if __name__ == '__main__':
    unittest.main()
