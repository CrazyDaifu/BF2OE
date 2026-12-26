#pragma once
#include "gpu_aperture.hpp"
#include "model_optic_cache.hpp"
#include "scene_receipt.hpp"
#include "fov_probe.hpp"
#include "hud_gui_reference.hpp"
#include <cstring>

namespace bf2oe_aperture {
// One manual capture, never retained across Present/Reset. The observed clear
// is not automatically a renderer world boundary. A hole is not an optic.
using ModelRead=void (*)(bf2oe_model::Observation&,const bf2oe_fov_probe::Sample&,uintptr_t,unsigned,unsigned);
struct Trial {
    bf2oe_model::Observation model{};
    bool modelSeed=false,search=false,transparentHint=false;
    bool agrees=false;
    const char* scanDirection="not_evaluated";
    bf2oe_scene::Snapshot input{};
    uintptr_t device=0;
    unsigned clears=0,tid=0;
    uint64_t ordinal=0;
    bool verified=false,attempted=false,restored=true,read=false;
    const char* status="no_primary_clear";
    const char* source="none";
    const char* material="unknown";
    const char* clearance="not_seen";
    bool qualified=false;
    HRESULT clearHr=S_FALSE;
    HRESULT hr=S_FALSE;
    unsigned configuredPercent=0;
    bool withinExtent=false;
    float box[4]{};
    uint32_t owner[5]{};
    unsigned hudIndex=0,hudSight=0;
    bool hudMismatch=false;
    bool same_owner(const bf2oe_fov_probe::Sample& p)const{
        return attempted&&p.ads&&owner[0]==p.player&&owner[1]==p.actor&&owner[2]==p.weapon&&
            owner[3]==p.zoom&&owner[4]==p.level;
    }
    void note_reticle(IDirect3DDevice9* d,const bf2oe_fov_probe::Sample& p,unsigned sight,unsigned active,unsigned drawn){
        if(!attempted)return;
        if(!qualified||device!=uintptr_t(d)||tid!=GetCurrentThreadId()||!same_owner(p)||!sight||!active||drawn!=active||
           (hudIndex&&(hudIndex!=drawn||hudSight!=sight))){hudMismatch=true;return;}
        const auto live=bf2oe_scene::Snapshot::read(d);
        if(live.back!=input.back||!input.bound.matches(live.bound)){hudMismatch=true;return;}
        hudIndex=drawn;hudSight=sight;
    }
    const char* evidence()const{
        if(!read||box[2]<=box[0]||box[3]<=box[1])return "no_geometry";
        if(hudMismatch)return "conflicting_hud";
        if(!hudIndex||!hudSight||hudSight==bf2oe_hud_gui::GenericSide)return "geometry_only";
        if(!strcmp(material,"bound_marker")||!strcmp(material,"bound_glass_hint"))
            return "bound_optic_and_hud";
        return "distinct_ads_hud";
    }
    void observe_clear(IDirect3DDevice9* d,HRESULT result,bool exact,bool known){
        if(attempted){
            // Never join a later HUD observation across another depth clear.
            qualified=false;
            return;
        }
        const auto x=bf2oe_scene::Snapshot::read(d);
        if(qualified&&input.bound.depth&&x.bound.depth&&input.bound.depth!=x.bound.depth&&
           x.bound.color&&x.bound.color!=input.bound.color)return;
        qualified=false;clearHr=result;
        clearance=result!=S_OK?"failed":!exact?"different_clear":!x.bound.full()?"missing_domain":
            !x.back?"missing_back":x.bound.color!=x.back?(known?"world_intermediate":"offscreen"):"primary";
        if(result!=S_OK||!exact||!x.bound.full()||!x.back||(!known&&x.bound.color!=x.back)){
            input=x;verified=false;device=uintptr_t(d);tid=GetCurrentThreadId();
            status="unqualified_clear";return;
        }
        qualified=true;++clears;input=x;device=uintptr_t(d);tid=GetCurrentThreadId();verified=known;
        status="waiting_current_ads";
    }
    bool ready()const{return qualified&&!attempted;}
    void sample(IDirect3DDevice9* d,const bf2oe_fov_probe::Sample& p,UINT maximum,
                uint64_t draw,const char* provenance,ModelRead inspect=nullptr,uintptr_t wrapper=0,Context* shared=nullptr,
                IDirect3DTexture9* support=nullptr){
        if(!ready()||!p.ads||!p.level||!p.player||!p.actor||!p.weapon||!p.zoom)return;
        if(tid!=GetCurrentThreadId()||device!=uintptr_t(d)){
            status="device_or_thread_changed";return;
        }
        auto live=bf2oe_scene::Snapshot::read(d);
        if(!input.bound.matches(live.bound)||input.back!=live.back){
            status="target_or_depth_changed";return;
        }
        configuredPercent=maximum;attempted=true;source=provenance;ordinal=draw;
        owner[0]=p.player;owner[1]=p.actor;owner[2]=p.weapon;owner[3]=p.zoom;owner[4]=p.level;
        const auto& v=live.bound.vp;
        Context local;
        Context& ctx=shared?*shared:local;
        // The projection provides the seed, never an expected aperture diameter.
        if(inspect)inspect(model,p,wrapper,v.Width,v.Height);
        modelSeed=model.seed()&&model.width==v.Width&&model.height==v.Height;
        const UINT x=modelSeed?UINT(model.pixel.x):v.Width/2;
        const UINT y=modelSeed?UINT(model.pixel.y):v.Height/2;
        search=true;transparentHint=support!=nullptr;
        auto r=evaluate(d,ctx,{reinterpret_cast<IDirect3DSurface9*>(live.bound.color),
            reinterpret_cast<IDirect3DSurface9*>(live.bound.depth),v,x,y,maximum,modelSeed,!modelSeed,support},Purpose::DiagnosticOnly);
        restored=r.restored;hr=r.hr;
        if(!restored){status="restore_failed";return;}
        if(!r.bounds){status=FAILED(hr)?"probe_failed":"unsupported_domain";return;}
        // F7 only. Read both decisions together, never feed them back to the renderer.
        Ref<IDirect3DSurface9> system;
        status="diagnostic_read_failed";
        hr=d->CreateOffscreenPlainSurface(2,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,system.out(),nullptr);
        if(FAILED(hr))return;
        hr=d->GetRenderTargetData(ctx.choices.rt.p,system.p);
        if(FAILED(hr))return;
        D3DLOCKED_RECT data{};
        hr=system.p->LockRect(&data,nullptr,D3DLOCK_READONLY);
        if(FAILED(hr))return;
        const auto* decisions=static_cast<const float*>(data.pBits);
        const bool horizontal=decisions[2]>decisions[0];
        const bool vertical=decisions[6]>decisions[4];
        std::memcpy(box,decisions+(horizontal?0:4),sizeof(box));
        hr=system.p->UnlockRect();
        if(FAILED(hr))return;
        // Only F7 can read a decision. The graph output shares the final
        // bounds with the consumers, not the two earlier directional votes.
        if(!horizontal&&!vertical){
            Ref<IDirect3DSurface9> finalBox;
            hr=d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,finalBox.out(),nullptr);
            if(FAILED(hr))return;
            hr=d->GetRenderTargetData(ctx.bounds.rt.p,finalBox.p);
            if(FAILED(hr))return;
            hr=finalBox.p->LockRect(&data,nullptr,D3DLOCK_READONLY);
            if(FAILED(hr))return;
            std::memcpy(box,data.pBits,sizeof(box));
            hr=finalBox.p->UnlockRect();
            if(FAILED(hr))return;
        }
        read=true;
        scanDirection=horizontal?"horizontal":vertical?"vertical_recovery":box[2]>box[0]?"connected":"rejected";
        const bool closed=box[2]>box[0]&&box[3]>box[1];
        const auto& projected=model.pixel;
        // Diagnostic only: did the chosen opening contain the optional seed?
        agrees=closed&&modelSeed&&projected.x>=box[0]&&projected.x<box[2]&&
            projected.y>=box[1]&&projected.y<box[3];
        withinExtent=closed&&(std::max)(box[2]-box[0],box[3]-box[1])*100<=(std::min)(v.Width,v.Height)*maximum;
        status=!closed?"no_certified_hole":withinExtent?"closed_candidate":"closed_over_limit";
    }
    void json(std::ostream& s)const{
        s<<"{\"hudIndex\":"<<hudIndex<<",\"hudSight\":"<<hudSight<<",\"hudMismatch\":"<<hudMismatch
         <<",\"association\":\""<<evidence()<<"\",\"materialEvidence\":\""<<material<<"\",\"opticConfirmed\":false,\"clearance\":\""<<clearance
         <<"\",\"clearHr\":"<<uint32_t(clearHr)<<",\"status\":\""<<status<<"\",\"source\":\""<<source<<"\",\"ordinal\":"<<ordinal
         <<",\"scanDirection\":\""<<scanDirection<<"\""
         <<",\"gpuOriginSearch\":"<<search<<",\"transparentHint\":"<<transparentHint
         <<",\"primaryClears\":"<<clears<<",\"verifiedWorldClear\":"<<verified
         <<",\"device\":"<<device<<",\"tid\":"<<tid<<",\"domain\":";
        input.bound.json(s);
        s<<",\"owner\":["<<owner[0]<<','<<owner[1]<<','<<owner[2]<<','<<owner[3]<<','<<owner[4]
         <<"],\"restored\":"<<restored<<",\"hr\":"<<uint32_t(hr)<<",\"bounds\":";
        if(read)s<<'['<<box[0]<<','<<box[1]<<','<<box[2]<<','<<box[3]<<']';else s<<"null";
        s<<",\"configuredMaxPercent\":"<<configuredPercent<<",\"withinConfiguredExtent\":";
        if(read&&box[2]>box[0]&&box[3]>box[1])s<<(withinExtent?"true":"false");else s<<"null";
        const auto& a=model.selection.anchor;
        const auto& point=model.pixel;
        s<<",\"model\":{\"status\":\""<<model.status<<"\",\"template\":"<<model.mesh
         <<",\"revision\":"<<model.revision<<",\"lod\":"<<model.lod<<",\"slot\":"<<a.slot
         <<",\"part\":"<<a.part<<",\"role\":"<<unsigned(a.role)<<",\"paired\":"<<a.paired
         <<",\"usedSeed\":"<<modelSeed<<",\"boundsAgree\":"<<agrees<<",\"projection\":";
        if(point.valid)s<<'['<<point.x<<','<<point.y<<','<<point.left<<','<<point.top<<','<<point.right<<','<<point.bottom<<']';
        else s<<"null";
        s<<"},\"colorApplied\":false}";
    }
};
}
