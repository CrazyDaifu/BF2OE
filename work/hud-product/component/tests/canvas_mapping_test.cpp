#include "../src/math/position_contract.hpp"
#include "../src/math/group_edge_anchor.hpp"
#include "../src/group_edge_runtime.hpp"
#include "../src/apply/fullcanvas.hpp"
#include "../src/apply/gui_quad.hpp"
#include <cassert>
#include <cstdio>
#include <limits>

static bool close(double a,double b,double epsilon=0.001) {
    return std::fabs(a-b)<epsilon;
}
static hudmath::Snapshot source(unsigned width,unsigned height) {
    hudmath::Snapshot s;
    s.camera=1;s.renderer=2;s.target=3;s.contextEpoch=4;
    s.mode=1;s.width=800;s.height=600;s.nearPlane=0;s.farDistance=100;
    s.world=s.view=hudmath::identity();s.world[1][1]=-1;
    s.projection=hudmath::identity();s.projection[0][0]=2.f/800;
    s.projection[1][1]=2.f/600;s.projection[2][2]=.01f;
    s.viewportWidth=s.targetWidth=width;s.viewportHeight=s.targetHeight=height;
    s.layoutState=1;return s;
}
static hudcanvas::Plane rectangle(float l,float t,float r,float b) {
    return {{{l,t,.5f},{r,t,.5f},{r,b,.5f},{l,t,.5f},{r,b,.5f},{l,b,.5f}}};
}
static void sharedPlan(unsigned width,unsigned height) {
    using namespace hudlayoutplan;
    const auto s=source(width,height);
    const auto centered=hudmath::evaluate(s,s,hudmath::Target::CenteredHeightPreservingGuiQuad);
    const auto stretched=hudmath::evaluate(s,s,hudmath::Target::StretchPreservingGuiQuad);
    assert(centered&&stretched&&centered.plan.valid&&stretched.plan.valid);
    assert(centered.plan.mapping==Mapping::Centered&&stretched.plan.mapping==Mapping::Stretch);
    assert(stretched.rows==hudmath::sourceRows(s.world,s.view,s.projection));
    const auto full=hudcanvas::evaluateGeometry(rectangle(-400,-300,400,300),s,s);
    const auto overscan=hudgui::evaluateGeometry(rectangle(-512,-384,512,384),s,s);
    const auto reticle=hudgui::evaluateGeometry(rectangle(-10,-10,10,10),s,s);
    assert(full&&overscan&&reticle&&full.plan.mapping==Mapping::Stretch&&
        overscan.plan.mapping==Mapping::Stretch&&reticle.plan.mapping==Mapping::Centered);
    auto px=[&](const hudmath::Matrix& rows,float x){return (rows[0][0]*x+rows[0][3]+1)*width*.5;};
    auto py=[&](const hudmath::Matrix& rows,float y){return (1-(rows[1][1]*y+rows[1][3]))*height*.5;};
    assert(close(px(full.rows,-400),0)&&close(px(full.rows,400),width));
    assert(close(px(reticle.rows,0),width*.5)&&close(py(reticle.rows,0),height*.5));
    assert(close(px(reticle.rows,10)-px(reticle.rows,-10),py(reticle.rows,10)-py(reticle.rows,-10)));
    const auto half=hudcanvas::evaluateGeometry(rectangle(-400.5f,-300.5f,399.5f,299.5f),s,s);
    assert(half&&close(px(half.rows,-400.5f),-.5)&&close(px(half.rows,399.5f),width-.5));
    const float parent[5]={-400,-300,800,600,1};
    for(int side:{-1,1}) {
        hudanchor::Runtime runtime;runtime.width=float(width);runtime.height=float(height);
        runtime.enter(1,1,{},parent,hudanchor::Runtime::ContainerBoundary::ObservedCanvas);
        hudanchor::TreeLayout component;component.valid=true;component.leaves=3;
        const float l=side<0?-395.f:355.f,r=l+40;
        component.group.add(l,260);component.group.add(r,260);component.group.add(r,280);component.group.add(l,280);
        component.group.finish(true,true);
        runtime.enter(2,2,component,parent,false);
        const float expected=runtime.viewport.edge>0?side*runtime.viewport.edge:0;
        assert(close(runtime.shift,expected));
        float placed[5];std::memcpy(placed,runtime.top()->adjusted,20);
        for(unsigned kind=0;kind<3;++kind) { // Picture/Text/Bar inherit one complete group owner.
            runtime.enter(3+kind,3+kind,component,placed,false,hudanchor::Runtime::FrameKind::Transform);
            assert(runtime.top()->ownShift==0&&close(runtime.shift,expected));
            const float emitted=l+runtime.shift; // Native local rectangle was already placed.
            auto rows=hudmath::sourceRows(s.world,s.view,s.projection);
            const auto plan=CanvasPlan::resolve(runtime.viewport,side<0?Mapping::Left:Mapping::Right);
            plan.projectRows(rows,1);
            assert(rows==centered.rows&&close(px(rows,emitted),px(centered.rows,l+expected)));
            assert(rows[0][3]==0); // No old-4:3 edge offset added again in draw.
            runtime.leave(3+kind,3+kind,hudanchor::Runtime::FrameKind::Transform);
        }
        runtime.leave(2,2);runtime.leave(1,1);
        assert(!runtime.depth&&!runtime.broken&&!runtime.viewportScoped);
    }
}
int main() {
    // Compare actual corrective projection with native layout, inverse input
    // math and group translation across aspect changes, including odd sizes.
    const unsigned sizes[][2]={{800,600},{1280,1024},{1920,1080},{1920,1200},{2560,1080},
        {5120,1440},{1333,777},{600,800}};
    for(const auto& size:sizes) {
        sharedPlan(size[0],size[1]);
        Bf2oeHudLayout::Canvas c;
        assert(Bf2oeHudLayout::ViewportCanvas(size[0],size[1],13,17,c));
        const auto s=source(size[0],size[1]);
        const auto m=hudmath::evaluate(s,s,hudmath::Target::CenteredHeightPreservingGuiQuad);
        assert(m);
        for(const double x:{0.,20.,400.,780.,800.}) {
            const double ndc=m.rows[0][0]*(x-400)+m.rows[0][3];
            const double pixel=13+(ndc+1)*size[0]*.5;
            assert(close(pixel,Bf2oeHudLayout::ToPixelX(x,c)));
            assert(close(Bf2oeHudLayout::FromPixelX(pixel,c),x));
        }
        const auto centered=Bf2oeHudLayout::ToPixels({370,270,20,20},c);
        assert(close(centered.width,centered.height));
        const auto full=Bf2oeHudLayout::ToPixels(Bf2oeHudLayout::FullScreenOriginal(c),c);
        assert(close(full.x,13)&&close(full.width,size[0])&&close(full.height,size[1]));
        hudanchor::Group g;g.add(380,260);g.add(396,260);g.add(396,280);g.add(380,280);g.finish(true,true);
        const auto edge=hudanchor::choose(g,float(size[0]),float(size[1]));
        if(c.edgeDelta>0) {
            assert(edge.side==1);
            const auto placed=Bf2oeHudLayout::ToPixels(
                Bf2oeHudLayout::PlaceOriginal({780,560,16,20},Bf2oeHudLayout::Right,c),c);
            const double shift=(placed.x-Bf2oeHudLayout::ToPixelX(780,c))*2/size[0];
            assert(close(shift,edge.ndcOffset,0.000001));
        } else assert(!edge.side);
    }
    Bf2oeHudLayout::Canvas c,old;
    assert(Bf2oeHudLayout::ViewportCanvas(1920,1080,0,0,c));old=c;
    assert(!Bf2oeHudLayout::ViewportCanvas(0,1080,0,0,c));
    assert(!Bf2oeHudLayout::ViewportCanvas(std::numeric_limits<double>::quiet_NaN(),1080,0,0,c));
    assert(c.width==old.width);
    assert(!Bf2oeHudLayout::NativeCanvas(600,800,0,0,c));
    assert(Bf2oeHudLayout::ViewportCanvas(600,800,0,0,c));
    auto invalid=source(1920,1080);invalid.world[0][0]=2;
    assert(!hudmath::evaluate(invalid,invalid,hudmath::Target::StretchPreservingGuiQuad));
    invalid=source(1920,1080);++invalid.viewportX;
    assert(!hudmath::evaluate(invalid,invalid,hudmath::Target::StretchPreservingGuiQuad));
    assert(!hudlayoutplan::CanvasPlan::resolve({},hudlayoutplan::Mapping::Stretch).valid);
    std::puts("PASS shared HUD canvas: one plan for layout/projection/fullscreen/reticle/half-pixel; Picture/Text/Bar single owner and eight viewports");
}
