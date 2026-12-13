"""Exercise the actual bounded corner-log gate, without accessing BF2."""
from pathlib import Path
import os
import subprocess
import tempfile

component = Path(__file__).resolve().parents[1]
source = (component / 'src/diagnostic_dll.cpp').read_text(encoding='utf-8')
gate = source.split('// CORNER_DIAGNOSTIC_GATE_BEGIN', 1)[1].split('// CORNER_DIAGNOSTIC_GATE_END', 1)[0]
assert 'captureWindow.armed&&LayoutCaptureOpen()' in source
assert 'hud_corner_runtime/v1' in source
unit = '#include <cstdint>\n#include <cassert>\n' + gate + r'''
int main() {
 CornerDiagnosticGate g;
 assert(!g.take(0,1,1));assert(!g.take(1,0,1));
 assert(g.take(11,1,1));assert(!g.take(11,1,1));
 assert(g.take(11,1,2));assert(!g.take(11,1,2));
 assert(g.take(11,-1,1));assert(!g.take(11,-1,1));
 // Saturating one side must not consume any slot on the other side.
 CornerDiagnosticGate h;
 for(unsigned i=1;i<=48;i++)assert(h.take(i,-1,1));
 assert(!h.take(49,-1,1));assert(h.take(49,1,1));
 // State changes are visible, but a noisy node cannot bypass the line cap.
 CornerDiagnosticGate k;
 for(unsigned i=1;i<=96;i++)assert(k.take(5,1,i));
 assert(!k.take(5,1,97));assert(k.take(5,-1,97));
}
'''
project = component.parents[2]
tmp_parent = project / 'temp'
tmp_parent.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(prefix='corner-diag-', dir=tmp_parent) as d:
    folder = Path(d)
    cpp = folder / 'gate.cpp'
    exe = folder / 'gate.exe'
    cpp.write_text(unit, encoding='utf-8')
    subprocess.run([os.environ.get('CXX', 'cl'), '/nologo', '/std:c++17', '/EHsc', str(cpp),
                    '/Fe:' + str(exe), '/Fo:' + str(folder / 'gate.obj')], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS actual corner diagnostic gate: dedup, independent sides and bounded state changes')
