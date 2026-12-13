#include "../src/apply/gui_quad.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
static hudmath::Snapshot snapshot(){
    hudmath::Snapshot s;s.camera=1;s.renderer=2;s.target=3;s.contextEpoch=1;
    s.mode=1;s.width=800;s.height=600;s.nearPlane=.01f;s.farDistance=1;
    s.world=hudmath::identity();s.world[1][1]=-1;s.view=hudmath::identity();
    s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;
    s.projection[2][2]=1;s.projection[3][2]=-.01f;s.projection[3][3]=1;
    s.viewportWidth=s.targetWidth=1920;s.viewportHeight=s.targetHeight=1080;s.layoutState=1;return s;
}
static hudcanvas::Authority authority(){
    hudcanvas::Authority a;a.ordinaryHud=a.captureInactive=a.originalDomain=a.nativeHalfPixelEstablished=true;
    a.completeSinglePlaneBatch=a.cpuToUploadedVB=a.unchangedFloat3=a.finalCommit=a.nonInstanced=true;
    a.primitiveType=4;a.vertexCount=6;a.primitiveCount=2;a.stride=44;return a;
}
static hudcanvas::Plane rectangle(float x,float y,float w,float h){
    return {{{x,y,.5f},{x+w,y,.5f},{x+w,y+h,.5f},{x,y,.5f},{x+w,y+h,.5f},{x,y+h,.5f}}};
}
int main(){
    auto s=snapshot();auto a=authority();const auto small=rectangle(210,-270,150,150);
    auto r=hudgui::evaluate(a,small,s,s);assert(r&&r.policy==hudgui::Policy::HeightPreserving);
    assert(r.rows==hudmath::evaluate(s,s,hudmath::Target::CenteredHeightPreservingTicks).rows);
    // Equal X/Y pixels per design unit, no multiplication of an old shader POSITION.
    assert(std::fabs(double(r.rows[0][0])*1920+double(r.rows[1][1])*1080)<1e-5);
    for(unsigned i=0;i<4;++i){auto rotated=small;
        for(auto& v:rotated){const float x=v.x,y=v.y;v.x=(i&1?-y:x)+.25f*y;v.y=i&1?x:y;}
        r=hudgui::evaluate(a,rotated,s,s);assert(r&&r.policy==hudgui::Policy::HeightPreserving);}
    for(float offset:{0.f,.5f}){
        const auto screen=rectangle(-400-offset,-300-offset,800,600);
        r=hudgui::evaluate(a,screen,s,s);assert(r&&r.policy==hudgui::Policy::ViewportCover);
        assert(r.rows==hudmath::sourceRows(s.world,s.view,s.projection));
        assert(hudcanvas::evaluate(a,screen,s,s));
    }
    r=hudgui::evaluate(a,rectangle(-512,-512,1024,1024),s,s);
    assert(r&&r.policy==hudgui::Policy::ViewportCover&&r.rows[0][0]==2.f/800);
    // A rotated diamond's oversized bounding box is not proof of screen coverage.
    const hudcanvas::Plane diamond{{{0,-400,.5f},{500,0,.5f},{0,400,.5f},{0,-400,.5f},{0,400,.5f},{-500,0,.5f}}};
    r=hudgui::evaluate(a,diamond,s,s);assert(r&&r.policy==hudgui::Policy::HeightPreserving);
    for(unsigned fault=0;fault<7;++fault){auto p=small;
        if(fault==0)p[1].x=std::numeric_limits<float>::infinity();
        if(fault==1)p[4].z=.6f;
        if(fault==2)p[1]=p[0];
        if(fault==3)std::swap(p[4],p[5]);
        if(fault==4)p[5]=p[1];
        if(fault==5)p[4].x+=1;
        if(fault==6){p[2].x=p[4].x=220;p[2].y=p[4].y=-250;}
        assert(!hudgui::evaluate(a,p,s,s));
    }
    auto depth=small;for(auto& v:depth)v.z=2;assert(!hudgui::evaluate(a,depth,s,s));
    for(unsigned fault=0;fault<9;++fault){auto b=a;auto t=s;
        if(fault==0)b.cpuToUploadedVB=false;
  if(fault==1)b.completeSinglePlaneBatch=false;
        if(fault==2)b.nativeHalfPixelEstablished=false;
  if(fault==3)b.vertexCount=12;
        if(fault==4)t.width=1066;
  if(fault==5)t.layoutState=2;
        if(fault==6)t.world[0][0]=.75f;
  if(fault==7)t.viewportX=1;
        if(fault==8)t.projection[0][0]=2.f/1066;
        assert(!hudgui::evaluate(b,small,s,t));
    }
    puts("gui_quad: source-domain/fullscreen/overscan/convex geometry/height-preserving/rejection checks PASS");
}
