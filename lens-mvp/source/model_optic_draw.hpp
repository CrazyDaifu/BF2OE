#pragma once
#include "model_optic_cache.hpp"
#include "fov_probe.hpp"
#include "gpu_aperture.hpp"
#include "scene_receipt.hpp"
#include "masked_zoom.hpp"
#include "live_mask_capture.hpp"
#include "live_mask_bounds.hpp"

namespace bf2oe_model {
// Private, current-only result. Submission does not imply that the final
// bounds shader accepted the aperture, and must never arm the camera.
struct DrawResult {bool submitted=false,restored=true;HRESULT hr=S_FALSE;};
// Borrowed GPU resources, consumed before the next draw. Geometry does not
// choose effects or modify the camera. A submitted mask can still be empty.
struct Aperture {
    bool ready=false,restored=true;
    HRESULT hr=S_FALSE;
    IDirect3DTexture9* pixels=nullptr;
    IDirect3DTexture9* bounds=nullptr;
    bool rows=false,competition=false;
    // A reconstructed rim and a native sheet share the same texture format.
    // Only a directly identified surface can request camera compensation.
    bool cameraSurface=false;
    unsigned channels=0,slots[4]{};
};
struct Pass {
    bf2oe_aperture::Context geometry;
    // The support texture is separate from the glass raster: later candidates
    // may overwrite liveCapture before the actual HUD draw.
    live_mask_capture::Context hint;
    struct Binding {
        unsigned player=0,actor=0,weapon=0,zoom=0,level=0,sight=0;
        bool matches(const bf2oe_fov_probe::Sample& p,unsigned branch)const{
            return sight&&sight==branch&&p.ads&&player==p.player&&actor==p.actor&&
                   weapon==p.weapon&&zoom==p.zoom&&level==p.level;
        }
    } binding;
    Displayed displayed{};
    struct Pending {
        Binding owner{};
        Displayed model{};
        UINT x=0,y=0;
        uint64_t ordinal=0;
    };
    struct FrameCandidate:Pending { Aperture cap{}; } pending;
    struct PlaneHint:Pending {
        U slot=0;
        float span=0;
        bool predicted=false,filled=false,rectangle=false;
        U required=0;
        float confidence=0;
    } flatHint;
    live_mask_bounds::PaneSet panes{};
    bf2oe_aperture::Guides guides;
    coverage::DrawArgs hints[4]{};
    unsigned hintCount=0;
    bool hintTried=false;
    bool accepts(const coverage::DrawArgs& d)const{
        if(hintTried||hintCount==4)return false;
        for(unsigned i=0;i<hintCount;++i){
            const auto& a=hints[i];
            if(a.base==d.base&&a.minimum==d.minimum&&a.vertices==d.vertices&&
               a.first==d.first&&a.primitives==d.primitives)return false;
        }
        return true;
    }
    IDirect3DTexture9* support(const bf2oe_fov_probe::Sample& p,unsigned branch)const{
        return ready()&&binding.matches(p,branch)?hint.texture.p:nullptr;
    }
    void invalidate_hint(){panes={};guides={};flatHint={};binding={};displayed={};hintTried=false;hintCount=0;}
    coverage::Ref<IDirect3DIndexBuffer9> eye;
    uint16_t indices[4*3*eyeLimit]{};
    live_mask_bounds::Context competing;
    struct Identity {
        Binding owner{};
        uintptr_t instance=0,mesh=0;
        UINT revision=0,lod=0,slot=0;
        uint64_t frame=0;
    } history;
    // Identity survives one missing projection, never an old pixel or
    // camera authorization. Only a fresh projection renews this record.
    struct AxisHistory {
        Identity key{};
        bf2oe_scene::Domain domain{};
        UINT x=0,y=0;
        bool matches(const Observation& p,const bf2oe_fov_probe::Sample& owner,
                     unsigned sight,uint64_t frame,const bf2oe_scene::Domain& live)const{
            return key.frame+1==frame&&key.owner.matches(owner,sight)&&key.instance==p.instance&&
                key.mesh==p.mesh&&key.revision==p.revision&&key.lod==p.lod&&
                key.slot==p.selection.anchor.slot&&domain.matches(live);
        }
    } axisHistory;
    struct PlaneTrack:AxisHistory {float span=0,dx=0,dy=0;} planes[4];
    const PlaneTrack* recent(const Observation& p,const bf2oe_fov_probe::Sample& owner,
                              U sight,uint64_t frame)const{
        if(std::strcmp(p.status,"queued_projection_mismatch")!=0)return nullptr;
        for(const auto& h:planes)if(h.matches(p,owner,sight,frame,clear.bound))return &h;
        return nullptr;
    }
    void offer_plane(const Observation& p,const bf2oe_fov_probe::Sample& owner,U branch,
                     uint64_t ordinal,const PlaneTrack* previous){
        flatHint={};
        const auto& v=clear.bound.vp;
        float x=previous?previous->x+previous->dx:p.pixel.x;
        float y=previous?previous->y+previous->dy:p.pixel.y;
        float span=previous?previous->span:(std::min)(p.pixel.right-p.pixel.left,p.pixel.bottom-p.pixel.top);
        if(!(x>=1&&x<v.Width-1&&y>=1&&y<v.Height-1&&span>=4))return;
        flatHint.owner={owner.player,owner.actor,owner.weapon,owner.zoom,owner.level,branch};
        flatHint.model={p.instance,p.mesh,p.lod,p.revision};
        const auto& a=p.selection.anchor;
        flatHint.confidence=previous?0:p.axis_score();
        if(previous||flatHint.confidence>=axisThreshold){
            // A predicted point can schedule a current depth search only.
            flatHint.rectangle=!previous&&a.rectangular&&p.selection.flat==1;
            flatHint.filled=!previous&&(flatHint.rectangle||(a.filled&&p.selection.guideCount>1));
            if(p.selection.guideCount>1)flatHint.required=p.selection.guideCount;
            else if(p.selection.flat==1&&(a.rectangular||(a.quality>0&&a.faces>2)))flatHint.required=1;
        }
        flatHint.ordinal=ordinal;flatHint.slot=p.selection.anchor.slot;
        flatHint.x=UINT(x);flatHint.y=UINT(y);flatHint.span=span;flatHint.predicted=previous!=nullptr;
    }
    // Only a successful current coverage draw may publish a guide or
    // renew identity. Its channel number can change with draw order.
    void publish_plane(const Displayed& live,const bf2oe_fov_probe::Sample& p,
                       U branch,uint64_t ordinal,uint64_t frame){
        const auto& g=flatHint;
        if(!hintCount||guides.count>=4||!g.owner.matches(p,branch)||g.ordinal!=ordinal||
           g.model.instance!=live.instance||g.model.mesh!=live.mesh||
           g.model.lod!=live.lod||g.model.revision!=live.revision)return;
        if(g.filled){
            panes.eligible|=1u<<(hintCount-1);
            panes.preferOpening|=g.rectangle;
            panes.ranks[hintCount-1]=float(g.slot);
            panes.confidence[hintCount-1]=g.confidence;
        }
        auto& pt=guides.point[guides.count++];
        pt[0]=float(g.x);pt[1]=float(g.y);pt[2]=g.span;
        pt[3]=g.predicted?-float(hintCount):float(hintCount);
        if(g.predicted)return;
        auto* dst=&planes[0];
        for(auto& h:planes){
            if(h.key.slot==g.slot&&h.key.mesh==live.mesh){dst=&h;break;}
            if(h.key.frame<dst->key.frame)dst=&h;
        }
        float dx=0,dy=0;
        if(dst->key.frame+1==frame&&dst->key.owner.matches(p,branch)&&dst->domain.matches(clear.bound)&&
           dst->key.instance==live.instance&&dst->key.mesh==live.mesh&&dst->key.slot==g.slot&&
           dst->key.revision==live.revision&&dst->key.lod==live.lod){
            const float cap=g.span*.25f;
            dx=(std::max)(-cap,(std::min)(cap,float(g.x)-dst->x));
            dy=(std::max)(-cap,(std::min)(cap,float(g.y)-dst->y));
        }
        dst->key={g.owner,live.instance,live.mesh,live.revision,live.lod,g.slot,frame};
        dst->domain=clear.bound;dst->x=g.x;dst->y=g.y;dst->span=g.span;dst->dx=dx;dst->dy=dy;
    }
    void remember_axis(const Observation& p,const bf2oe_fov_probe::Sample& owner,
                       unsigned sight,uint64_t frame){
        if(!p.seed()||!sight||!ready())return;
        axisHistory={{{owner.player,owner.actor,owner.weapon,owner.zoom,owner.level,sight},
            p.instance,p.mesh,p.revision,p.lod,p.selection.anchor.slot,frame},
            clear.bound,UINT(p.pixel.x),UINT(p.pixel.y)};
    }
    void forget(){history={};axisHistory={};for(auto& h:planes)h={};}
    HRESULT prepare_eye(IDirect3DDevice9* d){
        return eye.p?S_OK:d->CreateIndexBuffer(sizeof indices,D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,
            D3DFMT_INDEX16,D3DPOOL_DEFAULT,eye.out(),nullptr);
    }
    UINT faces=0;
    bf2oe_scene::Snapshot clear{};
    IDirect3DDevice9* device=nullptr;
    DWORD thread=0;
    bool attempted=false;
    void retire(){pending={};invalidate_hint();clear={};device=nullptr;thread=0;attempted=false;}
    bool preparePending=true,componentsPending=true;
    void warm_components(IDirect3DDevice9* d,IDirect3DSurface9* back){
        D3DSURFACE_DESC desc{};
        if(!back||FAILED(back->GetDesc(&desc))||desc.MultiSampleType!=D3DMULTISAMPLE_NONE)return;
        componentsPending=false;
        live_mask_bounds::prepare(d,competing,desc.Width,desc.Height,true);
    }
    void reset(){retire();forget();competing.reset_all();hint.reset_all();eye.reset();faces=0;geometry.reset();preparePending=componentsPending=true;}
    void suspend(){retire();forget();competing.reset_default();hint.reset_default();eye.reset();faces=0;geometry.release_targets();preparePending=componentsPending=true;}
    // Warm ordinary resources independently of the first shared material.
    // No attachment changes or synthetic draw. A failure keeps lazy creation.
    HRESULT prepare(IDirect3DDevice9* d,IDirect3DSurface9* back,masked_zoom::Context& zoom,
                    live_mask_capture::Context* raster=nullptr,live_mask_bounds::Context* bounds=nullptr){
        D3DSURFACE_DESC desc{};
        if(!d||!back||FAILED(back->GetDesc(&desc))||!desc.Width||!desc.Height||
           desc.MultiSampleType!=D3DMULTISAMPLE_NONE||
           (desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8))return S_FALSE;
        preparePending=false;
        auto hr=geometry.prepare(d,desc.Width,desc.Height);
        if(FAILED(hr))return hr;
        auto& gpu=zoom.gpu;
        if(!gpu.raw.seedPixel.p){
            hr=d->CreatePixelShader(reinterpret_cast<const DWORD*>(GPUMaskZoomSeedPSRaw),gpu.raw.seedPixel.out());
            if(FAILED(hr))return hr;
        }
        if(!gpu.raw.livePixel.p){
            hr=d->CreatePixelShader(reinterpret_cast<const DWORD*>(GPUMaskZoomLivePSRaw),gpu.raw.livePixel.out());
            if(FAILED(hr))return hr;
        }
        // Do not invalidate another mask format or an outstanding replay.
        if(!gpu.scene.p&&!gpu.replayReady){
            D3DSURFACE_DESC rows{};
            rows.Width=1;rows.Height=desc.Height;rows.Format=D3DFMT_A32B32G32R32F;
            auto check=[&](HRESULT result,const char*){hr=result;return SUCCEEDED(hr);};
            if(!gpu.prepare_surfaces(d,desc,rows,1,check))return hr;
            if(raster&&bounds){
                auto glass=rows;glass.Width=desc.Width;glass.Format=D3DFMT_A8R8G8B8;
                if(!gpu.prepare_surfaces(d,desc,glass,1,check))return hr;
            }
        }
        if(raster&&bounds){
            prepare_eye(d); // Optional, retry on the first indexed pane.
            hr=live_mask_capture::prepare(d,*raster,desc);
            if(FAILED(hr))return hr;
            if(!raster->pixel.p){
                hr=d->CreatePixelShader(reinterpret_cast<const DWORD*>(CoverageIDPS),raster->pixel.out());
                if(FAILED(hr))return hr;
            }
            hr=live_mask_bounds::prepare(d,*bounds,desc.Width,desc.Height).hr;
            if(FAILED(hr))return hr;
            if(!hint.pixel.p){raster->pixel.p->AddRef();hint.pixel.p=raster->pixel.p;}
            return live_mask_capture::prepare(d,hint,desc);
        }
        return S_OK;
    }
    void boundary(IDirect3DDevice9* d,HRESULT hr,bool world=false){
        pending={};invalidate_hint();clear={};thread=0;
        if(hr!=S_OK||attempted)return;
        const auto x=bf2oe_scene::Snapshot::read(d);
        if(!x.bound.full()||!x.back||(!world&&x.bound.color!=x.back))return;
        clear=x;device=d;thread=GetCurrentThreadId();
    }
    bool invalidate_on_clear(IDirect3DDevice9* current,DWORD flags){
        if(!thread||!(flags&(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER)))return false;
        const auto affects=[&](bool color){
            if(!current)return true;
            coverage::Ref<IDirect3DSurface9> bound;
            const HRESULT hr=color?current->GetRenderTarget(0,bound.out()):
                current->GetDepthStencilSurface(bound.out());
            return hr!=S_OK||!bound.p||uintptr_t(bound.p)==(color?clear.bound.color:clear.bound.depth);
        };
        if(((flags&D3DCLEAR_TARGET)&&affects(true))||((flags&D3DCLEAR_ZBUFFER)&&affects(false))){
            boundary(current,S_FALSE);
            return true;
        }
        return false;
    }
    bool owns(const bf2oe_scene::Snapshot& x)const{
        return x.bound.full()&&x.back&&(x.bound.color==x.back||
            (ready()&&x.back==clear.back&&clear.bound.matches(x.bound)));
    }
    bool ready()const{return !attempted&&thread&&thread==GetCurrentThreadId();}
    DrawResult witness(IDirect3DDevice9* d,const coverage::DrawArgs& draw,
                       const bf2oe_fov_probe::Sample& p,unsigned branch){
        if(!ready()||device!=d||!accepts(draw)||(hintCount&&!binding.matches(p,branch))||!branch||!p.ads||!p.player||!p.actor||
           !p.weapon||!p.zoom||!p.level)return {};
        const auto& b=clear.bound;
        const auto current=bf2oe_scene::Snapshot::read(d);
        if(!current.bound.matches(b)||current.back!=clear.back)return {};
        DWORD blend=0,dest=0,write=0,color=0;
        if(d->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend)!=S_OK||!blend||
           d->GetRenderState(D3DRS_DESTBLEND,&dest)!=S_OK||dest!=D3DBLEND_INVSRCALPHA||
           d->GetRenderState(D3DRS_ZWRITEENABLE,&write)!=S_OK||write||
           d->GetRenderState(D3DRS_COLORWRITEENABLE,&color)!=S_OK||!(color&7))return {};
        hintTried=true;
        live_mask_capture::ModelDraw model{};
        model.hintChannel=1u<<hintCount;
        auto r=live_mask_capture::capture(d,hint,draw,false,
            reinterpret_cast<IDirect3DSurface9*>(b.color),reinterpret_cast<IDirect3DSurface9*>(b.depth),
            1,live_mask_capture::FailPoint::none,&model);
        if(!r.captured||!r.restored||r.hr!=S_OK)return {false,r.restored,r.hr};
        hints[hintCount++]=draw;hintTried=false;
        binding={p.player,p.actor,p.weapon,p.zoom,p.level,branch};
        return {true,true,r.hr};
    }
    // Rasterize the proved surface through the game's current VS and streams.
    // No seed, packed declaration, camera getter, or background depth hole is
    // required for a material with a complete instance and range witness.
    Aperture surface(IDirect3DDevice9* d,const Observation& proof,const coverage::DrawArgs& draw,
                       const bf2oe_scene::Domain& domain,live_mask_capture::Context& raster,
                       live_mask_bounds::Context& reduction,UINT percent,bool opticalMaterial,const bf2oe_fov_probe::Sample& owner,
                       unsigned sight,uint64_t frame,bool marked=false){
        pending.cap={}; // Any new surface capture may overwrite the borrowed targets.
        const bool lip=proof.selection.anchor.role==Role::Tube&&proof.selection.eyeFaces&&proof.seed();
        if(!d||attempted||!domain.full()||(!marked&&!lip&&!proof.glass(opticalMaterial))||!percent||percent>85)return {};
        const auto& v=domain.vp;
        const auto& shape=proof.selection;
        auto args=draw;
        live_mask_capture::ModelDraw source{};
        source.isolatedSheet=shape.anchor.filled;
        if(lip||shape.anchor.role==Role::Dual){
            source.lanes=shape.sharedSegment?shape.lanes:0;
            if(source.lanes>4||(shape.sharedSegment&&source.lanes<2))return {};
            const UINT count=source.lanes?source.lanes:1;
            UINT total=0;bool changed=false;
            for(UINT i=0;i<count;++i){
                UINT n=shape.laneFaces(i);
                if(!n||n>eyeLimit)return {};
                source.counts[i]=n;
                changed|=std::memcmp(indices+3*total,shape.laneIndices(i),6*n)!=0;
                total+=n;
            }
            const UINT bytes=6*total;
            if(!eye.p||faces!=total||changed){
                faces=0;
                HRESULT hr=prepare_eye(d);
                if(FAILED(hr))return {false,true,hr};
                void* data=nullptr;
                hr=eye.p->Lock(0,bytes,&data,D3DLOCK_DISCARD);
                if(FAILED(hr))return {false,true,hr};
                UINT offset=0;
                for(UINT i=0;i<count;++i){
                    std::memcpy(indices+offset,shape.laneIndices(i),6*source.counts[i]);
                    offset+=3*source.counts[i];
                }
                std::memcpy(data,indices,bytes);
                hr=eye.p->Unlock();
                if(FAILED(hr)){eye.reset();return {false,true,hr};}
                faces=total;
            }
            args.first=0;args.primitives=shape.eyeFaces;source.eye=eye.p;source.isolatedSheet=true;
        }
        auto* color=reinterpret_cast<IDirect3DSurface9*>(domain.color);
        auto* depth=reinterpret_cast<IDirect3DSurface9*>(domain.depth);
        const auto captured=live_mask_capture::capture(d,raster,args,false,color,depth,1,
            live_mask_capture::FailPoint::none,&source,source.lanes?nullptr:&reduction);
        if(!captured.captured||!captured.restored||FAILED(captured.hr))
            return {false,captured.restored,captured.hr};
        if(source.lanes){
            D3DSURFACE_DESC desc{};desc.Width=raster.width;desc.Height=raster.height;
            const auto hr=live_mask_capture::prepare(d,hint,desc);
            if(FAILED(hr))return {false,true,hr};
            invalidate_hint();
            const auto& h=history;
            bool prior=h.frame+1==frame&&h.owner.player==owner.player&&h.owner.actor==owner.actor&&
                h.owner.weapon==owner.weapon&&h.owner.zoom==owner.zoom&&h.owner.level==owner.level&&
                h.owner.sight==sight&&h.instance==proof.instance&&
                h.mesh==proof.mesh&&h.revision==proof.revision&&h.lod==proof.lod&&h.slot==shape.anchor.slot&&
                competing.device==d&&competing.width==raster.width&&competing.height==raster.height;
            auto winner=live_mask_bounds::evaluate(d,competing,raster.texture.p,raster.width,raster.height,
                source.lanes,percent,prior,hint.target.p);
            if(!winner.eligible||!winner.restored){forget();return {false,winner.restored,winner.hr};}
            history={{owner.player,owner.actor,owner.weapon,owner.zoom,owner.level,sight},
                proof.instance,proof.mesh,proof.revision,proof.lod,shape.anchor.slot,frame};
            attempted=true;
            Aperture mask{true,true,S_OK,hint.texture.p,winner.texture,false,true};
            mask.channels=(1u<<source.lanes)-1;
            for(UINT i=0;i<source.lanes;++i)mask.slots[i]=shape.anchor.slot;
            return mask;
        }
        attempted=true;
        return {true,true,S_OK,raster.texture.p,reduction.levels.back()->texture.p,false,false,!lip};
    }
    // Resolve only verified independent planes. The same-interval depth
    // pass is already required for ambiguous reticle overlays. Its closed
    // runs can replace an empty selection, never a rejected oversized one.
    Aperture resolve_planes(IDirect3DDevice9* d,Aperture depth,live_mask_capture::Context& raster,UINT percent){
        if(!depth.ready||!depth.restored||!depth.rows||!panes.eligible||!hintCount||hintCount>4)return depth;
        const auto& vp=clear.bound.vp;
        D3DSURFACE_DESC desc{};desc.Width=vp.Width;desc.Height=vp.Height;
        if(FAILED(live_mask_capture::prepare(d,raster,desc)))return depth;
        auto choices=panes;
        choices.rows=depth.pixels;choices.box=depth.bounds;
        auto result=live_mask_bounds::evaluate(d,competing,hint.texture.p,vp.Width,vp.Height,
            hintCount,percent,false,raster.target.p,false,&choices);
        if(!result.restored)return {false,false,result.hr};
        if(!result.eligible)return depth;
        history={}; // This competition uses material slots, not shared-draw lane IDs.
        Aperture mask{true,true,S_OK,raster.texture.p,result.texture,false,true};
        mask.channels=panes.eligible;
        for(UINT i=0;i<4;++i)mask.slots[i]=unsigned(panes.ranks[i]);
        return mask;
    }
    Aperture draw(IDirect3DDevice9* d,const Observation& proof,UINT percent){
        const auto& v=clear.bound.vp;
        if(!ready()||d!=device||!proof.seed()||proof.width!=v.Width||proof.height!=v.Height||
           !percent||percent>85)return {};
        const auto& p=proof.pixel;
        bf2oe_aperture::Input in{reinterpret_cast<IDirect3DSurface9*>(clear.bound.color),
            reinterpret_cast<IDirect3DSurface9*>(clear.bound.depth),v,UINT(p.x),UINT(p.y),percent,true};
        return opening(d,in);
    }
    Aperture opening(IDirect3DDevice9* d,const bf2oe_aperture::Input& in){
        if(!ready()||d!=device)return {};
        const auto mask=bf2oe_aperture::evaluate(d,geometry,in);
        if(!mask.restored||!mask.bounds||!mask.rows)return {false,mask.restored,mask.hr};
        // Both directions have been evaluated. A setup failure above must
        // leave this interval available for a later verified draw.
        attempted=true;
        return {true,true,S_OK,mask.rows,mask.bounds,true};
    }
};
}
