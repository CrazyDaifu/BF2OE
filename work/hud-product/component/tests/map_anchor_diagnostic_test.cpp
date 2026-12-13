#include "../src/map_anchor_diagnostic.hpp"
#include <cassert>
#include <cstdio>

int main(){
 using namespace hudmapdiag;
 Gate gate;Observation map{};map.node=0x100;map.mask=12;map.side=2;map.inputs=7;
 map.sceneAllowed=1;map.inGame=1;map.viewportValid=1;
 assert(!gate.accept(false,map)&&gate.lines==0);
 assert(gate.accept(true,map)&&gate.lines==1);
 assert(!gate.accept(true,map)&&gate.lines==1);
 map.blocked=1;map.barrier=3;assert(gate.accept(true,map)&&gate.lines==2);
 assert(!gate.accept(false,map)&&gate.lines==2);
 map.target[0]=0x43450000;assert(gate.accept(true,map)&&gate.lines==3);
 map.width=1600;map.height=900;assert(gate.accept(true,map)&&gate.lines==4);
 map.shifted=1;assert(gate.accept(true,map)&&gate.lines==5);
 Observation empty{};assert(!gate.accept(true,empty));
 for(unsigned i=1;i<Gate::Nodes;++i){Observation o{};o.node=0x100+i;assert(gate.accept(true,o));}
 Observation overflow{};overflow.node=0xffff;assert(!gate.accept(true,overflow));
 while(gate.lines<Gate::Lines){map.barrier++;assert(gate.accept(true,map));}
 map.barrier++;assert(!gate.accept(true,map)&&gate.lines==Gate::Lines);
 std::puts("PASS map anchor diagnostic gate: capture-only, state dedupe, target and viewport changes, 8 nodes / 16 records");
}
