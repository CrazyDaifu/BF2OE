#pragma once
#include "../../../../native/widescreen_hud/layout_policy.hpp"
#include "finite_float.hpp"
#include "layout_plan.hpp"
#include <array>
#include <cmath>
#include <cstdint>
namespace hudmath {
using Row=std::array<float,4>;
using Matrix=std::array<Row,4>; // Source: mathematical rows; Result: OUTPUT rows.
enum class Target { Unestablished, NativeSourceUnmodifiedInput, CenteredHeightPreservingTicks,
    CenteredHeightPreservingGuiQuad, StretchPreservingGuiQuad };
enum class Semantics { Unknown, HadamardWorldViewProjectionRowVector };
enum class Failure { None, MissingObservation, TargetUnestablished, EffectSemantics,
    SourceBindingMismatch, Nonfinite, CameraDomain, ProjectionMismatch,
    ViewChanged, TargetRelation, LayoutActiveOrUnknown, EmissionChanged, WNotOne, UnsupportedWorldScale };
struct Snapshot {
    uint64_t camera=0, renderer=0, target=0, contextEpoch=0;
    uint32_t mode=0, dirtyFlags=0;
    float width=0,height=0,nearPlane=0,farDistance=0;
    Matrix world{},view{},projection{};
    // Normalized logical matrices read from the actual bound effect parameters,
    // NOT c# guessed from a fixture. Capture after native binding/Commit.
    Matrix boundWorld{},boundView{},boundProjection{};
    uint32_t viewportX=0,viewportY=0,viewportWidth=0,viewportHeight=0;
    uint32_t targetWidth=0,targetHeight=0;
    // 0 unknown, 1 observed OFF, 2 active. Must come from actual modifier state.
    uint32_t layoutState=0;
    Semantics semantics=Semantics::Unknown;
};
struct Result { Failure failure=Failure::MissingObservation; Matrix rows{};hudlayoutplan::CanvasPlan plan{};
    explicit operator bool() const noexcept {return failure==Failure::None;} };
inline bool finite(const Matrix& a) noexcept {
    for(auto& r:a)for(float v:r)if(!finiteFloat(v))return false;
    return true;
}
inline Matrix identity() noexcept {Matrix m{};for(unsigned i=0;i<4;++i)m[i][i]=1;return m;}
// Models the recovered FX expression exactly in operation kind, never matrix mul.
// Volatile rounds each multiplication to float; not a bit-exact D3DX/GPU claim.
inline Matrix sourceRows(const Matrix& w,const Matrix& v,const Matrix& p) noexcept {
    Matrix out{};for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        volatile float a=w[i][j]*v[i][j];out[j][i]=a*p[i][j];
    }return out;
}
inline bool close(float a,float b) noexcept {
    return finiteFloat(a)&&finiteFloat(b)&&std::fabs(double(a)-b)<=1e-7*std::fmax(1.,std::fabs(double(b)));
}
inline bool projectionMatches(const Snapshot& s) noexcept {
    // 1C2FA0 calls D3DXMatrixOrthoLH(out,width,height,near,near+farDistance).
    Matrix expected{};expected[0][0]=2/s.width;expected[1][1]=2/s.height;
    expected[2][2]=1/s.farDistance;expected[3][2]=-s.nearPlane/s.farDistance;expected[3][3]=1;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
        if(!close(s.projection[i][j],expected[i][j]))return false;
    return true;
}
inline bool sameContext(const Snapshot& a,const Snapshot& b) noexcept {
    return a.camera==b.camera&&a.renderer==b.renderer&&a.target==b.target&&a.contextEpoch==b.contextEpoch&&
      a.mode==b.mode&&a.width==b.width&&a.height==b.height&&a.nearPlane==b.nearPlane&&a.farDistance==b.farDistance&&
      a.world==b.world&&a.view==b.view&&a.projection==b.projection&&a.layoutState==b.layoutState&&
      a.viewportX==b.viewportX&&a.viewportY==b.viewportY&&a.viewportWidth==b.viewportWidth&&a.viewportHeight==b.viewportHeight&&
      a.targetWidth==b.targetWidth&&a.targetHeight==b.targetHeight;
}
inline Result evaluate(const Snapshot& emission,const Snapshot& live,Target target) noexcept {
    Result r;auto fail=[&](Failure f){r.failure=f;return r;};
    if(!live.camera||!live.renderer||!live.target||!live.contextEpoch)return fail(Failure::MissingObservation);
    if(target==Target::Unestablished)return fail(Failure::TargetUnestablished);
    if(target==Target::NativeSourceUnmodifiedInput && live.semantics!=Semantics::HadamardWorldViewProjectionRowVector)return fail(Failure::EffectSemantics);
    if(!finite(live.world)||!finite(live.view)||!finite(live.projection))return fail(Failure::Nonfinite);
    if(target==Target::NativeSourceUnmodifiedInput && (live.world!=live.boundWorld||live.view!=live.boundView||live.projection!=live.boundProjection))return fail(Failure::SourceBindingMismatch);
    if(live.mode!=1||live.width!=800||live.height!=600||!finiteFloat(live.nearPlane)||live.nearPlane<0||
       !finiteFloat(live.farDistance)||live.farDistance<=0||(live.dirtyFlags&1))return fail(Failure::CameraDomain);
    if(!projectionMatches(live))return fail(Failure::ProjectionMismatch);
    if(live.view!=identity())return fail(Failure::ViewChanged);
    // First supported target relation: viewport is the full current render target.
    if(live.viewportX||live.viewportY||!live.viewportWidth||!live.viewportHeight||
       live.viewportWidth!=live.targetWidth||live.viewportHeight!=live.targetHeight)return fail(Failure::TargetRelation);
    if(live.layoutState!=1)return fail(Failure::LayoutActiveOrUnknown);
    if((emission.dirtyFlags&1)||!sameContext(emission,live))return fail(Failure::EmissionChanged);
    r.rows=sourceRows(live.world,live.view,live.projection);
    if(!finite(r.rows))return fail(Failure::Nonfinite);
    if(r.rows[3]!=Row{0,0,0,1})return fail(Failure::WNotOne);
    if(target==Target::CenteredHeightPreservingTicks||target==Target::CenteredHeightPreservingGuiQuad||
       target==Target::StretchPreservingGuiQuad) {
        // Explicit corrective policy, NOT inferred original shader intent.
        // Native camera orientation retained; no silently accepted World scaling.
        if(std::fabs(live.world[0][0])!=1||std::fabs(live.world[1][1])!=1)
            return fail(Failure::UnsupportedWorldScale);
        // Source rows, not old VS POSITION. Height fixes pixels/design-unit;
        // x_NDC = signX * 2*x*viewportHeight/(600*viewportWidth).
        const auto viewport=hudlayoutplan::Viewport::make(float(live.viewportWidth),float(live.viewportHeight));
        r.plan=hudlayoutplan::CanvasPlan::resolve(viewport,target==Target::StretchPreservingGuiQuad?
            hudlayoutplan::Mapping::Stretch:hudlayoutplan::Mapping::Centered);
        if(!r.plan.valid)
            return fail(Failure::TargetRelation);
        r.plan.projectRows(r.rows,live.world[0][0]);
    }
    r.failure=Failure::None;return r;
}
} // namespace hudmath
