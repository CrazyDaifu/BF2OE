#pragma once
#include "../math/position_contract.hpp"
#include <cstring>
namespace hudcanvas {
using hudmath::Snapshot; using hudmath::Matrix; using hudmath::Row;
struct Vertex { float x,y,z; };
using Plane=std::array<Vertex,6>;
enum class Failure { None, Authority, Source, Geometry, Depth, Packet };
struct Authority {
    // Receipts from the host, not inferred by this geometry classifier.
    bool ordinaryHud=false, captureInactive=false, originalDomain=false;
    bool nativeHalfPixelEstablished=false; // Checked append + actual RVA1DD4F0 == 0.5f.
    bool completeSinglePlaneBatch=false, cpuToUploadedVB=false;
    bool unchangedFloat3=false, finalCommit=false, nonInstanced=false;
    bool pureDevice=false;
    uint32_t primitiveType=0, vertexCount=0, primitiveCount=0, stride=0;
};
struct Result {
    Failure failure=Failure::Authority; Matrix rows{};hudlayoutplan::CanvasPlan plan{};
    explicit operator bool()const noexcept{return failure==Failure::None;}
};
// Guarded host read required. No raw game-pointer dereference, allocation or GPU read.
// Final ordinary draw: old=0,N=6, completed coverage/upload proved separately.
// Also usable at fast completion after separately proving that seam/interval.
template<class ReadWord>
bool capture(uint32_t quad,uint32_t packet,uint32_t old,uint32_t n,
             ReadWord read,Plane& out) noexcept {
    if(old!=0||n!=6||quad>UINT32_MAX-0x64u-264u||packet!=quad+0x64u)return false;
    Plane temp{};
    for(unsigned i=0;i<6;++i){float f[3];for(unsigned j=0;j<3;++j){uint32_t w=0;
      if(!read(packet+44*i+4*j,w))return false;
      std::memcpy(&f[j],&w,4);
    }temp[i]={f[0],f[1],f[2]};}
    out=temp;return true;
}
// The policy caller may reuse the same fresh Stretch source certificate for
// each uploaded plane. Geometry grants no upload or native ownership receipt.
inline Result evaluateCertifiedGeometry(const Plane& p,const Snapshot& s,const hudmath::Result& math) noexcept {
    Result r;auto fail=[&](Failure f){r.failure=f;return r;};
    if(!math)return fail(Failure::Source);
    r.rows=math.rows;r.plan=math.plan;
    // Native append subtracts 0.5 from X/Y at 8BC8B..8BD0B.
    // Recognize that exact class, never arbitrary near-edge tolerance.
    const bool halfPixel=(p[0].x==-400.5f||p[0].x==399.5f);
    const float offset=halfPixel?.5f:0.f;
    // First pixel-aligned class supports the proven conventional screen orientation.
    if(halfPixel&&(s.world[0][0]!=1||s.world[1][1]!=-1))return fail(Failure::Source);
    unsigned ids[6]{},masks[2]{};
    for(unsigned i=0;i<6;++i){const auto& v=p[i];
      if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
         (v.x+offset!=-400&&v.x+offset!=400)||(v.y+offset!=-300&&v.y+offset!=300))return fail(Failure::Geometry);
      if(v.z!=p[0].z)return fail(Failure::Depth);
      ids[i]=(v.x+offset==400?1u:0u)|(v.y+offset==300?2u:0u);masks[i/3]|=1u<<ids[i];
    }
    auto area=[&](unsigned i){return double(p[i+1].x-p[i].x)*(p[i+2].y-p[i].y)-double(p[i+1].y-p[i].y)*(p[i+2].x-p[i].x);};
    double a0=area(0),a1=area(3);
    // Both triangles distinct and equally wound, union all corners, shared edge diagonal.
    unsigned shared=masks[0]&masks[1];
    if(std::fabs(a0)!=480000||a0!=a1||(masks[0]|masks[1])!=15||
       (shared!=((1u<<0)|(1u<<3))&&shared!=((1u<<1)|(1u<<2))))return fail(Failure::Geometry);
    double depth=double(r.rows[2][2])*p[0].z+r.rows[2][3];
    if(!std::isfinite(depth)||depth<0||depth>1)return fail(Failure::Depth);
    if(halfPixel){
      // Undo source halfpixel, then retain exactly -0.5 destination pixel alignment.
      // Edges become [-0.5,VW-0.5] and [-0.5,VH-0.5], not scaled source halfpixels.
      r.plan.alignNativeHalfPixel(r.rows);
    }
    r.failure=Failure::None;return r;
}
inline Result evaluateGeometry(const Plane& p,const Snapshot& emission,const Snapshot& s) noexcept {
    return hudcanvas::evaluateCertifiedGeometry(p,s,hudmath::evaluate(emission,s,hudmath::Target::StretchPreservingGuiQuad));
}
inline bool authorized(const Authority& a)noexcept {
    return a.ordinaryHud&&a.captureInactive&&a.originalDomain&&a.nativeHalfPixelEstablished&&a.completeSinglePlaneBatch&&
       a.cpuToUploadedVB&&a.unchangedFloat3&&a.finalCommit&&a.nonInstanced&&!a.pureDevice&&
       a.primitiveType==4&&a.vertexCount==6&&a.primitiveCount==2&&a.stride==44;
}
inline Result evaluate(const Authority& a,const Plane& p,const Snapshot& emission,const Snapshot& s) noexcept {
    if(!authorized(a))return Result{};
    return evaluateGeometry(p,emission,s);
}
} // namespace hudcanvas
