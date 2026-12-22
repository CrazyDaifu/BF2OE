#pragma once
#include "coverage.hpp"
#include "gpu_surface_budget.hpp"
#include "fov_probe.hpp"
#include <array>

// One native world-color snapshot, qualified by the current ADS/target/epoch.
namespace bf2oe_mcx_scene {
using Owner=std::array<uint32_t,4>;
inline Owner owner(const bf2oe_fov_probe::Sample& p){return {p.player,p.actor,p.weapon,p.zoom};}
struct Context {
    coverage::Ref<IDirect3DSurface9> target,depth,surface;
    coverage::Ref<IDirect3DTexture9> texture;
    D3DSURFACE_DESC storage{};
    D3DVIEWPORT9 viewport{};
    Owner current{};
    uint64_t frame=0;
    bool checked=false,wanted=false,retryAtWeapon=false,done=false,valid=false,allowEarlyScan=false;
    bool capturedAtBoundary=false;

    void begin_frame(bool sawBoundary=false){
        // On renderers with the verified world clear, avoid querying geometry
        // throughout the world pass. If a combined frame lacked that clear,
        // enable the independent first-person fallback on its successor.
        allowEarlyScan=!sawBoundary&&wanted;
        target.reset();depth.reset();current={};checked=wanted=retryAtWeapon=done=valid=capturedAtBoundary=false;
    }
    void reset(){begin_frame();allowEarlyScan=false;surface.reset();texture.reset();storage={};}
    void invalidate_bound(IDirect3DDevice9* d){
        if(!valid)return;
        coverage::Ref<IDirect3DSurface9> rt;
        if(FAILED(d->GetRenderTarget(0,rt.out()))||rt.p==target.p)valid=false;
    }
    bool capture(IDirect3DDevice9* d,uint64_t epoch){
        D3DSURFACE_DESC desc{};
        if(FAILED(d->GetRenderTarget(0,target.out()))||!target.p||
           FAILED(d->GetDepthStencilSurface(depth.out()))||!depth.p||
           FAILED(d->GetViewport(&viewport))||!viewport.Width||!viewport.Height||
           FAILED(target.p->GetDesc(&desc))||!desc.Width||!desc.Height||
           (desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8)||
           uint64_t(viewport.X)+viewport.Width>desc.Width||uint64_t(viewport.Y)+viewport.Height>desc.Height)return false;
        if(!surface.p||desc.Format!=storage.Format||desc.Width!=storage.Width||desc.Height!=storage.Height){
            if(!bf2oe_gpu_surface::allows(d,desc.Width,desc.Height,4,0,bf2oe_gpu_surface::ColorTargetBudget))
                return false;
            surface.reset();texture.reset();
            if(FAILED(d->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,desc.Format,D3DPOOL_DEFAULT,texture.out(),nullptr))||
               FAILED(texture.p->GetSurfaceLevel(0,surface.out())))return false;
            storage=desc;
        }
        if(FAILED(d->StretchRect(target.p,nullptr,surface.p,nullptr,D3DTEXF_NONE)))return false;
        frame=epoch;valid=true;return true;
    }
    IDirect3DTexture9* get(uint64_t epoch,const Owner& who,IDirect3DSurface9* rt,IDirect3DSurface9* ds,const D3DVIEWPORT9& vp) const {
        // A near-plane depth-range change does not move any color pixel.
        return valid&&frame==epoch&&current==who&&target.p==rt&&depth.p==ds&&
            viewport.X==vp.X&&viewport.Y==vp.Y&&viewport.Width==vp.Width&&viewport.Height==vp.Height?texture.p:nullptr;
    }
};
}
