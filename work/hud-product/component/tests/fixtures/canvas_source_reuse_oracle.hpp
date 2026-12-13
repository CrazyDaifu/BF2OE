// Frozen pre-reuse production source; only namespace references are renamed.
// Source identities: 7fe1fcee5248d3cee7c1f28db5ed06383621461e78312ce3452b1736de450240, 527bdcc504fca91fc152296b19385419c875ad2cd638cad9f7585aad08bc15b9, 355ec9ae9eb42fa5396ea1455a9a283158eb93f83460fa080984af8d83303e25
namespace legacy_hudcanvas { using namespace hudcanvas;
inline Result evaluateGeometry(const Plane& p,const Snapshot& emission,const Snapshot& s) noexcept {
    Result r;auto fail=[&](Failure f){r.failure=f;return r;};
    // Independent full-plane authority, never a fabricated tick producer receipt.
    const auto math=hudmath::evaluate(emission,s,hudmath::Target::StretchPreservingGuiQuad);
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
}
namespace legacy_hudgui { using namespace hudgui;
inline Result evaluateGeometry(const hudcanvas::Plane& p,
                       const hudmath::Snapshot& emission,const hudmath::Snapshot& s)noexcept {
    Result r;auto fail=[&](hudcanvas::Failure f){r.failure=f;return r;};
    const auto math=hudmath::evaluate(emission,s,hudmath::Target::CenteredHeightPreservingGuiQuad);
    if(!math)return fail(hudcanvas::Failure::Source);
    hudcanvas::Vertex q[4]{};if(!boundary(p,q))return fail(hudcanvas::Failure::Geometry);
    const double depth=double(math.rows[2][2])*p[0].z+math.rows[2][3];
    if(!std::isfinite(depth)||depth<0||depth>1)return fail(hudcanvas::Failure::Depth);
    // Test actual convex coverage, not just an oversize bounding box. These are
    // the two established native fullscreen classes (with/without append -0.5).
    // Preserve source-domain screen coverage; never infer or rewrite UV/scissor.
    if(coversViewport(q,0.f)||coversViewport(q,.5f)){
        r.policy=Policy::ViewportCover;r.rows=hudmath::sourceRows(s.world,s.view,s.projection);
        r.plan=hudlayoutplan::CanvasPlan::resolve(math.plan.viewport,hudlayoutplan::Mapping::Stretch);
        r.plan.projectRows(r.rows,s.world[0][0]);
    }else {r.policy=Policy::HeightPreserving;r.rows=math.rows;r.plan=math.plan;}
    r.failure=hudcanvas::Failure::None;return r;
}
}
namespace legacy_hudapply { using namespace hudapply; struct Admission {
    struct CanvasContext {hudcanvas::Authority authority;hudmath::Snapshot live;bool valid=false;};
    // Shared evidence builder; neither source nor GUI receipts grant geometry authority.
    static CanvasContext canvasContext(hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudcanvas::Plane& plane,
        bool planeUploadReceipt,bool nativeHalfPixel) {
        CanvasContext context;auto& authority=context.authority;
        authority.ordinaryHud=draw.ordinary;authority.captureInactive=draw.valid;
        authority.originalDomain=source&&source->domainSites==hudbatchmath::NativeDomainMask;
        authority.nativeHalfPixelEstablished=nativeHalfPixel;
        authority.completeSinglePlaneBatch=core.wantsCompleteBatchStream(draw)&&draw.count==6;
        authority.cpuToUploadedVB=planeUploadReceipt;authority.unchangedFloat3=draw.declarationFloat3;
        authority.finalCommit=draw.valid;authority.nonInstanced=draw.ordinaryFrequency;
        authority.primitiveType=draw.type;authority.vertexCount=draw.count;
        authority.primitiveCount=draw.primitiveCount;authority.stride=draw.streamStride;
        auto& live=context.live;
        const bool sourceValid=source&&emission.valid&&emission.generation==core.batch.generation&&
            emission.covered==draw.count&&hudbatchmath::sameSource(emission.source,*source);
        if(sourceValid){live.renderer=source->renderer;live.camera=source->camera;live.contextEpoch=source->epoch;
            live.mode=source->mode;live.dirtyFlags=source->dirty;live.width=source->width;live.height=source->height;
            live.nearPlane=source->nearPlane;live.farDistance=source->farDistance;
            live.world=source->world;live.view=source->view;live.projection=source->projection;
            live.target=evidence.target;live.viewportX=evidence.x;live.viewportY=evidence.y;
            live.viewportWidth=evidence.width;live.viewportHeight=evidence.height;
            live.targetWidth=evidence.targetWidth;live.targetHeight=evidence.targetHeight;
            live.layoutState=authority.originalDomain?1:0;}
        (void)plane;context.valid=sourceValid&&evidence.viewportObserved;return context;
    }

static bool weaponGuiPolicy(Kind& kind,hudp0::Matrix& rows,hudlayoutplan::CanvasPlan& plan,const hudmath::Snapshot& live,bool weaponGui) {
        if(!weaponGui||(kind!=Kind::FullCanvas&&kind!=Kind::OverscanCanvas))return true;
        const auto corrected=hudmath::evaluate(live,live,hudmath::Target::CenteredHeightPreservingGuiQuad);
        if(!corrected)return false;
        kind=Kind::WeaponGuiQuad;rows=corrected.rows;plan=corrected.plan;return true;
    }
static CanvasPolicyResult planePolicy(const CanvasContext& c,const hudcanvas::Plane& plane,bool weaponGui) {
        CanvasPolicyResult r;
        const auto full=legacy_hudcanvas::evaluateGeometry(plane,c.live,c.live);
        if(full){r.kind=Kind::FullCanvas;r.rows=full.rows;r.plan=full.plan;}
        else {
            const auto gui=legacy_hudgui::evaluateGeometry(plane,c.live,c.live);
            if(!gui){r.reason=gui.failure==hudcanvas::Failure::Source?AdmissionReason::Math:AdmissionReason::Geometry;return r;}
            r.kind=gui.policy==hudgui::Policy::ViewportCover?Kind::OverscanCanvas:Kind::GeneralGuiQuad;
            r.rows=gui.rows;r.plan=gui.plan;
        }
        if(!weaponGuiPolicy(r.kind,r.rows,r.plan,c.live,weaponGui)){r.kind=Kind::None;r.reason=AdmissionReason::Math;return r;}
        r.reason=AdmissionReason::Admitted;return r;
    }
static CanvasPolicyResult fastBatchPolicy(hud_batch::Core& core,hud_batch::Draw draw,
        const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
        const hudbatchmath::DrawEvidence& evidence,const hudgui::FastBatchReceipt& packets,bool nativeHalfPixel) {
        CanvasPolicyResult result;
        if(packets.slow){result.batchReason=BatchGeometryReason::Slow;return result;}
        if(!packets.matches(core.batch.generation,draw.quad,draw.count)||!core.wantsCompleteBatchStream(draw)){
            result.batchReason=BatchGeometryReason::Receipt;return result;}
        const auto c=canvasContext(core,draw,emission,source,evidence,packets.planes[0],true,nativeHalfPixel);
        if(!c.valid||!c.authority.originalDomain||!nativeHalfPixel){result.reason=AdmissionReason::Math;result.batchReason=BatchGeometryReason::Source;return result;}
        const bool weaponGui=packets.weaponGuiBatchMatches(core.batch.generation,draw.quad,draw.count);
        for(unsigned i=0;i<packets.fast;++i){const auto plane=planePolicy(c,packets.planes[i],weaponGui);
            if(!plane){result.kind=Kind::None;result.reason=plane.reason;
                result.batchReason=plane.reason==AdmissionReason::Math?BatchGeometryReason::Source:BatchGeometryReason::Geometry;return result;}
            if(i&&(plane.kind!=result.kind||plane.rows!=result.rows)){result.kind=Kind::None;result.batchReason=BatchGeometryReason::Mixed;return result;}
            result=plane;
        }
        result.reason=AdmissionReason::Admitted;return result;
    }
};}
