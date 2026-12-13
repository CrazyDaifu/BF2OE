#include "../src/side_picture_cluster.hpp"
#include <cassert>
#include <cstdio>
using namespace hudsidecluster;
static Picture picture(uint32_t node,float x,float y,float w,float h,uint32_t branch=0){
 Picture p;p.node=node;p.branch=branch?branch:node;p.showScope=node;p.bounds={x,y,w,h};
 p.nativePicture=p.ordinaryTransform=p.showControlled=p.passive=true;return p;
}
static Evidence evidence(const Picture* p,unsigned n,uint32_t target){
 static const ShowScope shows[]={ {1,0,101},{2,0,102},{3,0,103},{10,0,110},{11,0,111},{12,0,112},{13,0,113},{14,0,114},{15,0,115},
  {20,0,120},{21,0,121},{22,0,122},{30,0,130},{31,0,131},{32,0,132},{33,0,133},{34,0,134},{35,0,135},{40,0,140},{41,0,141},{42,0,142},{700,0,800} };
 Evidence e;e.pictures=p;e.count=n;e.target=target;e.domain=100;e.shows=shows;e.showCount=sizeof(shows)/sizeof(shows[0]);
 e.width=1600;e.height=900;
 e.siblingChainComplete=e.sameLiveDomain=e.passiveScene=e.wideViewport=true;return e;
}
int main(){
 // Source coordinates after subtracting the 400x300 canvas centre. Hidden
 // entries are structural evidence, not a claim that they are drawn.
 Picture vietnam[]={picture(1,285,-45,21,28),picture(2,319,-45,21,28),picture(3,343,-45,21,28)};
 auto e=evidence(vietnam,3,1);assert(candidate(e)==1);
 e.target=2;assert(candidate(e)==1);e.target=3;assert(candidate(e)==1);
 Picture stock[]={picture(10,260,-50,36,36),picture(11,266,-43,24,25),
  picture(12,299,-50,36,36),picture(13,305,-44,26,26),picture(14,338,-50,36,36),picture(15,343,-45,27,28)};
 for(const auto& p:stock)assert(candidate(evidence(stock,6,p.node))==1);
 // Membership and result cannot depend on which position is being drawn.
 // The former target-centred 120 window admitted only the middle member.
 Picture wide[]={picture(1,130,-45,20,20),picture(2,210,-45,20,20),picture(3,290,-45,20,20)};
 for(const auto& p:wide)assert(candidate(evidence(wide,3,p.node))==1);
 wide[2].bounds.x+=.01f;
 for(const auto& p:wide)assert(!candidate(evidence(wide,3,p.node)));
 // Near-position deduplication must be transitive and order independent.
 Picture chain[]={picture(10,150,-45,20,20),picture(11,157,-45,20,20),picture(12,164,-45,20,20),
  picture(13,200,-45,20,20),picture(14,240,-45,20,20)};
 for(const auto& p:chain)assert(!candidate(evidence(chain,5,p.node)));
 Picture border[]={picture(10,150,-45,20,20),picture(11,158,-45,20,20),picture(12,200,-45,20,20)};
 for(const auto& p:border)assert(candidate(evidence(border,3,p.node))==1);
 border[1].bounds.x-=.01f;
 for(const auto& p:border)assert(!candidate(evidence(border,3,p.node)));
 Picture sharedInFour[]={picture(1,150,-45,20,20),picture(2,190,-45,20,20),picture(3,230,-45,20,20),picture(10,270,-45,20,20)};
 const ShowScope partlyShared[]={{1,0,501},{2,0,501},{3,0,503},{10,0,510}};
 for(const auto& p:sharedInFour){auto v=evidence(sharedInFour,4,p.node);v.shows=partlyShared;v.showCount=4;assert(!candidate(v));}
 Picture uncertain[]={picture(1,150,-45,20,20),picture(2,190,-45,20,20),picture(3,230,-45,20,20),picture(10,270,-45,20,20)};
 uncertain[3].nativePicture=false;
 for(const auto& p:uncertain)assert(!candidate(evidence(uncertain,4,p.node)));
 Picture left[]={picture(20,-306,-45,21,28),picture(21,-340,-45,21,28),picture(22,-364,-45,21,28)};
 assert(candidate(evidence(left,3,20))==-1);
 assert(!candidate(evidence(vietnam,1,1))); // a lone ornament is not a cluster
 Picture far[]={picture(1,285,-45,21,28),picture(2,120,100,21,28),picture(3,300,145,21,28)};
 assert(!candidate(evidence(far,3,1)));
 Picture crossing[]={picture(1,-5,-45,21,28),picture(2,319,-45,21,28),picture(3,343,-45,21,28)};
 assert(!candidate(evidence(crossing,3,1)));
 // Authored rect is right of 100, but a relative-centre rotation can cross it.
 Picture rotatesAcross[]={picture(1,100,-45,60,60),picture(2,145,-45,21,28),picture(3,178,-45,21,28)};
 assert(!candidate(evidence(rotatesAcross,3,1)));
 Picture outboard[]={picture(1,390,-45,21,28),picture(2,319,-45,21,28),picture(3,343,-45,21,28)};
 assert(!candidate(evidence(outboard,3,1)));
 auto bad=evidence(vietnam,3,1);bad.siblingChainComplete=false;assert(!candidate(bad));bad.siblingChainComplete=true;bad.sameLiveDomain=false;assert(!candidate(bad));
 bad.sameLiveDomain=true;bad.passiveScene=false;assert(!candidate(bad));bad.passiveScene=true;bad.blocked=true;assert(!candidate(bad));
 bad.blocked=false;bad.hasOwner=true;assert(!candidate(bad));bad.hasOwner=false;bad.wideViewport=false;assert(!candidate(bad));
 bad=evidence(vietnam,3,1);bad.width=800;bad.height=600;assert(!candidate(bad));
 Picture unknown[]={vietnam[0],vietnam[1],vietnam[2]};unknown[1].nativePicture=false;assert(!candidate(evidence(unknown,3,1)));
 unknown[1]=vietnam[1];unknown[2].showControlled=false;assert(!candidate(evidence(unknown,3,1)));
 unknown[2]=vietnam[2];unknown[1].node=unknown[0].node;assert(!candidate(evidence(unknown,3,1)));
 Picture paired[]={picture(30,260,-50,36,36,99),picture(31,299,-50,36,36,99),picture(32,338,-50,36,36,99)};
 assert(!candidate(evidence(paired,3,30)));
 Picture toolbar[]={picture(33,285,-45,21,28),picture(34,319,-45,21,28),picture(35,343,-45,21,28)};
 for(auto& p:toolbar)p.showScope=700;assert(!candidate(evidence(toolbar,3,33)));
 const ShowScope nestedScopes[]={{33,0,133},{34,33,134},{35,33,135}};
 auto nested=evidence(toolbar,3,33);for(auto& p:toolbar)p.showScope=p.node;
 nested.shows=nestedScopes;nested.showCount=3;assert(!candidate(nested));
 // Separate wrappers can still point at one predicate; that is one source,
 // not three independent pieces of evidence.
 const ShowScope samePredicate[]={{1,0,501},{2,0,501},{3,0,501}};
 auto shared=evidence(vietnam,3,1);shared.shows=samePredicate;shared.showCount=3;assert(!candidate(shared));
 const ShowScope unknownPredicate[]={{1,0,501},{2,0,0},{3,0,503}};
 shared.shows=unknownPredicate;assert(!candidate(shared));
 // A visually decorative but structurally identical group cannot be
 // distinguished; make the false-positive boundary executable rather than
 // silently claiming that geometry proves semantic intent.
 Picture decorative[]={picture(40,285,-45,21,28),picture(41,319,-45,21,28),picture(42,343,-45,21,28)};
 assert(candidate(evidence(decorative,3,40))==1);
 std::puts("PASS side picture cluster: stock/FH2 geometry, hidden structure, scope and safety gates; heuristic not semantic proof");
}
