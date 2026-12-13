"""Pure offline tests for bounded history retirement and JSONL export."""
import hashlib
import json
from pathlib import Path
import tempfile
import time
import unittest

import retention


def request(rid=7):
    return dict(request_id=rid, generation=rid, resource=100 + rid, owner=200 + rid,
        ready_sequence=300 + rid, retired=True,
        retirement_evidence=dict(kind=7, request_id=rid, generation=rid,
            resource=100 + rid, owner=200 + rid, sequence=400 + rid))


class RetentionTests(unittest.TestCase):
    def test_archive_requires_retire_and_drained_attempt_reply_and_slot(self):
        r = request(); attempts = {1: (7, 1)}
        self.assertFalse(retention.can_archive(7, r, None, set(), attempts))
        attempts.clear()
        self.assertFalse(retention.can_archive(7, r, r, set(), attempts))
        self.assertFalse(retention.can_archive(7, r, None, {7}, attempts))
        r['reply'] = {'status': 'found'}
        self.assertFalse(retention.can_archive(7, r, None, set(), attempts))
        r['handled'] = True
        self.assertTrue(retention.can_archive(7, r, None, set(), attempts))
        bad = dict(r, retirement_evidence=dict(r['retirement_evidence'], owner=999))
        self.assertFalse(retention.can_archive(7, bad, None, set(), attempts))

    def test_tombstones_are_bounded_and_keep_identity(self):
        cache = retention.Tombstones(limit=3)
        for rid in range(1, 5): cache.remember(request(rid))
        self.assertEqual(len(cache.rows), 3)
        self.assertFalse(cache.contains(1))
        self.assertTrue(cache.contains(4))
        changed = request(4); changed['owner'] += 1
        with self.assertRaisesRegex(ValueError, 'retirement evidence'):
            cache.remember(changed)

    def test_jsonl_history_exports_full_stream_and_live_tail(self):
        with tempfile.TemporaryDirectory(prefix='ai-retention-') as folder:
            store = retention.HistoryStore(folder)
            store.append('events', dict(sequence=1, kind=1))
            store.append('events', dict(sequence=2, kind=7))
            store.append('requests', request())
            store.append('proofs', dict(request_id=7, adopted=True))
            live = request(8); live['retired'] = False; live.pop('retirement_evidence')
            store.export_all({8: live})
            self.assertEqual(len(json.loads((Path(folder) / 'STREAM_EVENTS.json').read_text())), 2)
            self.assertEqual([r['request_id'] for r in json.loads((Path(folder) / 'REQUESTS.json').read_text())], [7, 8])
            self.assertEqual(json.loads((Path(folder) / 'PROOFS.json').read_text())[0]['request_id'], 7)


if __name__ == '__main__':
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(RetentionTests)
    started = time.perf_counter()
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    here = Path(__file__).resolve().parent
    identity = {name: hashlib.sha256((here / name).read_bytes()).hexdigest()
                for name in ('retention.py', 'test_retention.py')}
    receipt = dict(passed=result.wasSuccessful(), testsRun=result.testsRun,
        failures=len(result.failures), errors=len(result.errors), elapsedSeconds=time.perf_counter() - started,
        identity=identity, scope='Isolated tracker-retention predicates, bounded tombstones, and JSONL export; no product process.')
    (here / 'RETENTION_VALIDATION.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    raise SystemExit(0 if result.wasSuccessful() else 1)
