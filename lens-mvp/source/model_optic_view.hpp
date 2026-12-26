#pragma once
#include "model_optic_cache.hpp"
#include "sight_pose_source.hpp"
#include "sight_probe_service.hpp"
#include "fov_probe.hpp"

namespace bf2oe_model {
// Invoked on the render thread only. Read the current weapon instance, not
// the ADS idle classification or a matrix retained from a previous draw.
static bool still_displayed(const Displayed& saved,const bf2oe_fov_probe::Sample& p) noexcept {
    namespace pose=bf2oe_sight_pose;
    if(!saved.instance||!saved.mesh||!p.weapon||!p.zoom||!p.ads||
       bf2oe_sight::Revision(saved.mesh)!=saved.revision)return false;
    __try {
        const auto* mesh=reinterpret_cast<const BYTE*>(saved.instance);
        const auto owner=saved.child?saved.child:p.weapon;
        const auto* object=reinterpret_cast<const BYTE*>(owner);
        if(saved.child&&(pose::field<uintptr_t>(object,0x28)!=p.weapon||pose::field<BYTE>(object,0x13d)))return false;
        return pose::field<uintptr_t>(object,0x38)==saved.instance&&
               pose::field<uintptr_t>(mesh,0x2ac)==owner&&!pose::field<U>(mesh,0x28c)&&
               pose::field<U>(mesh,0x258)==saved.mesh&&pose::field<U>(mesh,0x290)==saved.lod&&
               pose::field<U>(reinterpret_cast<const BYTE*>(p.zoom),0xc)==p.level;
    } __except(pose::read_filter(GetExceptionCode())) {return false;}
}
static void observe_segment(Observation& result,const bf2oe_fov_probe::Sample& owner,
                    uintptr_t wrapper,unsigned width,unsigned height,U base,U vertices,U faces) noexcept {
    namespace pose=bf2oe_sight_pose;
    result={};
    result.status="no_current_weapon";
    if(!owner.ads||!owner.actor||!owner.player||!owner.weapon||!owner.zoom||!owner.level||!wrapper)return;
    result.status="owner_binding_unavailable";
    if(!pose::imageBase||!pose::capture.load())return;
    __try {
        const auto* weapon=reinterpret_cast<const BYTE*>(owner.weapon);
        const auto* mesh=pose::field<const BYTE*>(weapon,0x38);
        if(!mesh||pose::field<const BYTE*>(mesh,0)!=pose::imageBase+pose::BundledMeshTable||
           pose::field<const BYTE*>(mesh,0x2ac)!=weapon||pose::field<U>(mesh,0x28c))return;
        const auto* renderer=pose::field<const BYTE*>(pose::imageBase,pose::RendererGlobal);
        if(!renderer||pose::field<uintptr_t>(renderer,0x0c)!=wrapper){result.status="wrong_device";return;}
        bf2oe_ads_sight::Owner viewOwner{};
        // The caller just obtained the live local player/weapon/zoom from
        // the FOV reader. Do not require the independent reload policy to be on.
        const float fov=pose::field<float>(mesh,0x268);
        if(!(fov>.1f&&fov<3.15f)||pose::field<U>(reinterpret_cast<const BYTE*>(owner.zoom),0xc)!=owner.level)return;
        viewOwner.lod=pose::field<U>(mesh,0x290);
        viewOwner.meshTemplate=pose::field<U>(mesh,0x258);
        result.instance=uintptr_t(mesh);result.mesh=viewOwner.meshTemplate;result.lod=viewOwner.lod;
        const auto* lod=pose::displayed_lod(mesh,viewOwner);
        result.revision=bf2oe_sight::Revision(result.mesh);
        if(!lod||!result.revision){result.status="no_live_model";return;}
        if(!catalog.get(result.mesh,result.revision,result.lod,result.selection)){
            result.status="no_compact_segment";return;
        }
        if(vertices)result.selection.guide_for(base,vertices,faces);
        if(!result.selection.unique()){result.status="multiple_candidates";return;}
        const auto& anchor=result.selection.anchor;
        const auto* view=pose::current_view();
        pose::Projection lens{};
        if(result.selection.sharedSegment){
            // The live vertex shader projects every part. Do not choose
            // from a CPU approximation or require an independent camera.
            result.width=width;result.height=height;
            result.status="gpu_component_selection";return;
        }
        const bool currentView=view&&pose::view_projection(view,lens);
        if(currentView){
            const auto* vp=reinterpret_cast<const float*>(view+8);
            if(vp[0]!=0||vp[1]!=0||vp[2]!=float(width)||vp[3]!=float(height)){
                result.status="viewport_changed";return;
            }
        }
        const auto* bones=pose::field<const float* const*>(mesh,0x25c);
        const auto count=pose::field<U>(lod,0);
        // RaObjectParameters starts at instance+34; its ViewProjection
        // payload at +50 is the copy published for this model, not VS c78.
        const auto* queued=reinterpret_cast<const float*>(mesh+0x84);
        // The current near view can already be dirty at the material draw.
        // A conflict rejects this CPU seed, not a verified native mesh replay.
        if(currentView&&std::memcmp(queued,view+0xfc,16*sizeof(float))){
            result.status="queued_projection_mismatch";return;
        }
        if(!bones||bones!=pose::field<const float* const*>(mesh,0x1d8)||count>MaxParts||anchor.part>=count||
           count!=pose::field<U>(mesh,0x1dc)||count>pose::field<U>(reinterpret_cast<const BYTE*>(result.mesh),0x120)||
           !bones[anchor.part]||!pose::affine(bones[anchor.part])){
            result.status="part_not_current";return;
        }
        // Work in clip X,Y,W directly. For this verified perspective layout
        // W is camera Z. No idle-pose estimate or second FOV scaling.
        const auto* part=bones[anchor.part];
        Matrix matrix;
        for(unsigned i=0;i<4;++i)for(unsigned j=0;j<3;++j){
            const unsigned col=j==2?3:j;
            const float* m=part+i*4;
            matrix.a[i][j]=m[0]*queued[col]+m[1]*queued[4+col]+m[2]*queued[8+col]+m[3]*queued[12+col];
        }
        const float nearPlane=currentView?lens.nearZ:1.e-5f;
        auto screen=project(anchor,matrix,1.f,1.f,nearPlane,width,height);
        if(result.revision!=bf2oe_sight::Revision(result.mesh)||pose::current_view()!=view||
           pose::field<const float* const*>(mesh,0x1d8)!=bones||bones[anchor.part]!=part||
           pose::field<const BYTE*>(weapon,0x38)!=mesh||pose::displayed_lod(mesh,viewOwner)!=lod||
           pose::field<float>(mesh,0x268)!=fov||pose::field<const BYTE*>(mesh,0x2ac)!=weapon||
           pose::field<U>(reinterpret_cast<const BYTE*>(owner.zoom),0xc)!=owner.level||
           pose::field<U>(mesh,0x290)!=result.lod||pose::field<U>(mesh,0x258)!=result.mesh){
            result={};result.status="model_changed";return;
        }
        result.width=width;result.height=height;result.pixel=screen;
        result.status=!screen.valid?"projection_rejected":!result.seed()?"hint_only":
            !currentView?"instance_projection":anchor.role==Role::Tube?"opaque_tube":
            anchor.role==Role::Ring?"ring_only":anchor.role==Role::Dual?"dual_pane":
            anchor.paired?"paired_model":"single_glass";
    } __except(pose::read_filter(GetExceptionCode())) {result={};result.status="model_read_failed";}
}
static void observe(Observation& result,const bf2oe_fov_probe::Sample& owner,
                    uintptr_t wrapper,unsigned width,unsigned height) noexcept {
    observe_segment(result,owner,wrapper,width,height,0,0,0);
}
}
