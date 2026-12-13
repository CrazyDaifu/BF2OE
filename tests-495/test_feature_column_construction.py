"""Guard construction of grouped catalog cells against detached WinForms ReadOnly setters."""
from pathlib import Path
import re
import unittest
ROOT = Path(__file__).resolve().parents[1]


def extract():
    return (ROOT / 'work/bf2-native/MainForm.WorkspaceCatalog.cs').read_text('utf-8-sig')


def check_order(source):
    if re.search(r'new DataGridView\w*Cell(?:\(\s*\))?\s*\{[^}]*\bReadOnly\s*=', source):
        raise ValueError('detached cell ReadOnly initializer')
    assignment = r'viewRow\.Cells\[2\]=CreateWorkspaceDraftCell\(index\);'
    if not re.search(assignment+r'\s*SyncWorkspaceFeatureRow\(viewRow,index\);', source):
        raise ValueError('fixed cell must attach before row synchronization')
    if 'draft.ReadOnly=fixedChoice||!Ready||lensUnavailable;' not in source:
        raise ValueError('fixed draft missing ReadOnly protection')


class Construction(unittest.TestCase):
    def test_production_attach_before_readonly(self):
        check_order(extract())

    def test_detached_initializer_mutation_rejected(self):
        with self.assertRaisesRegex(ValueError, 'detached'):
            check_order(extract().replace('return new DataGridViewTextBoxCell();',
                                          'return new DataGridViewTextBoxCell(){ReadOnly=true};'))

    def test_missing_readonly_mutation_rejected(self):
        with self.assertRaisesRegex(ValueError, 'protection'):
            check_order(extract().replace('draft.ReadOnly=fixedChoice||!Ready||lensUnavailable;', ''))


if __name__ == '__main__':
    unittest.main(verbosity=2)
