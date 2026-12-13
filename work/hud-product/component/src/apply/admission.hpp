#pragma once
#include "../batch_core.hpp"
#include "../batch_math_capture.hpp"
#include "fullcanvas.hpp"
#include "gui_quad.hpp"
#include "gui_batch_receipt.hpp"
#include "../p0b/scoped_d3d9.hpp"
namespace hudapply {
enum class AdmissionReason { Admitted, Provenance, Math, Geometry, Shader, Device, Count };
enum class Kind { None, NativeTick, FullCanvas, GeneralGuiQuad, OverscanCanvas, WeaponGuiQuad };
enum class BatchGeometryReason : unsigned { None, Receipt, Slow, Mixed, Geometry, Source, MapScope, MapUpload };
struct CanvasPolicyResult {
    BatchGeometryReason batchReason=BatchGeometryReason::None;
    AdmissionReason reason=AdmissionReason::Geometry;Kind kind=Kind::None;hudp0::Matrix rows{};hudlayoutplan::CanvasPlan plan{};
    bool coverFirstThenNative=false;
    MixedHudDraw mixedHud{};
    explicit operator bool()const{return kind!=Kind::None;}
};
// Read-only planning API. Context and implementation helpers remain private;
// Admission below is the sole producer of a consumable corrective draw.
class CanvasPolicy {
    struct Context {hudcanvas::Authority authority;hudmath::Snapshot live;bool valid=false;};
    // Shared evidence builder; neither source nor GUI receipts grant geometry authority.
    static Context canvasContext(const hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,
        bool planeUploadReceipt,bool nativeHalfPixel) {
        Context context;
        context.valid=hudbatchmath::snapshotForDraw(emission,core.batch.generation,draw.count,
            source,evidence,context.live)==hudbatchmath::Reason::Admitted;
        auto& authority=context.authority;
        authority.ordinaryHud=draw.ordinary;authority.captureInactive=draw.valid;
        authority.originalDomain=context.live.layoutState==1;
        authority.nativeHalfPixelEstablished=nativeHalfPixel;
        authority.completeSinglePlaneBatch=core.wantsCompleteBatchStream(draw)&&draw.count==6;
        authority.cpuToUploadedVB=planeUploadReceipt;authority.unchangedFloat3=draw.declarationFloat3;
        authority.finalCommit=draw.valid;authority.nonInstanced=draw.ordinaryFrequency;
        authority.primitiveType=draw.type;authority.vertexCount=draw.count;
        authority.primitiveCount=draw.primitiveCount;authority.stride=draw.streamStride;
        return context;
    }
    static bool depthInRange(const hudmath::Result& math,float z)noexcept {
        const double depth=double(math.rows[2][2])*z+math.rows[2][3];
        return std::isfinite(depth)&&depth>=0&&depth<=1;
    }
    static bool cornerRunsHaveValidGeometry(const hudgui::FastBatchReceipt& packets,const hudmath::Result& math)noexcept {
        for(unsigned k=0;k<packets.mixedCorner.count;++k){
            const auto& run=packets.mixedCorner.runs[k];
            if(!run.corrected)continue;
            hudgui::Bounds bounds;
            for(unsigned i=run.first;i<run.first+run.vertices;++i){
                float xyz[3];
                std::memcpy(xyz,packets.mapPositionBits[i],sizeof xyz);
                if(!std::isfinite(xyz[0])||!std::isfinite(xyz[1])||!depthInRange(math,xyz[2]))return false;
                bounds.add({xyz[0],xyz[1],xyz[2]});
            }
            // Several real non-cover appends may still span the old viewport
            // together. Do not center a corrected range with that ambiguity.
            if(!bounds.valid||bounds.coversLegacyCanvas())return false;
        }
        return true;
    }
    // One geometry-to-canvas decision for a single uploaded plane or each plane
    // of a complete batch. The caller supplies the corresponding fresh receipt.
public:
    // Pure geometry/source policy; never consumes a Core ticket.
    static CanvasPolicyResult plane(const hudmath::Snapshot& live,const hudcanvas::Plane& plane,bool weaponGui,const hudmath::Result& math) {
        CanvasPolicyResult r;
        const auto full=hudcanvas::evaluateCertifiedGeometry(plane,live,math);
        if(full){r.kind=Kind::FullCanvas;r.rows=full.rows;r.plan=full.plan;}
        else {
            const auto gui=hudgui::evaluateCertifiedGeometry(plane,live,math);
            if(!gui){r.reason=gui.failure==hudcanvas::Failure::Source?AdmissionReason::Math:AdmissionReason::Geometry;return r;}
            r.kind=gui.policy==hudgui::Policy::ViewportCover?Kind::OverscanCanvas:Kind::GeneralGuiQuad;
            r.rows=gui.rows;r.plan=gui.plan;
        }
        // Fullscreen geometry keeps its coverage rows, including pixel alignment.
        // The native weapon role selects the X-only shader rewrite.
        if(weaponGui&&(r.kind==Kind::FullCanvas||r.kind==Kind::OverscanCanvas))r.kind=Kind::WeaponGuiQuad;
        r.reason=AdmissionReason::Admitted;return r;
    }
    // Non-authorizing probe; weaponGui must come from a complete, successfully
    // uploaded role receipt. A current ADS/index value cannot supply this role.
    static CanvasPolicyResult single(const hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudcanvas::Plane& plane,
        bool planeUploadReceipt,bool nativeHalfPixel,bool weaponGui=false) {
        CanvasPolicyResult r;
        const auto c=canvasContext(core,draw,emission,source,evidence,planeUploadReceipt,nativeHalfPixel);
        if(!c.valid){r.reason=AdmissionReason::Math;return r;}
        if(!hudcanvas::authorized(c.authority))return r;
        const auto math=hudmath::evaluate(c.live,c.live,hudmath::Target::StretchPreservingGuiQuad);
        return CanvasPolicy::plane(c.live,plane,weaponGui,math);
    }
    static CanvasPolicyResult fastBatch(const hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudgui::FastBatchReceipt& packets,bool nativeHalfPixel) {
        CanvasPolicyResult result;
        if(packets.slow){result.batchReason=BatchGeometryReason::Slow;return result;}
        if(!packets.matches(core.batch.generation,draw.quad,draw.count)||!core.wantsCompleteBatchStream(draw)){
            result.batchReason=BatchGeometryReason::Receipt;return result;}
        const auto c=canvasContext(core,draw,emission,source,evidence,true,nativeHalfPixel);
        if(!c.valid||!c.authority.originalDomain||!nativeHalfPixel){result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
        const bool weaponGui=packets.weaponGuiBatchMatches(core.batch.generation,draw.quad,draw.count);
        // One certificate for this callback's unchanged source, no cross-draw
        // cache. Each plane still makes its own geometry and row comparison.
        const auto math=hudmath::evaluate(c.live,c.live,hudmath::Target::StretchPreservingGuiQuad);
        for(unsigned i=0;i<packets.fast;++i){const auto onePlane=plane(c.live,packets.planes[i],weaponGui,math);
            if(!onePlane){result.kind=Kind::None;result.reason=onePlane.reason;
                result.batchReason=onePlane.reason==AdmissionReason::Math?BatchGeometryReason::Source:BatchGeometryReason::Geometry;return result;}
            if(i&&(onePlane.kind!=result.kind||onePlane.rows!=result.rows)){
                // A two-quad stream may put a complete Picture cover ahead of
                // a separate foreground quad. Preserve the latter's native shader.
                if(i==1&&packets.fast==2&&packets.directCoverFirst&&!packets.mapScopes&&
                   (result.kind==Kind::FullCanvas||result.kind==Kind::OverscanCanvas||result.kind==Kind::WeaponGuiQuad)&&
                   onePlane.kind==Kind::GeneralGuiQuad){
                    result.kind=Kind::WeaponGuiQuad;result.coverFirstThenNative=true;return result;
                }
                result.kind=Kind::None;result.batchReason=BatchGeometryReason::Mixed;return result;
            }
            result=onePlane;
        }
        result.reason=AdmissionReason::Admitted;return result;
    }
    static CanvasPolicyResult mapBatch(const hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudgui::FastBatchReceipt& packets,bool nativeHalfPixel) {
        CanvasPolicyResult result;
        if(!core.wantsCompleteBatchStream(draw)){result.batchReason=BatchGeometryReason::Receipt;return result;}
        if(!packets.mapBatchMatches(core.batch.generation,draw.quad,draw.count)){
            result.batchReason=BatchGeometryReason::MapScope;return result;}
        const auto c=canvasContext(core,draw,emission,source,evidence,packets.mapUploaded,nativeHalfPixel);
        if(!c.valid||!c.authority.originalDomain||!nativeHalfPixel){
            result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
        const bool cover=packets.mapBoundsCoverViewport();
        if(cover){
            // The typed full Map keeps its native source transform. Sharing the
            // canvas kernel must not impose the ordinary quad's World-scale gate.
            result.plan=hudlayoutplan::CanvasPlan::resolve(
                hudlayoutplan::Viewport::make(float(c.live.viewportWidth),float(c.live.viewportHeight)),hudlayoutplan::Mapping::Stretch);
            result.rows=hudmath::sourceRows(c.live.world,c.live.view,c.live.projection);
            if(!result.plan.valid||!hudmath::finite(result.rows)){
                result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
            result.plan.projectRows(result.rows,c.live.world[0][0]);
        }else{
            const auto mapped=hudmath::evaluate(c.live,c.live,hudmath::Target::CenteredHeightPreservingGuiQuad);
            if(!mapped){result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
            result.rows=mapped.rows;result.plan=mapped.plan;
        }
        // Mini geometry already includes its one upstream layout-owner shift;
        // maxi/commander retains its native rectangle. Mapping never adds a
        // second placement offset to either path.
        result.kind=cover?Kind::FullCanvas:Kind::GeneralGuiQuad;
        result.reason=AdmissionReason::Admitted;return result;
    }
    // Ordinary text/triangles and mixed native +3/+6 streams need the same
    // canvas as their upstream placement owner. A rectangle-only rule leaves
    // placed vertices stretched when the MOD has no widescreen shader.
    // Source/upload authority stays identical; a real coverage packet and any
    // typed Map retain their existing, separate fullscreen/Map policy.
    static CanvasPolicyResult generalBatch(const hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudgui::FastBatchReceipt& packets,bool nativeHalfPixel,
        bool mixedCorner=false) {
        CanvasPolicyResult result;
        const bool matched=mixedCorner?packets.mixedDeploymentCornerMatches(core.batch.generation,draw.quad,draw.count):
            packets.generalBatchMatches(core.batch.generation,draw.quad,draw.count);
        if(!core.wantsCompleteBatchStream(draw)||!matched){
            result.batchReason=BatchGeometryReason::Receipt;return result;
        }
        const auto c=canvasContext(core,draw,emission,source,evidence,true,nativeHalfPixel);
        if(!c.valid||!c.authority.originalDomain||!nativeHalfPixel){
            result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;
        }
        const auto math=hudmath::evaluate(c.live,c.live,hudmath::Target::CenteredHeightPreservingGuiQuad);
        if(!math){result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
        const bool validGeometry=mixedCorner?cornerRunsHaveValidGeometry(packets,math):
            depthInRange(math,packets.minZ)&&depthInRange(math,packets.maxZ);
        if(!validGeometry){
            result.batchReason=BatchGeometryReason::Geometry;return result;
        }
        if(mixedCorner)result.mixedHud=packets.mixedCorner;
        result.rows=math.rows;result.plan=math.plan;result.kind=Kind::GeneralGuiQuad;
        result.reason=AdmissionReason::Admitted;return result;
    }
};
class Admission {
    friend class Manager;
    AdmissionReason reason_=AdmissionReason::Provenance;
    Kind kind_=Kind::None; IDirect3DDevice9* device_=nullptr;
    hudp0::Matrix rows_{}; unsigned type_=0,start_=0,count_=0; bool consumed_=false,coverFirstThenNative_=false;
    MixedHudDraw mixedHud_{};
public:
    Admission()=default;
    Admission(const Admission&)=delete; Admission& operator=(const Admission&)=delete;
    Admission(Admission&& b)noexcept:reason_(b.reason_),kind_(b.kind_),device_(b.device_),rows_(b.rows_),type_(b.type_),start_(b.start_),count_(b.count_),consumed_(b.consumed_),coverFirstThenNative_(b.coverFirstThenNative_),mixedHud_(b.mixedHud_) {b.consumed_=true;}
    unsigned reason()const{return static_cast<unsigned>(reason_);}
    Kind kind()const{return kind_;}
    bool valid()const{return kind_!=Kind::None&&!consumed_;}

    // Non-authorizing callback-local gates observed before native/D3D capture.
    // Keep that original phase: later invalidation must still reach one reject/
    // consume attempt, rather than silently change the selected fallback policy.
    struct Candidates {
        bool tick=false,completeGui=false,plane=false,multi=false,map=false,general=false;
        bool any()const noexcept{return tick||plane||multi||map||general;}
    };
    static Candidates candidates(const hud_batch::Core& core,const hud_batch::Draw& draw,
        const hudgui::FastBatchReceipt& packets) {
        Candidates c;c.tick=core.wantsWholeBatchStream(draw);c.completeGui=core.wantsCompleteBatchStream(draw);
        c.plane=draw.count==6&&c.completeGui;
        c.multi=draw.count>6&&c.completeGui&&packets.valid&&packets.fastOnly;
        c.map=draw.count>=3&&c.completeGui&&packets.mapBatchMatches(core.batch.generation,draw.quad,draw.count);
        c.general=c.completeGui&&packets.generalBatchMatches(core.batch.generation,draw.quad,draw.count);
        return c;
    }
    enum class DecisionRoute { None, Tick, Canvas };
    struct Decision {
        DecisionRoute route=DecisionRoute::None;
        CanvasPolicyResult canvas{};
        hudbatchmath::Certificate tick{};
        hudlayoutplan::Viewport viewport{};
    };
    // One live callback owns route selection, certification and ticket consumption.
    // Diagnostics receive only copied results from this selection. No caller-
    // supplied plan or certificate can authorize the returned Admission.
    static Admission resolve(hud_batch::Core& core,hud_batch::Draw draw,const Candidates& candidates,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudcanvas::Plane& plane,
        bool planeUploadReceipt,const hudgui::FastBatchReceipt& packets,
        bool nativeHalfPixel,IDirect3DDevice9* device,Decision& decision,bool deploymentCoverOnly=false,
        bool deploymentMixedCornerOnly=false) {
        decision={};Admission a;
        const bool tickCandidate=candidates.tick,planeCandidate=candidates.plane,
            multiCandidate=candidates.multi,mapCandidate=candidates.map;
        if(deploymentMixedCornerOnly){
            if(deploymentCoverOnly||!candidates.completeGui)return a;
            decision.canvas=CanvasPolicy::generalBatch(core,draw,emission,source,evidence,packets,nativeHalfPixel,true);
        }else{
            if(!candidates.any())return a;
            const bool weapon=packets.weaponGuiBatchMatches(core.batch.generation,draw.quad,draw.count);
            decision.canvas=mapCandidate?CanvasPolicy::mapBatch(core,draw,emission,source,evidence,packets,nativeHalfPixel):
                multiCandidate?CanvasPolicy::fastBatch(core,draw,emission,source,evidence,packets,nativeHalfPixel):
                planeCandidate?CanvasPolicy::single(core,draw,emission,source,evidence,plane,planeUploadReceipt,nativeHalfPixel,weapon):CanvasPolicyResult{};
            // Fill a missing ordinary geometry route only. Never override an
            // established Map, tick, source failure or accepted coverage decision.
            if(candidates.general&&!tickCandidate&&!mapCandidate&&!decision.canvas&&decision.canvas.reason!=AdmissionReason::Math)
                decision.canvas=CanvasPolicy::generalBatch(core,draw,emission,source,evidence,packets,nativeHalfPixel);
        }
        if(deploymentCoverOnly){
            if(!packets.deploymentCoverBatchMatches(core.batch.generation,draw.quad,draw.count)||
               decision.canvas.kind!=Kind::WeaponGuiQuad)return a;
            // A whole multi-plane draw requires per-append sight evidence.
            // Keep the existing isolated cover followed by native foreground.
            if(draw.count!=6&&!decision.canvas.coverFirstThenNative&&
               !(packets.allDeploymentCovers&&decision.canvas.plan.mapping==hudlayoutplan::Mapping::Stretch))return a;
        }
        const bool chooseCanvas=deploymentMixedCornerOnly||mapCandidate||multiCandidate||
            (bool(decision.canvas)&&decision.canvas.kind!=Kind::GeneralGuiQuad);
        if(tickCandidate&&!chooseCanvas) {
            decision.route=DecisionRoute::Tick;
            decision.tick=hudbatchmath::certify(emission,core.batch.generation,draw.count,source,evidence,&decision.viewport);
            draw.mathCertified=bool(decision.tick);
            const auto verdict=core.consumeWholeBatchOwnedSameTarget(draw);
            if(verdict!=hud_batch::Ok){a.reason_=decision.tick?AdmissionReason::Provenance:AdmissionReason::Math;return a;}
            if(!decision.tick){a.reason_=AdmissionReason::Math;return a;}
            if(!draw.shaderStructural){a.reason_=AdmissionReason::Shader;return a;}
            if(!device||uintptr_t(device)!=draw.owner.device){a.reason_=AdmissionReason::Device;return a;}
            a.rows_=decision.tick.rows;a.kind_=Kind::NativeTick;
        }else {
            decision.route=DecisionRoute::Canvas;
            if(core.consumeCompleteBatchProvenance(draw)!=hud_batch::Ok)return a;
            if(!decision.canvas){a.reason_=decision.canvas.reason;return a;}
            if(!draw.shaderStructural){a.reason_=AdmissionReason::Shader;return a;}
            if(!device||uintptr_t(device)!=draw.owner.device){a.reason_=AdmissionReason::Device;return a;}
            a.rows_=decision.canvas.rows;a.kind_=decision.canvas.kind;
            a.coverFirstThenNative_=decision.canvas.coverFirstThenNative;
            a.mixedHud_=decision.canvas.mixedHud;
        }
        a.reason_=AdmissionReason::Admitted;a.device_=device;
        a.type_=draw.type;a.start_=draw.start;a.count_=draw.primitiveCount;return a;
    }
};
}
