#pragma once
#include "coverage.hpp"
#include "gpu_surface_budget.hpp"
#include <algorithm>
#include "aperture_open_shader.hpp"
#include "aperture_connected_shader.hpp"
#include "aperture_runs_shader.hpp"
#include "aperture_origin_shader.hpp"
#include "aperture_scan_shader.hpp"
#include "aperture_validate_shader.hpp"
#include "aperture_bounds_shader.hpp"

// Independent of the original alpha draw. The caller owns the evidence that
// this is the current 1P depth after a clear to one, and owns the sight seed.
// Rows are never valid without the SAME invocation's bounds (zero = reject).
namespace bf2oe_aperture {
using coverage::Ref;
struct Plane {
    Ref<IDirect3DTexture9> tex;
    Ref<IDirect3DSurface9> rt;
    void reset(){rt.reset();tex.reset();}
    HRESULT init(IDirect3DDevice9* d,UINT w,UINT h,D3DFORMAT format){
        auto hr=d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,tex.out(),nullptr);
        return FAILED(hr)?hr:tex.p->GetSurfaceLevel(0,rt.out());
    }
};
struct Context {
    Plane open,axis,rows,verified,choices,checked,bounds,origins,linked;
    Ref<IDirect3DPixelShader9> ps[7];
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0;
    void release_targets(){
        for(auto* p:{&open,&axis,&rows,&verified,&choices,&checked,&bounds,&origins,&linked})p->reset();
        width=height=0;
    }
    void reset(){
        release_targets();
        for(auto& p:ps)p.reset();
        device=nullptr;
    }
    HRESULT prepare(IDirect3DDevice9* d,UINT w,UINT h){
        if(device==d&&width==w&&height==h&&open.tex.p)return S_OK;
        // Two scan directions share one depth observation and output mask.
        const std::uint64_t scratch=16u*(6ull*h+54u);
        if(!bf2oe_gpu_surface::allows(d,w,h,4,scratch,bf2oe_gpu_surface::ColorTargetBudget))
            return D3DERR_NOTAVAILABLE;
        if(device!=d)reset();else release_targets();
        device=d;
        HRESULT hr=open.init(d,w,h,D3DFMT_A8R8G8B8);
        for(auto* p:{&axis,&rows,&verified,&choices,&checked,&bounds})if(SUCCEEDED(hr))
            hr=p->init(d,p==&checked||p==&bounds?1:2,
                p==&rows||p==&verified||p==&checked?h:1,D3DFMT_A32B32G32R32F);
        if(SUCCEEDED(hr))hr=origins.init(d,7,7,D3DFMT_A32B32G32R32F);
        if(SUCCEEDED(hr))hr=linked.init(d,1,h,D3DFMT_A32B32G32R32F);
        const BYTE* code[]={ApertureopenPS,AperturescanPS,AperturevalidatePS,ApertureboundsPS,ApertureoriginPS,ApertureconnectedPS,AperturerunsPS};
        for(int i=0;i<7&&SUCCEEDED(hr);++i)
            if(!ps[i].p)hr=d->CreatePixelShader(reinterpret_cast<const DWORD*>(code[i]),ps[i].out());
        if(FAILED(hr)){release_targets();return hr;}
        device=d;width=w;height=h;return S_OK;
    }
};
struct Guides {
    float point[4][4]{}; // current x, y, projected short side, signed channel (negative = predicted)
    UINT count=0;
};
struct Input {
    IDirect3DSurface9* color;
    IDirect3DSurface9* depth;
    D3DVIEWPORT9 view;
    UINT x,y,maxPercent;
    bool modelSeed=false; // Position only. No projected size enters validation.
    bool locate=false;
    IDirect3DTexture9* support=nullptr; // Optional geometry, never an output mask.
    const Guides* guides=nullptr;
};
struct Result {
    HRESULT hr=S_FALSE;
    bool restored=true;
    IDirect3DTexture9 *rows=nullptr,*bounds=nullptr;
};
enum class Purpose { Effect, DiagnosticOnly };
inline Result evaluate(IDirect3DDevice9* d,Context& c,const Input& in,Purpose purpose=Purpose::Effect){
    const UINT w=in.view.Width,h=in.view.Height;
    if(!d||!in.color||!in.depth||in.view.X||in.view.Y||in.view.MinZ!=0||in.view.MaxZ!=1||
       !w||!h||in.x>=w||in.y>=h||!in.maxPercent||in.maxPercent>85)return {};
    Ref<IDirect3DSurface9> rt,ds;
    Ref<IDirect3DVertexDeclaration9> decl;
    D3DVIEWPORT9 vp{};RECT sc{};D3DSURFACE_DESC td{},dd{};D3DCAPS9 caps{};
    if(FAILED(d->GetRenderTarget(0,rt.out()))||rt.p!=in.color||
       FAILED(d->GetDepthStencilSurface(ds.out()))||ds.p!=in.depth||
       FAILED(rt.p->GetDesc(&td))||FAILED(ds.p->GetDesc(&dd))||
       td.Width!=w||td.Height!=h||dd.Width!=w||dd.Height!=h||
       td.MultiSampleType||dd.MultiSampleType||
       FAILED(d->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=w||vp.Height!=h||
       vp.MinZ!=0||vp.MaxZ!=1||FAILED(d->GetScissorRect(&sc))||
       FAILED(d->GetVertexDeclaration(decl.out()))||FAILED(d->GetDeviceCaps(&caps))||
       caps.PixelShaderVersion<D3DPS_VERSION(3,0))return {};
    for(UINT i=1;i<caps.NumSimultaneousRTs&&i<4;++i){
        Ref<IDirect3DSurface9> extra;
        if(d->GetRenderTarget(i,extra.out())!=D3DERR_NOTFOUND)return {};
    }
    HRESULT hr=c.prepare(d,w,h);
    if(FAILED(hr))return {hr};
    Ref<IDirect3DStateBlock9> state;
    hr=d->CreateStateBlock(D3DSBT_ALL,state.out());
    if(FAILED(hr))return {hr};
    auto run=[&]()->HRESULT{
#define AP_TRY(expr) do{const HRESULT status=(expr);if(FAILED(status))return status;}while(0)
        AP_TRY(d->SetVertexShader(nullptr));
        AP_TRY(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1));
        AP_TRY(d->SetStreamSourceFreq(0,1));
        for(auto s:{D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,
            D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,
            D3DRS_DITHERENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS})
            AP_TRY(d->SetRenderState(s,0));
        AP_TRY(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
        AP_TRY(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID));
        AP_TRY(d->SetRenderState(D3DRS_COLORWRITEENABLE,15));
        AP_TRY(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu));
        AP_TRY(d->SetRenderState(D3DRS_ZFUNC,D3DCMP_EQUAL));
        AP_TRY(d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE));
        for(UINT i=0;i<4;++i){
            AP_TRY(d->SetTexture(i,nullptr));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_POINT));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_POINT));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP));
            AP_TRY(d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,FALSE));
        }
        // Observations report an oversized component separately. Never pass
        // a diagnostic result to the effect compositor.
        const UINT percent=purpose==Purpose::DiagnosticOnly?100u:in.maxPercent;
        const float diameter=float((std::min)(3456u,(std::min)(w,h)*percent/100));
        const float size[]={float(w),float(h),float(in.x),float(in.y)};
        unsigned boundShader=~0u;
        auto draw=[&](UINT width,UINT height,unsigned shader)->HRESULT{
            // Every pass just bound a different full-sized RT0. D3D9 resets
            // the viewport to that surface. Restore the caller's VP below.
            if(!shader)AP_TRY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0));
            if(shader!=boundShader){
                AP_TRY(d->SetPixelShader(c.ps[shader].p));
                boundShader=shader;
            }
            struct V {float x,y,z,rhw,u,v;};
            const float x=width-.5f,y=height-.5f;
            const V q[]={{-.5f,-.5f,.5f,1,0,0},{x,-.5f,.5f,1,1,0},{-.5f,y,.5f,1,0,1},{x,y,.5f,1,1,1}};
            return d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(V));
        };
        AP_TRY(d->SetRenderTarget(0,c.open.rt.p));
        AP_TRY(draw(w,h,0));
        AP_TRY(d->SetRenderState(D3DRS_ZENABLE,D3DZB_FALSE));
        AP_TRY(d->SetPixelShaderConstantF(0,size,1));
        const bool locate=in.locate||in.modelSeed;
        const UINT guides=locate&&in.support&&in.guides&&!in.modelSeed?(std::min)(4u,in.guides->count):0u;
        float mode[]={0,diameter,in.modelSeed?2.f:locate?1.f:0.f,guides?2.f*guides:in.support?1.f:0.f};
        if(guides)AP_TRY(d->SetPixelShaderConstantF(2,in.guides->point[0],4));
        AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
        AP_TRY(d->SetRenderTarget(0,locate?c.origins.rt.p:c.axis.rt.p));
        AP_TRY(d->SetTexture(0,c.open.tex.p));
        if(locate){
            AP_TRY(d->SetTexture(1,in.support?in.support:c.open.tex.p));
            AP_TRY(draw(7,7,4));
            AP_TRY(d->SetRenderTarget(0,c.axis.rt.p));
            AP_TRY(d->SetTexture(1,c.origins.tex.p));
        }
        AP_TRY(draw(2,1,1));
        mode[0]=1;
        AP_TRY(d->SetRenderTarget(0,c.rows.rt.p));
        AP_TRY(d->SetTexture(1,c.axis.tex.p));
        AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
        AP_TRY(draw(2,h,1));
        AP_TRY(d->SetRenderTarget(0,c.verified.rt.p));
        AP_TRY(d->SetTexture(2,c.rows.tex.p));
        AP_TRY(draw(2,h,2));
        AP_TRY(d->SetRenderTarget(0,c.choices.rt.p));
        AP_TRY(d->SetTexture(0,c.verified.tex.p));
        AP_TRY(draw(2,1,3));
        if(locate||in.support){
            // No CPU query: the GPU skips the graph when either fast lane won.
            AP_TRY(d->SetRenderTarget(0,c.linked.rt.p));
            AP_TRY(d->SetTexture(0,c.open.tex.p));
            AP_TRY(d->SetTexture(1,c.choices.tex.p));
            AP_TRY(d->SetTexture(2,c.verified.tex.p));
            AP_TRY(draw(1,h,6));
            AP_TRY(d->SetRenderTarget(0,c.checked.rt.p));
            AP_TRY(d->SetTexture(3,c.linked.tex.p));
            mode[0]=5;
            AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
            AP_TRY(draw(1,h,5));
            AP_TRY(d->SetRenderTarget(0,c.bounds.rt.p));
            AP_TRY(d->SetTexture(3,c.checked.tex.p));
            if(!in.modelSeed&&in.support)AP_TRY(d->SetTexture(0,in.support));
            mode[0]=6;
            AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
            return draw(1,1,5);
        }
        AP_TRY(d->SetRenderTarget(0,c.checked.rt.p));
        AP_TRY(d->SetTexture(1,c.choices.tex.p));
        mode[0]=3;
        AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
        AP_TRY(draw(1,h,3));
        AP_TRY(d->SetRenderTarget(0,c.bounds.rt.p));
        mode[0]=2;
        AP_TRY(d->SetPixelShaderConstantF(1,mode,1));
        return draw(1,1,3);
#undef AP_TRY
    };
    hr=run();
    HRESULT restore=S_OK;
    auto keep=[&](HRESULT result){if(FAILED(result)&&SUCCEEDED(restore))restore=result;};
    keep(d->SetRenderTarget(0,rt.p));
    keep(state.p->Apply());
    if(!decl.p)keep(d->SetVertexDeclaration(nullptr));
    keep(d->SetViewport(&vp));
    keep(d->SetScissorRect(&sc));
    // State blocks keep references to the game's objects; never carry these over Reset.
    state.reset();
    if(FAILED(restore))return {restore,false};
    if(FAILED(hr))return {hr};
    return {S_OK,true,c.checked.tex.p,c.bounds.tex.p};
}
}
