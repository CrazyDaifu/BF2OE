"""Check the native HUD spot call and execute the production x86 decoder."""
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
import unittest

import pefile

from test_radial_gesture_aim_guard import extract


ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native/action_core'


@unittest.skipUnless(os.name == 'nt', 'Windows x86 fixture')
class RadialGestureSpot(unittest.TestCase):
    def test_native_spot_call(self):
        with pefile.PE(str(ROOT / 'work/artifacts/bf2-native-v440/baseline.exe')) as pe:
            base = pe.OPTIONAL_HEADER.ImageBase
            # getSpottedMessage's return becomes the string argument to radioMessage.
            expected = bytes.fromhex('6a006a016a0057508d55d052ff93c8000000'
                                     '8b0d48e39900506a01ff53508d4dd0')
            self.assertEqual(pe.get_data(0x7b10d5 - base, len(expected)), expected)
            self.assertEqual(pe.get_data(0x8a9e88 - base, 4), struct.pack('<I', 0x4c5180))

    def test_spot_selection_and_duplicate(self):
        gestures = (NATIVE / 'RadialGestureP1.h').read_text(encoding='utf-8')
        observer = (NATIVE / 'RadialFollowObserver.h').read_text(encoding='utf-8')
        fixture = Path(__file__).with_name('radial_gesture_spot_fixture.cpp').read_text()
        for name, source, marker in (
            ('ENABLED', gestures, 'static bool GestureEnabled('),
            ('ROW', observer, 'struct RadialFollowRow'),
            ('MATCH', gestures, 'static bool GestureSameMessage('),
            ('COMMAND', gestures, 'static u32 GestureMessageAsset('),
            ('REQUEST', gestures, 'static void* GestureRequestPlayer('),
            ('DECODE', gestures, 'static void GestureDispatchRaw('),
            ('ENTRY', observer, 'static void __cdecl RadialPrimaryEntryRecord('),
        ):
            fixture = fixture.replace(f'@@{name}@@', extract(source, marker))

        tools_dir = ROOT / 'build-tools'
        sys.path.insert(0, str(tools_dir))
        try:
            runpy.run_path(str(tools_dir / 'build.py'))['find_tools']()
        finally:
            sys.path.pop(0)

        with tempfile.TemporaryDirectory(prefix='radial-gesture-spot-', dir=ROOT / 'temp') as tmp:
            scratch = Path(tmp)
            source = scratch / 'fixture.cpp'
            source.write_text(fixture, encoding='utf-8')
            dll = scratch / 'fixture.dll'
            result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/Fe' + str(dll), str(source), '/link', '/machine:x86',
                 '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=60,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            result = subprocess.run([str(runner), f'{dll},Run'], cwd=scratch, timeout=30)
            report = scratch / 'radial-gesture-spot-fixture.txt'
            self.assertTrue(report.is_file(), f'Fixture report missing ({result.returncode})')
            count, failure = report.read_text(encoding='ascii').splitlines()
            self.assertEqual(failure, '')
            self.assertEqual(result.returncode, 0)
            self.assertGreaterEqual(int(count), 12)
            print(f'Radio wheel spot dispatch: {count} checks in an x86 DLL fixture.')


if __name__ == '__main__':
    unittest.main(verbosity=2)
