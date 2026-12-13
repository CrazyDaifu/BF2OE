"""Exercise the production diagnostic group-selection gate without BF2 access."""
from pathlib import Path
import os
import subprocess
import tempfile

component = Path(__file__).resolve().parents[1]
source = (component / 'src/diagnostic_dll.cpp').read_text(encoding='utf-8')
gate = source.split('// CORNER_GROUP_CAPTURE_GATE_BEGIN', 1)[1].split('// CORNER_GROUP_CAPTURE_GATE_END', 1)[0]
assert 'HasRightCornerSplitAncestor(edgeGroups.depth)' in source
assert 'HasRightCornerSplitAncestor(edgeGroups.depth-1)' in source
assert 'cornerGroupCaptureGate.observe(leaving->node' in source
assert 'cornerGroupCaptureGate.ready(f->esi,parent)' in source
assert 'CornerGroupCaptureGate::genericAllowed(rightCornerGroupSelected,groupCapture.groups' in source
unit = '#include <cstdint>\n#include <cstring>\n#include <cassert>\n#include "group_capture.hpp"\n' + gate + r'''
int main() {
 using G=CornerGroupCaptureGate;
 assert(G::eligible(true,true,true,1,false));
 assert(!G::eligible(false,true,true,1,false));
 assert(!G::eligible(true,false,true,1,false));
 assert(!G::eligible(true,true,false,1,false));
 assert(!G::eligible(true,true,true,-1,false));
 assert(!G::eligible(true,true,true,1,true));
 // Keep one slot reserved for a right-corner group for the full window.
 assert(!G::genericAllowed(false,0,4999));assert(G::genericAllowed(false,0,5000));
 assert(!G::genericAllowed(false,1,5000));assert(!G::genericAllowed(false,1,30000));
 assert(G::genericAllowed(true,1,0));
 const float right[5]={1,263,400,64,0}, changed[5]={2,263,400,64,0};
 G g;assert(!g.ready(12,right));
 g.observe(12,right,6);assert(!g.ready(12,right));
 g.observe(12,right,6);assert(g.ready(12,right));
 g.observe(12,right,0);assert(!g.ready(12,right));
 g.observe(12,right,3);assert(g.ready(12,right));
 assert(!g.ready(12,changed));g.observe(12,changed,6);assert(!g.ready(12,changed));
 g.observe(12,changed,6);assert(g.ready(12,changed));
 assert(!g.ready(0,right));g.observe(0,right,6);g.observe(42,nullptr,6);
 G empty;for(unsigned i=1;i<=32;++i)empty.observe(i,right,0);
 empty.observe(50,right,6);empty.observe(50,right,6);assert(empty.ready(50,right));
 G full;for(unsigned i=1;i<=16;++i){full.observe(i,right,6);full.observe(i,right,6);assert(full.ready(i,right));}
 full.observe(17,right,6);full.observe(17,right,6);assert(!full.ready(17,right));
 // The production receipt must cover the entire populated group even if the
 // final buffered draw arrives after native Split exit. Mixed-batch vertices
 // outside this group must not count toward its membership.
 hudcapture::GroupCapture capture;assert(capture.begin(12,99));
 capture.production(6);capture.production(6);capture.exit(12,99);
 assert(!capture.ready());assert(capture.reserve(18,12));
 assert(capture.ready()&&capture.complete()&&capture.draws==1&&capture.loggedVertices==18);
 capture.finish();assert(!capture.active&&!capture.available(12));
}
'''
project = component.parents[2]
tmp_parent = project / 'temp'
tmp_parent.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(prefix='corner-group-gate-', dir=tmp_parent) as d:
    folder = Path(d)
    cpp, exe = folder / 'gate.cpp', folder / 'gate.exe'
    cpp.write_text(unit, encoding='utf-8')
    subprocess.run([os.environ.get('CXX', 'cl'), '/nologo', '/std:c++17', '/EHsc', '/I' + str(component / 'src'), str(cpp),
                    '/Fe:' + str(exe), '/Fo:' + str(folder / 'gate.obj')], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS actual right-corner group selection: scene/nesting gates, stable populated input and bounded history')
