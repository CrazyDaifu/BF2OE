import json
from pathlib import Path
import tempfile
import unittest

from ail2_command_pipe import LaneRetirementJournal, _native_cleanup


class LaneRetirementJournalTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        session = Path(self.temp.name)
        self.pid = 8944
        self.creation_ticks = 123456789
        self.journal = LaneRetirementJournal(
            session, "local", {}, dict(pid=self.pid, creation_ticks=self.creation_ticks))
        self.journal.root.mkdir(parents=True, exist_ok=True)

    def test_completed_nonzero_child_is_returned_but_cleanup_still_required(self):
        folder = self.journal.root / "allocate"
        with self.assertRaisesRegex(RuntimeError, "native helper exited with an error"):
            with self.journal.native_call(folder):
                error = RuntimeError("native helper exited with an error")
                error.native_process_returned = True
                error.native_process_exit_code = 0xC0000005
                raise error

        attempts = json.loads((self.journal.root / "NATIVE_ATTEMPTS.json").read_text())
        self.assertEqual(attempts["attempts"], [dict(folder="allocate", returned=True)])
        with self.assertRaises(FileNotFoundError):
            _native_cleanup(self.journal.root, self.journal.attempts, self.pid, self.creation_ticks)

    def test_unclassified_exception_remains_unreturned(self):
        folder = self.journal.root / "unknown"
        with self.assertRaisesRegex(TimeoutError, "completion unknown"):
            with self.journal.native_call(folder):
                raise TimeoutError("completion unknown")

        attempts = json.loads((self.journal.root / "NATIVE_ATTEMPTS.json").read_text())
        self.assertEqual(attempts["attempts"], [dict(folder="unknown", returned=False)])
        with self.assertRaisesRegex(RuntimeError, "native helper call has not returned"):
            _native_cleanup(self.journal.root, self.journal.attempts, self.pid, self.creation_ticks)


if __name__ == "__main__":
    unittest.main()