#pragma once
#include <array>
#include "coverage.hpp"
#include "masked_zoom.hpp"
#include "ads_reticle_clip_shader.hpp"

namespace bf2oe_reticle_clip {
using coverage::Ref;
using Bounds=bf2oe_region::Bounds;
using Key=std::array<uint32_t,37>;

struct Copy {
    Ref<IDirect3DTexture9> texture;
    Ref<IDirect3DSurface9> surface;
    D3DSURFACE_DESC desc{};
    void clear(){surface.reset();texture.reset();desc={};}
    bool size(IDirect3DDevice9* d,UINT w,UINT h,D3DFORMAT format){
        if(surface.p&&desc.Width==w&&desc.Height==h&&desc.Format==format)return true;
        clear();
        if(FAILED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,texture.out(),nullptr))||
           FAILED(texture.p->GetSurfaceLevel(0,surface.out()))||FAILED(surface.p->GetDesc(&desc))){clear();return false;}
        return true;
    }
    bool snapshot(IDirect3DDevice9* d,IDirect3DTexture9* src){
        Ref<IDirect3DSurface9> s;D3DSURFACE_DESC info{};
        return src&&SUCCEEDED(src->GetSurfaceLevel(0,s.out()))&&SUCCEEDED(s.p->GetDesc(&info))&&
            size(d,info.Width,info.Height,info.Format)&&SUCCEEDED(d->StretchRect(s.p,nullptr,surface.p,nullptr,D3DTEXF_NONE));
    }
};

struct Context {
    Copy aperture,bounds,color;
    masked_zoom::MaskCache cpu;
    Ref<IDirect3DSurface9> multisample;
    Ref<IDirect3DPixelShader9> shader;
    Ref<IDirect3DStateBlock9> state;
    D3DSURFACE_DESC multiDesc{};
    Key key{};
    Bounds known{},viewport{};
    UINT w=0,h=0,limit=0,level=0,sight=0;
    uint64_t frame=0;
    bool valid=false,rows=false,gpuBounds=false,cpuAlpha=false,alone=false,markerRequired=false;
    void invalidate(){valid=false;alone=false;markerRequired=false;level=sight=0;key={};}
    void reset(){
        invalidate();aperture.clear();bounds.clear();color.clear();cpu.reset_all();
        multisample.reset();shader.reset();state.reset();multiDesc={};
    }
    bool publish(IDirect3DDevice9* d,const Key& k,uint64_t epoch,UINT width,UINT height,const D3DVIEWPORT9& vp,
                 unsigned percent,Bounds box,IDirect3DTexture9* pixels,IDirect3DTexture9* live,
                 bool rowRuns,const std::vector<uint8_t>& binary){
        invalidate();
        if(!width||!height)return false;
        if(pixels){
            if(!aperture.snapshot(d,pixels)||(live&&!bounds.snapshot(d,live)))return false;
        }else if(!masked_zoom::cache_cpu(d,cpu,{width,height,binary.data(),binary.size()},1).eligible)return false;
        key=k;frame=epoch;w=width;h=height;rows=rowRuns;gpuBounds=live!=nullptr;cpuAlpha=pixels==nullptr;
        known=box;viewport={vp.X,vp.Y,vp.X+vp.Width,vp.Y+vp.Height};
        limit=(std::min)(vp.Width,vp.Height)*bf2oe_component_extent::sanitize(percent)/100;
        valid=true;return true;
    }

    // Draw the original HUD primitive once, with its own textures, blend and
    // alpha test, into a copy of its destination. Transfer only aperture pixels.
    template<class Draw>
    HRESULT draw(IDirect3DDevice9* d,Draw nativeDraw,bool* maskSubmitted=nullptr){
        if(maskSubmitted)*maskSubmitted=false;
        Ref<IDirect3DSurface9> original;
        D3DSURFACE_DESC desc{};D3DVIEWPORT9 vp{};RECT scissor{};
        if(!valid||!d||FAILED(d->GetRenderTarget(0,original.out()))||!original.p||
           FAILED(original.p->GetDesc(&desc))||FAILED(d->GetViewport(&vp))||FAILED(d->GetScissorRect(&scissor)))return nativeDraw();
        if(!shader.p&&FAILED(d->CreatePixelShader(reinterpret_cast<const DWORD*>(AdsReticleClipPS),shader.out())))return nativeDraw();
        if(!state.p&&FAILED(d->CreateStateBlock(D3DSBT_ALL,state.out())))return nativeDraw();
        if(!color.size(d,desc.Width,desc.Height,desc.Format))return nativeDraw();
        IDirect3DSurface9* scratch=color.surface.p;
        if(desc.MultiSampleType!=D3DMULTISAMPLE_NONE){
            if(!multisample.p||multiDesc.Width!=desc.Width||multiDesc.Height!=desc.Height||multiDesc.Format!=desc.Format||
               multiDesc.MultiSampleType!=desc.MultiSampleType||multiDesc.MultiSampleQuality!=desc.MultiSampleQuality){
                if(FAILED(d->CreateRenderTarget(desc.Width,desc.Height,desc.Format,desc.MultiSampleType,
                     desc.MultiSampleQuality,FALSE,multisample.out(),nullptr)))return nativeDraw();
                multiDesc=desc;
            }
            scratch=multisample.p;
        }
        RECT area{0,0,LONG(desc.Width),LONG(desc.Height)};
        if(!gpuBounds){
            if(known.x1<=known.x0||known.y1<=known.y0||known.x1>w||known.y1>h||
               known.x1-known.x0>limit||known.y1-known.y0>limit)return nativeDraw();
            const auto bw=known.x1-known.x0,bh=known.y1-known.y0;
            if(rows&&((std::min)(bw,bh)<2||(std::max)(bw,bh)<4||
               known.x0<=viewport.x0||known.y0<=viewport.y0||known.x1>=viewport.x1||known.y1>=viewport.y1))
                return nativeDraw();
            area.left=LONG(std::floor(double(known.x0)*desc.Width/w));
            area.top=LONG(std::floor(double(known.y0)*desc.Height/h));
            area.right=LONG(std::ceil(double(known.x1)*desc.Width/w));
            area.bottom=LONG(std::ceil(double(known.y1)*desc.Height/h));
            if(area.left<0||area.top<0||area.right>LONG(desc.Width)||area.bottom>LONG(desc.Height)||
               area.left>=area.right||area.top>=area.bottom)return nativeDraw();
        }
        // With a known aperture, only its pixels are needed to initialize the
        // blend destination. Multisampled copies keep the device's full surface.
        const RECT* crop=!gpuBounds&&desc.MultiSampleType==D3DMULTISAMPLE_NONE?&area:nullptr;
        if(FAILED(d->StretchRect(original.p,crop,scratch,crop,D3DTEXF_NONE))||
           FAILED(d->SetRenderTarget(0,scratch)))return nativeDraw();
        HRESULT hr=d->SetViewport(&vp);
        if(SUCCEEDED(hr))hr=d->SetScissorRect(&scissor);
        const bool submitted=SUCCEEDED(hr);
        if(submitted)hr=nativeDraw();
        const HRESULT putTarget=d->SetRenderTarget(0,original.p);
        if(FAILED(putTarget))return putTarget;
        const HRESULT putViewport=d->SetViewport(&vp);
        if(FAILED(putViewport))return putViewport;
        const HRESULT putScissor=d->SetScissorRect(&scissor);
        if(FAILED(putScissor))return putScissor;
        if(!submitted)return nativeDraw();
        if(FAILED(hr))return hr;
        if(scratch!=color.surface.p&&FAILED(d->StretchRect(scratch,nullptr,color.surface.p,nullptr,D3DTEXF_NONE)))return nativeDraw();

        // Capture AFTER the native draw: UP entry points invalidate stream 0.
        if(FAILED(state.p->Capture()))return nativeDraw();
        auto set=[&](HRESULT result){if(FAILED(result)&&SUCCEEDED(hr))hr=result;};
        const D3DVIEWPORT9 full{0,0,desc.Width,desc.Height,0,1};
        const float c[16]{float(w),float(h),float(desc.Width),float(desc.Height),
            float(known.x0),float(known.y0),float(known.x1),float(known.y1),
            float(rows),float(gpuBounds),float(cpuAlpha),float(limit),
            float(viewport.x0),float(viewport.y0),float(viewport.x1),float(viewport.y1)};
        set(d->SetViewport(&full));set(d->SetVertexShader(nullptr));set(d->SetFVF(D3DFVF_XYZRHW));
        set(d->SetStreamSourceFreq(0,1));set(d->SetPixelShader(shader.p));set(d->SetPixelShaderConstantF(0,c,4));
        for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,
                    D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE,D3DRS_CLIPPLANEENABLE})
            set(d->SetRenderState(s,FALSE));
        set(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));set(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID));
        set(d->SetRenderState(D3DRS_COLORWRITEENABLE,15));
        for(auto other:{D3DRS_COLORWRITEENABLE1,D3DRS_COLORWRITEENABLE2,D3DRS_COLORWRITEENABLE3})
            set(d->SetRenderState(other,0));set(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu));
        set(d->SetTexture(0,color.texture.p));set(d->SetTexture(1,cpuAlpha?cpu.texture.p:aperture.texture.p));
        set(d->SetTexture(2,gpuBounds?bounds.texture.p:nullptr));
        for(UINT i=0;i<3;++i){
            set(d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_POINT));set(d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_POINT));
            set(d->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE));set(d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,FALSE));
            set(d->SetSamplerState(i,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP));set(d->SetSamplerState(i,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP));
        }
        const float x0=float(area.left)-.5f,y0=float(area.top)-.5f,x1=float(area.right)-.5f,y1=float(area.bottom)-.5f;
        const float quad[][4]={{x0,y0,0,1},{x1,y0,0,1},{x0,y1,0,1},{x1,y1,0,1}};
        if(SUCCEEDED(hr))hr=d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(quad[0]));
        if(maskSubmitted)*maskSubmitted=SUCCEEDED(hr);
        const HRESULT restored=state.p->Apply();
        return FAILED(restored)?restored:hr;
    }
};
}
