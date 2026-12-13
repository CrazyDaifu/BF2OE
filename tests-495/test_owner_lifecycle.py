"""Execute actual native owner headers through explicit host boundary doubles.

Creates only a temporary host shared library, never a Windows EXE/product.
No runtime.cpp/assembly/game execution; see OWNER_LIFECYCLE_TESTING.md.
"""
from pathlib import Path
import ctypes
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest


HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
CASES = (
    'stable_identity',
    'first_canonical_cell',
    'recapture_releases_previous',
    'invalid_existing_proxy',
    'invalid_get_results',
    'live_identity_guards',
    'shared_retained_cells',
    'same_address_id_replacement',
    'actor_or_weapon_switch',
    'bare_precedes_component_binding',
    'session_without_component',
    'session_context_replacement',
    'session_component_replacement',
    'invalid_component_class',
    'null_owner_members',
    'invalid_owner_member_rolls_back',
    'lost_proxy_invalidates_both_owners',
    'aliased_owner_members',
    'capture_reentry_contract_difference',
)


class OwnerLifecycle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Deliberately no Windows compiler/EXE fallback. Missing prerequisites
        # are errors (not green skips) in the feature-relations acceptance run.
        if sys.platform not in ('linux', 'darwin'):
            raise RuntimeError('Owner lifecycle requires a Linux/macOS host; no EXE build is permitted')
        compiler = shlex.split(os.environ.get('CXX', 'c++'))
        if not compiler or not shutil.which(compiler[0]):
            raise RuntimeError('A host C++ compiler (CXX or c++) is required')
        temporary = tempfile.TemporaryDirectory(prefix='bf2oe495-owner-lifecycle-')
        cls.addClassCleanup(temporary.cleanup)
        library = Path(temporary.name) / ('owner_lifecycle.dylib' if sys.platform == 'darwin' else 'owner_lifecycle.so')
        command = compiler + [
            '-std=c++11', '-Wall', '-Wextra', '-Werror', '-pedantic',
            '-fPIC', '-dynamiclib' if sys.platform == 'darwin' else '-shared',
            '-I', str(ROOT / 'work/native/action_core'),
            str(HERE / 'owner_lifecycle_fixture.cpp'), '-o', str(library),
        ]
        result = subprocess.run(command, capture_output=True, text=True, timeout=60)
        if result.returncode:
            raise RuntimeError('Host shared-library compilation failed:\n' + result.stdout + result.stderr)
        cls.native = ctypes.CDLL(str(library))
        cls.native.owner_lifecycle_case_count.argtypes = []
        cls.native.owner_lifecycle_case_count.restype = ctypes.c_int
        cls.native.owner_lifecycle_case_name.argtypes = [ctypes.c_int]
        cls.native.owner_lifecycle_case_name.restype = ctypes.c_char_p
        cls.native.owner_lifecycle_run.argtypes = [ctypes.c_int]
        cls.native.owner_lifecycle_run.restype = ctypes.c_int
        cls.native.owner_lifecycle_error.argtypes = []
        cls.native.owner_lifecycle_error.restype = ctypes.c_char_p
        actual = tuple(cls.native.owner_lifecycle_case_name(i).decode('ascii')
                       for i in range(cls.native.owner_lifecycle_case_count()))
        if actual != CASES:
            raise RuntimeError('Fixture/Python case inventory mismatch: ' + repr(actual))


def make_case(index, name):
    def test(self):
        self.assertEqual(self.native.owner_lifecycle_run(index), 1,
                         self.native.owner_lifecycle_error().decode('utf-8'))
    test.__name__ = 'test_' + name
    test.__doc__ = 'Production-header lifecycle: ' + name.replace('_', ' ')
    return test


for _index, _name in enumerate(CASES):
    setattr(OwnerLifecycle, 'test_' + _name, make_case(_index, _name))


if __name__ == '__main__':
    unittest.main(verbosity=2)
