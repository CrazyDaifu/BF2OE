#include "../src/wide_picture_diagnostic.hpp"
#include <cassert>
#include <cstdio>
using namespace widepicturediag;
int main(){
 Gate gate;Event e;e.root=0x100;e.geometryNode=0x200;e.side=1;e.snapshots=4;e.leaves=2;
 assert(!gate.pending(e,false,true,true));assert(!gate.pending(e,true,false,true));assert(!gate.pending(e,true,true,false));
 assert(gate.pending(e,true,true,true));assert(gate.take(e,true,true,true));assert(!gate.pending(e,true,true,true));
 e.witnessNode=0x200;e.closure=true;assert(gate.take(e,true,true,true));e.contextChecked=true;e.contextClear=true;
 assert(gate.take(e,true,true,true));e.sceneViewportAccepted=true;e.veto=true;e.blocked=true;assert(gate.take(e,true,true,true));
 e.layoutValid=true;assert(gate.take(e,true,true,true));e.layoutValid=false;e.layoutReason=8;assert(gate.take(e,true,true,true));
 assert(!gate.pending(e,true,true,true));e.side=-1;assert(gate.take(e,true,true,true));
 // Distinct node budget is independent per side and never overflows.
 for(unsigned i=1;i<Gate::KeysPerLane;++i){Event n=e;n.root+=i;n.geometryNode+=i;assert(gate.take(n,true,true,true));}
 Event full=e;full.root=0xf000;full.geometryNode=0xf100;assert(!gate.pending(full,true,true,true));
 // State-change log budget is bounded even for a retained node.
 Gate changes;Event c;c.root=1;c.geometryNode=2;c.side=1;for(unsigned i=0;i<Gate::LinesPerLane;++i){c.leaves=i;assert(changes.take(c,true,true,true));}
 c.leaves=Gate::LinesPerLane;assert(!changes.pending(c,true,true,true));
 // A real pre-geometry refusal retains its zero geometry node, while the
 // complete layout status can still change and be reported independently.
 Gate early;Event missing;missing.root=3;missing.side=1;missing.reject=1;missing.layoutReason=6;
 assert(early.take(missing,true,true,true));assert(!early.pending(missing,true,true,true));
 missing.layoutReason=7;assert(early.take(missing,true,true,true));
 std::puts("PASS bounded wide-picture diagnostics; candidate/closure/context/veto only, no draw assertion");
}
