#pragma once
#include "fullcanvas.hpp"
namespace hudgui {
enum class Policy { None, HeightPreserving, ViewportCover };
struct Result {
    hudcanvas::Failure failure=hudcanvas::Failure::Authority;
    Policy policy=Policy::None;hudmath::Matrix rows{};hudlayoutplan::CanvasPlan plan{};
    explicit operator bool()const noexcept{return failure==hudcanvas::Failure::None;}
};
inline double cross(const hudcanvas::Vertex& a,const hudcanvas::Vertex& b,
                    const hudcanvas::Vertex& c)noexcept {
    return (double(b.x)-a.x)*(double(c.y)-a.y)-(double(b.y)-a.y)*(double(c.x)-a.x);
}
// Actual uploaded POSITION geometry, not resource identity or a fabricated tick.
// Four distinct corners, two non-overlapping equally wound triangles sharing
// their diagonal, and a convex boundary prove one planar GUI quadrilateral.
// Rotated rectangles/parallelograms are included; six arbitrary vertices are not.
inline bool boundary(const hudcanvas::Plane& p,hudcanvas::Vertex (&q)[4])noexcept {
    hudcanvas::Vertex unique[4]{};unsigned n=0,masks[2]{};
    for(unsigned i=0;i<6;++i){const auto& v=p[i];
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||v.z!=p[0].z)return false;
        unsigned j=0;for(;j<n;++j)if(v.x==unique[j].x&&v.y==unique[j].y)break;
        if(j==n){if(n==4)return false;unique[n++]=v;}
        masks[i/3]|=1u<<j;
    }
    if(n!=4)return false;
    const double a=cross(p[0],p[1],p[2]),b=cross(p[3],p[4],p[5]);
    if(!a||!b||(a>0)!=(b>0))return false;
    const unsigned shared=masks[0]&masks[1];unsigned diagonal[2]{},other[2]{},d=0,o=0;
    for(unsigned i=0;i<4;++i){if(shared&(1u<<i)){if(d==2)return false;diagonal[d++]=i;}
        else {if(o==2)return false;other[o++]=i;}}
    if(d!=2||o!=2)return false;
    q[0]=unique[diagonal[0]];q[1]=unique[other[0]];
    q[2]=unique[diagonal[1]];q[3]=unique[other[1]];
    const double first=cross(q[0],q[1],q[2]);if(!first)return false;
    for(unsigned i=1;i<4;++i){const double c=cross(q[i],q[(i+1)%4],q[(i+2)%4]);
        if(!c||(c>0)!=(first>0))return false;}
    return true;
}
inline bool coversViewport(const hudcanvas::Vertex (&q)[4],float offset)noexcept {
    const bool positive=cross(q[0],q[1],q[2])>0;
    for(unsigned i=0;i<4;++i){const hudcanvas::Vertex v{
        (i&1?400.f:-400.f)-offset,(i&2?300.f:-300.f)-offset,q[0].z};
        for(unsigned j=0;j<4;++j){const double c=cross(q[j],q[(j+1)%4],v);
            if(c&&((c>0)!=positive))return false;}}
    return true;
}
inline Result evaluateCertifiedGeometry(const hudcanvas::Plane& p,
                       const hudmath::Snapshot& s,const hudmath::Result& math)noexcept {
    // math is this callback's certified Stretch source, shared with fullcanvas.
    Result r;auto fail=[&](hudcanvas::Failure f){r.failure=f;return r;};
    if(!math)return fail(hudcanvas::Failure::Source);
    hudcanvas::Vertex q[4]{};if(!boundary(p,q))return fail(hudcanvas::Failure::Geometry);
    const double depth=double(math.rows[2][2])*p[0].z+math.rows[2][3];
    if(!std::isfinite(depth)||depth<0||depth>1)return fail(hudcanvas::Failure::Depth);
    // Test actual convex coverage, not just an oversize bounding box. These are
    // the two established native fullscreen classes (with/without append -0.5).
    // Preserve source-domain screen coverage; never infer or rewrite UV/scissor.
    r.rows=math.rows;
    if(coversViewport(q,0.f)||coversViewport(q,.5f)){
        r.policy=Policy::ViewportCover;r.plan=math.plan;
    }else {r.policy=Policy::HeightPreserving;
        r.plan=hudlayoutplan::CanvasPlan::resolve(math.plan.viewport,hudlayoutplan::Mapping::Centered);
        r.plan.projectRows(r.rows,s.world[0][0]);}
    r.failure=hudcanvas::Failure::None;return r;
}
inline Result evaluateGeometry(const hudcanvas::Plane& p,
                       const hudmath::Snapshot& emission,const hudmath::Snapshot& s)noexcept {
    return hudgui::evaluateCertifiedGeometry(p,s,hudmath::evaluate(emission,s,hudmath::Target::StretchPreservingGuiQuad));
}
inline Result evaluate(const hudcanvas::Authority& a,const hudcanvas::Plane& p,
                       const hudmath::Snapshot& emission,const hudmath::Snapshot& s)noexcept {
    if(!hudcanvas::authorized(a))return Result{};
    return hudgui::evaluateGeometry(p,emission,s);
}
} // namespace hudgui
