"""Exercise production HUD artifact pinning with mocked Win32 file operations.

Run from an x86 MSVC environment; no game or installed files are touched.
"""
from pathlib import Path
import os, subprocess, tempfile

root = Path(__file__).resolve().parent.parent
project = root.parents[2]
source = (root / 'ai_route.hpp').read_text(encoding='utf-8')
hud = (root / 'hud_product_startup.hpp').read_text(encoding='utf-8')
sha = source[source.index('class Sha256 {'):source.index('\nstruct Operations {')]
zero = hud[hud.index('static void hudZero('):hud.index('static bool hudAppend(')]
pin = hud[hud.index('static HANDLE hudPin('):hud.index('static DWORD WINAPI hudProductWorker(')]
with tempfile.TemporaryDirectory(prefix='hud-pin-', dir=project / 'temp') as directory:
    p = Path(directory)
    (p / 'hud_test_sha.inc').write_text(sha, encoding='utf-8')
    (p / 'hud_test_pin.inc').write_text(zero + pin, encoding='utf-8')
    subprocess.run([os.environ.get('CXX', 'cl'), '/nologo', '/EHsc', '/std:c++14',
                    '/I' + str(p), '/Fe:' + str(p / 'fixture.exe'), '/Fo:' + str(p / 'fixture.obj'),
                    str(root / 'tests/hud_pin_fixture.cpp')], cwd=p, check=True)
    subprocess.run([str(p / 'fixture.exe')], cwd=p, check=True)
