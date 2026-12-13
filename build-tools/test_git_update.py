"""Git integration tests with tiny local repositories. No network or game."""
from contextlib import redirect_stdout
from io import StringIO
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import check_development as dev
import git_update as update
import source_package as repo


def git(folder, *args):
    return subprocess.check_output(
        ['git', '-c', 'user.name=BF2OE fixture', '-c', 'user.email=fixture@local.invalid',
         '-c', 'commit.gpgsign=false', *args], cwd=folder, stderr=subprocess.STDOUT)


def commit(folder, text):
    (folder / 'shared.txt').write_text(text, encoding='utf8')
    git(folder, 'add', '--', 'shared.txt')
    git(folder, 'commit', '-qm', text)


class Integration(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='bf2oe-git-')
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.origin = root / 'origin'
        self.local = root / 'development copy'
        git(root, 'init', '-q', '-b', 'main', str(self.origin))
        commit(self.origin, 'first')
        git(root, 'clone', '-q', '--no-local', str(self.origin), str(self.local))
        change = patch.object(repo, 'ROOT', self.local)
        change.start()
        self.addCleanup(change.stop)
        self.first = update.head('HEAD')
        commit(self.origin, 'incoming')

    def preview(self):
        return update.review(update.upstream(True))

    def test_preview_then_fast_forward(self):
        note = self.local / 'personal.md'
        note.write_text('local', encoding='utf8')
        self.assertEqual(update.review(update.upstream(False))['state'], 'current')
        result = self.preview()
        self.assertEqual(result['state'], 'fast-forward')
        self.assertEqual(update.head('HEAD'), self.first)
        with redirect_stdout(StringIO()):
            update.apply(result)
        self.assertEqual(update.head('HEAD'), result['incomingCommit'])
        self.assertEqual(note.read_text(), 'local')

    def test_divergence_keeps_both_commits(self):
        commit(self.local, 'local')
        before = update.head('HEAD')
        result = self.preview()
        self.assertEqual(result['state'], 'diverged')
        self.assertEqual(result['overlaps'], ['shared.txt'])
        with self.assertRaises(ValueError):
            update.apply(result)
        self.assertEqual(update.head('HEAD'), before)

    def test_ignored_path_not_overwritten(self):
        (self.local / '.git/info/exclude').write_text('new.txt\n')
        (self.local / 'new.txt').write_text('local')
        (self.origin / 'new.txt').write_text('upstream')
        git(self.origin, 'add', '--', 'new.txt')
        commit(self.origin, 'second')
        result = self.preview()
        self.assertEqual(result['overlaps'], ['new.txt'])
        with self.assertRaises(ValueError):
            update.apply(result)
        self.assertEqual((self.local / 'new.txt').read_text(), 'local')

    def test_index_and_worktree_do_not_cancel_out(self):
        path = self.local / 'shared.txt'
        path.write_text('staged')
        git(self.local, 'add', '--', 'shared.txt')
        path.write_text('first')
        result = self.preview()
        self.assertEqual(result['staged'], result['unstaged'])
        self.assertEqual(result['overlaps'], ['shared.txt'])
        with self.assertRaises(ValueError):
            update.apply(result)
        data = StringIO()
        with redirect_stdout(data):
            dev.plan([], None)
        self.assertEqual(json.loads(data.getvalue())['partiallyStaged'], ['shared.txt'])
        with patch.object(repo.verifier, 'audit') as audit, redirect_stdout(StringIO()):
            audit.side_effect = lambda archive, tree: self.assertEqual(archive.read('source/shared.txt'), b'staged')
            repo.check_index()
            audit.assert_called_once()
        self.assertEqual(path.read_text(), 'first')
        self.assertEqual(repo.git('show', ':shared.txt'), b'staged')

    def test_change_after_preview_is_preserved(self):
        result = self.preview()
        path = self.local / 'shared.txt'
        path.write_text('new local work')
        with self.assertRaises(ValueError):
            update.apply(result)
        self.assertEqual(path.read_text(), 'new local work')
        self.assertEqual(update.head('HEAD'), self.first)

    def test_nested_extraction_cannot_update_parent(self):
        inner = self.local / 'extracted'
        inner.mkdir()
        with patch.object(repo, 'ROOT', inner), self.assertRaises(ValueError):
            repo.require_checkout()


if __name__ == '__main__':
    unittest.main()
