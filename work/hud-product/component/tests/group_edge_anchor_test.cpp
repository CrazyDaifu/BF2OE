#include "../src/math/group_edge_anchor.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>
using namespace hudanchor;
Group group(float l,float t,float r,float b){Group g;g.add(l,t);g.add(r,t);g.add(r,b);g.add(l,b);g.finish(true,true);return g;}
int main(int argc,char** argv){
 if(argc==2){FILE* f=nullptr;fopen_s(&f,argv[1],"r");assert(f);unsigned id,n;
  while(std::fscanf(f,"%u %u",&id,&n)==2){Group g;for(unsigned i=0;i<n;++i){float x,y;assert(std::fscanf(f,"%f %f",&x,&y)==2);g.add(x,y);}
   auto strict=choose(g,1600,900);g.finish(true,true);auto hypothesis=choose(g,1600,900);
   std::printf("receipt=%u vertices=%u strictSide=%d hypotheticalCompleteSide=%d hypotheticalPixelDelta=%.3f reason=%d\n",id,n,strict.side,hypothesis.side,hypothesis.ndcOffset*800,int(hypothesis.reason));
  }std::fclose(f);return 0;
 }
 auto ammo=group(379.98254f,267.5f,395.98254f,277.5f);
 auto a=choose(ammo,1600,900);assert(a.side==1&&a.ndcOffset==.25f);
 assert(choose(ammo,2048,1152).ndcOffset*1024==256);
 assert(!choose(group(-535.5f,-295.5f,-30.5f,304.5f),1600,900).side);
 assert(!choose(group(-18.5f,-20.5f,16.5f,20.5f),1600,900).side);
 assert(!choose(group(-51.18f,-278.99f,390.89f,163.08f),1600,900).side);
 assert(choose(group(-378.052f,174.5f,-313.427f,189.5f),1600,900).side==-1);
 assert(choose(group(-368,97,-224,268),1600,900).side==-1); // escape client frame inset32
 assert(choose(group(-368,97,-224,358),1600,900).side==-1); // client compass overhang affects Y only
 assert(choose(group(-376,129,-273,141),1600,900).side==-1); // escape server flags inset24
 assert(!choose(group(-350,174,-313,189),1600,900).side); // beyond the near-side inset
 assert(!choose(group(-400,-300,400,300),1600,900).side);
 assert(choose(group(-396,260,-250,280),1600,900).side==-1);
 auto incomplete=ammo;incomplete.closed=false;assert(!choose(incomplete,1600,900).side);
 auto mixed=ammo;mixed.closed=false;mixed.add(-390,270);mixed.finish(true,true);assert(!choose(mixed,1600,900).side);
 auto special=ammo;special.mappingEquivalent=false;assert(!choose(special,1600,900).side);
 auto corrupt=ammo;corrupt.bounds.right=std::numeric_limits<float>::quiet_NaN();assert(choose(corrupt,1600,900).reason==Reason::Invalid);
 assert(!choose(ammo,800,600).side);assert(!choose(ammo,600,800).side);
 // Live FH2-style right-corner parent [1,263,400,64] ends at 401.
 // Symmetric two-unit tolerance does not admit arbitrary manual placement.
 for(float edge:{400.f,401.f,402.f}){
  const float rightParent[5]={edge-400,263,400,64,1};
  const float leftParent[5]={-edge,263,400,64,1};
  assert(cornerCanvasSide(rightParent)==1);assert(cornerCanvasSide(leftParent)==-1);
 }
 const float pastRight[5]={2.001f,263,400,64,1},pastLeft[5]={-402.001f,263,400,64,1};
 const float central[5]={-200,263,400,64,1},tooTall[5]={1,100,400,250,1};
 assert(!cornerCanvasSide(pastRight)&&!cornerCanvasSide(pastLeft));
 assert(!cornerCanvasSide(central)&&!cornerCanvasSide(tooTall));
 // AP observed bottom decoration and mirror: both need the same offset as
 // their respective already-anchored icons, even when they approach centre.
 auto bottomLeft=group(-449,261,-49,300),bottomRight=group(49,261,449,300);
 assert(choose(bottomLeft,1600,900).reason==Reason::ManualOrOverscan);
 assert(overscanComponentSide(bottomLeft)==-1&&overscanComponentSide(bottomRight)==1);
 assert(!overscanComponentSide(group(-481,261,-81,300))); // far manual overscan
 assert(!overscanComponentSide(group(81,261,481,300)));
 assert(!overscanComponentSide(group(-449,100,-49,139))); // not bottom aligned
 assert(!overscanComponentSide(group(-449,210,-49,300))); // too tall
 assert(!overscanComponentSide(group(-449,261,1,300))); // crossing centre
 assert(!overscanComponentSide(group(-449,261,-250,300))); // narrow manual panel
 auto invalidPanel=bottomLeft;invalidPanel.fault=true;assert(!overscanComponentSide(invalidPanel));
 // Same geometry can be deliberately fixed-canvas UI. The policy cannot tell;
 // this is an explicit false-positive class, not hidden behind a name test.
 auto intentionalFixedCanvas=ammo;assert(choose(intentionalFixedCanvas,1600,900).side==1);
 std::puts("PASS group edge policy: real capture bounds, center/manual/map/fullscreen/mixed exclusions, incomplete/mapping guard, aspect delta; geometric ambiguity explicit");
}
