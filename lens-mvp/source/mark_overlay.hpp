#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <algorithm>
#include <utility>
#include "mark_notice.hpp"
#pragma comment(lib,"gdi32.lib")

// Small status paint only: no file access, GPU readback, depth switch, depth
// clear or depth/stencil write. The caller supplies the ACTUAL swap backbuffer.
namespace bf2oe_mark_overlay {
template<class T>struct Ref {T* p=nullptr;Ref()=default;Ref(const Ref&)=delete;Ref&operator=(const Ref&)=delete;~Ref(){reset();}void reset(){if(p){T* old=p;p=nullptr;old->Release();}}T** out(){reset();return &p;}};
inline std::uint64_t tick(){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return t.QuadPart;}
struct Costs {std::uint64_t raster=0,create=0,upload=0,draw=0;};
struct Context {
    Costs costs;
    Ref<IDirect3DTexture9> texture,modeTexture;
    bf2oe_notice::Phase phase=bf2oe_notice::Phase::Hidden;
    unsigned key=0;UINT width=0,height=0;
    unsigned modeKey=0,modeValue=0;bool modeDisabled=false;UINT modeWidth=0,modeHeight=0;
    void reset_default(){texture.reset();modeTexture.reset();phase=bf2oe_notice::Phase::Hidden;key=width=height=modeKey=modeValue=modeWidth=modeHeight=0;modeDisabled=false;}
    void reset_all(){reset_default();}
};
struct Result {bool drawn=false,restored=true;HRESULT hr=S_OK;const char* stage="hidden";};
inline const wchar_t* status(bf2oe_notice::Phase phase){
    using P=bf2oe_notice::Phase;
    switch(phase){case P::Waiting:return L"正在保存…";case P::Saved:return L"已保存";case P::Failed:return L"保存失败";case P::Busy:return L"采集忙，请稍后";case P::RequireForce:return L"请先按 F8 启用强制内镜放大";default:return L"";}
}
inline DWORD color(bf2oe_notice::Phase phase){
    using P=bf2oe_notice::Phase;
    return phase==P::Saved?0xFF65E68Bu:phase==P::Failed?0xFFFF6969u:0xFFFFB44Fu;
}
inline HRESULT rasterize(IDirect3DDevice9* d,const std::wstring& text,DWORD tint,Ref<IDirect3DTexture9>& output,UINT& outputWidth,UINT& outputHeight,Costs& cost){
    const auto begin=tick();
    HDC dc=CreateCompatibleDC(nullptr);if(!dc)return E_FAIL;
    HFONT font=CreateFontW(-18,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Microsoft YaHei");
    if(!font){DeleteDC(dc);return E_FAIL;}
    HGDIOBJ oldFont=SelectObject(dc,font);SIZE extent{};
    if(!GetTextExtentPoint32W(dc,text.data(),int(text.size()),&extent)){SelectObject(dc,oldFont);DeleteObject(font);DeleteDC(dc);return E_FAIL;}
    const UINT width=UINT((std::max)(80L,extent.cx+24)),height=40;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=LONG(width);info.bmiHeader.biHeight=-LONG(height);info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);SelectObject(dc,oldFont);DeleteObject(font);DeleteDC(dc);return E_OUTOFMEMORY;}
    HGDIOBJ oldBitmap=SelectObject(dc,bitmap);std::memset(pixels,0,size_t(width)*height*4);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));RECT rect{12,0,LONG(width)-12,LONG(height)};
    const int drawn=DrawTextW(dc,text.data(),int(text.size()),&rect,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    GdiFlush();
    const auto rasterEnd=tick();cost.raster+=rasterEnd-begin;
    Ref<IDirect3DTexture9> texture;HRESULT hr=drawn?d->CreateTexture(width,height,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,texture.out(),nullptr):E_FAIL;
    const auto createEnd=tick();cost.create+=createEnd-rasterEnd;
    if(SUCCEEDED(hr)){
        D3DLOCKED_RECT locked{};hr=texture.p->LockRect(0,&locked,nullptr,0);
        if(SUCCEEDED(hr)){
            const auto* src=static_cast<const DWORD*>(pixels);
            for(UINT y=0;y<height;++y){auto* dst=reinterpret_cast<DWORD*>(static_cast<uint8_t*>(locked.pBits)+size_t(y)*locked.Pitch);
                for(UINT x=0;x<width;++x){const DWORD p=src[size_t(y)*width+x];const unsigned a=(std::max)({p&255u,(p>>8)&255u,(p>>16)&255u});DWORD out=(220u+(35u*a+127u)/255u)<<24;
                    for(unsigned shift:{0u,8u,16u}){const unsigned bg=shift==16?16u:shift==8?24u:32u;const unsigned channel=(tint>>shift)&255u;out|=((bg*(255u-a)+channel*a+127u)/255u)<<shift;}dst[x]=out;}}
            hr=texture.p->UnlockRect(0);
        }
    }
    cost.upload+=tick()-createEnd;
    SelectObject(dc,oldBitmap);DeleteObject(bitmap);SelectObject(dc,oldFont);DeleteObject(font);DeleteDC(dc);
    if(SUCCEEDED(hr)){output.reset();output.p=texture.p;texture.p=nullptr;outputWidth=width;outputHeight=height;}
    return hr;
}
inline HRESULT prepare(IDirect3DDevice9* d,Context& ctx,const bf2oe_notice::View& view){
    if(ctx.texture.p&&ctx.phase==view.phase&&ctx.key==view.key)return S_OK;
    const std::wstring text=(view.key==6?L"F6 掉帧标记：":L"F7 漏识别标记：")+std::wstring(status(view.phase));
    const HRESULT hr=rasterize(d,text,color(view.phase),ctx.texture,ctx.width,ctx.height,ctx.costs);
    if(SUCCEEDED(hr)){ctx.phase=view.phase;ctx.key=view.key;}return hr;
}
inline HRESULT prepare_mode(IDirect3DDevice9* d,Context& ctx,const bf2oe_notice::ModeView& view){
    if(ctx.modeTexture.p&&ctx.modeKey==view.key&&ctx.modeValue==view.mode&&ctx.modeDisabled==view.disabled)return S_OK;
    const bool enabled=view.key==8?view.mode==2:view.mode==1;
    const std::wstring text=(view.key==8?L"F8 强制镜内放大：":L"F9 正常模式：")+std::wstring(view.disabled?L"无法开启":!enabled?L"已关闭":view.key==8?L"已开启（保留原生 FOV）":L"已开启（FOV 随动按设置）");
    const auto phase=view.disabled?bf2oe_notice::Phase::Failed:enabled?bf2oe_notice::Phase::Saved:bf2oe_notice::Phase::Busy;
    const HRESULT hr=rasterize(d,text,color(phase),ctx.modeTexture,ctx.modeWidth,ctx.modeHeight,ctx.costs);
    if(SUCCEEDED(hr)){ctx.modeKey=view.key;ctx.modeValue=view.mode;ctx.modeDisabled=view.disabled;}return hr;
}
inline Result draw(IDirect3DDevice9* d,Context& ctx,IDirect3DSurface9* backbuffer,const bf2oe_notice::View& view,bool sceneAlreadyBegun,const bf2oe_notice::ModeView& mode={}){
    ctx.costs={};
    Result result;const bool capture=view.phase!=bf2oe_notice::Phase::Hidden;if(!capture&&!mode.visible)return result;
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){result.hr=hr;result.stage=stage;return false;}return true;};
    if(!d||!backbuffer||(capture&&view.key!=6&&view.key!=7)||(mode.visible&&(mode.key!=8&&mode.key!=9))){result.hr=E_INVALIDARG;result.stage="input";return result;}
    D3DSURFACE_DESC bb{},ds{};Ref<IDirect3DSurface9> originalTargets[4],depth;Ref<IDirect3DStateBlock9> state;
    D3DCAPS9 caps{};D3DVIEWPORT9 viewport{};RECT scissor{};DWORD scissorEnabled=FALSE;
    if(!check(backbuffer->GetDesc(&bb),"backbuffer_desc")||!check(d->GetDeviceCaps(&caps),"caps"))return result;
    if(bb.Width<64||bb.Height<64||(bb.Format!=D3DFMT_A8R8G8B8&&bb.Format!=D3DFMT_X8R8G8B8)){result.hr=D3DERR_NOTAVAILABLE;result.stage="backbuffer_domain";return result;}
    const HRESULT dh=d->GetDepthStencilSurface(depth.out());if(dh!=D3DERR_NOTFOUND&&!check(dh,"get_depth"))return result;
    if(depth.p){if(!check(depth.p->GetDesc(&ds),"depth_desc"))return result;if(ds.Width!=bb.Width||ds.Height!=bb.Height||ds.MultiSampleType!=bb.MultiSampleType||ds.MultiSampleQuality!=bb.MultiSampleQuality){result.hr=D3DERR_NOTAVAILABLE;result.stage="depth_domain_mismatch";return result;}}
    const UINT slots=caps.NumSimultaneousRTs<4?UINT(caps.NumSimultaneousRTs):4u;if(!slots){result.hr=D3DERR_NOTAVAILABLE;result.stage="target_slots";return result;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,originalTargets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"get_target"))return result;}
    if(!check(d->GetViewport(&viewport),"get_viewport")||!check(d->GetScissorRect(&scissor),"get_scissor")||!check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissorEnabled),"get_scissor_enable")||(capture&&!check(prepare(d,ctx,view),"prepare_status"))||(mode.visible&&!check(prepare_mode(d,ctx,mode),"prepare_mode_status"))||!check(d->CreateStateBlock(D3DSBT_ALL,state.out()),"create_stateblock")||!check(state.p->Capture(),"capture_stateblock"))return result;
    bool began=false;if(!sceneAlreadyBegun){if(!check(d->BeginScene(),"begin_scene"))return result;began=true;}
    bool ready=true;for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"detach_mrt");
    const D3DVIEWPORT9 full{0,0,bb.Width,bb.Height,0,1};
    ready=ready&&check(d->SetRenderTarget(0,backbuffer),"set_backbuffer")&&check(d->SetViewport(&full),"set_viewport")&&check(d->SetVertexShader(nullptr),"set_vs")&&check(d->SetPixelShader(nullptr),"set_ps")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"set_fvf")&&check(d->SetStreamSourceFreq(0,1),"stream_frequency");
    for(auto pair:{std::pair<D3DTEXTURESTAGESTATETYPE,DWORD>{D3DTSS_COLOROP,D3DTOP_SELECTARG1},{D3DTSS_COLORARG1,D3DTA_TEXTURE},{D3DTSS_ALPHAOP,D3DTOP_SELECTARG1},{D3DTSS_ALPHAARG1,D3DTA_TEXTURE},{D3DTSS_TEXCOORDINDEX,0},{D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE}})if(ready)ready=check(d->SetTextureStageState(0,pair.first,pair.second),"texture_stage");
    ready=ready&&check(d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE),"disable_stage1")&&check(d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE),"disable_alpha1");
    for(auto pair:{std::pair<D3DSAMPLERSTATETYPE,DWORD>{D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP},{D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP},{D3DSAMP_MINFILTER,D3DTEXF_LINEAR},{D3DSAMP_MAGFILTER,D3DTEXF_LINEAR},{D3DSAMP_MIPFILTER,D3DTEXF_NONE},{D3DSAMP_SRGBTEXTURE,FALSE}})if(ready)ready=check(d->SetSamplerState(0,pair.first,pair.second),"sampler");
    for(auto pair:{std::pair<D3DRENDERSTATETYPE,DWORD>{D3DRS_ZENABLE,FALSE},{D3DRS_ZWRITEENABLE,FALSE},{D3DRS_STENCILENABLE,FALSE},{D3DRS_ALPHATESTENABLE,FALSE},{D3DRS_ALPHABLENDENABLE,TRUE},{D3DRS_SRCBLEND,D3DBLEND_SRCALPHA},{D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA},{D3DRS_BLENDOP,D3DBLENDOP_ADD},{D3DRS_SEPARATEALPHABLENDENABLE,FALSE},{D3DRS_SCISSORTESTENABLE,FALSE},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_FILLMODE,D3DFILL_SOLID},{D3DRS_FOGENABLE,FALSE},{D3DRS_LIGHTING,FALSE},{D3DRS_COLORWRITEENABLE,15},{D3DRS_SRGBWRITEENABLE,FALSE},{D3DRS_CLIPPLANEENABLE,0},{D3DRS_DITHERENABLE,FALSE},{D3DRS_MULTISAMPLEMASK,0xffffffffu}})if(ready)ready=check(d->SetRenderState(pair.first,pair.second),"render_state");
    auto paint=[&](IDirect3DTexture9* texture,UINT width,UINT height,UINT top){
        if(!ready||top+12>=bb.Height)return;
        struct Vertex{float x,y,z,w,u,v;};const float x=12.f-.5f,y=float(top)-.5f,w=float((std::min)(width,bb.Width-24)),h=float((std::min)(height,bb.Height-top-12));const Vertex quad[]{{x,y,0,1,0,0},{x+w,y,0,1,1,0},{x,y+h,0,1,0,1},{x+w,y+h,0,1,1,1}};
        const auto begin=tick();
        ready=check(d->SetTexture(0,texture),"set_status_texture")&&check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex)),"status_draw");if(ready){result.drawn=true;result.stage="drawn";}
        ctx.costs.draw+=tick()-begin;
    };
    if(capture)paint(ctx.texture.p,ctx.width,ctx.height,12);
    if(mode.visible)paint(ctx.modeTexture.p,ctx.modeWidth,ctx.modeHeight,capture?ctx.height+20:12);
    HRESULT restore=S_OK;auto put=[&](HRESULT h){if(FAILED(h)&&SUCCEEDED(restore))restore=h;};
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,nullptr));put(d->SetRenderTarget(0,originalTargets[0].p));for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,originalTargets[i].p));put(state.p->Apply());put(d->SetViewport(&viewport));put(d->SetScissorRect(&scissor));put(d->SetRenderState(D3DRS_SCISSORTESTENABLE,scissorEnabled));
    result.restored=SUCCEEDED(restore);if(!result.restored){result.hr=restore;result.stage="restore_failed";}
    if(began){const HRESULT endHr=d->EndScene();if(FAILED(endHr)&&SUCCEEDED(result.hr)){result.hr=endHr;result.stage="end_scene";}}
    return result;
}
}
