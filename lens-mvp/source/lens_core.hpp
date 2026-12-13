#pragma once
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdint>
#include "shaders.hpp"
namespace lens {
template<class T>struct Ref {T*p=nullptr;Ref()=default;Ref(const Ref&)=delete;Ref&operator=(const Ref&)=delete;~Ref(){reset();}T**out(){reset();return &p;}void reset(){if(p){auto old=p;p=nullptr;old->Release();}}};
struct DrawArgs {UINT count=156,first=0;int base=0;};
struct Settings {float ratio=2;float center[3]={.0011474834755063057f,.08614686504006386f,-.05752194859087467f};float logFCoef=.0752566829f;};
struct Context {
 Ref<IDirect3DTexture9> snapshot;Ref<IDirect3DSurface9> snapshotSurface;Ref<IDirect3DVertexShader9> vertex;Ref<IDirect3DPixelShader9> pixel;
 UINT width=0,height=0;D3DFORMAT format=D3DFMT_UNKNOWN;
 void reset_default(){snapshotSurface.reset();snapshot.reset();width=height=0;format=D3DFMT_UNKNOWN;}
 void reset_all(){reset_default();vertex.reset();pixel.reset();}
};
enum class FailPoint {none,before_copy,after_copy,before_draw}; // Self-owned fixture injection only; addon passes none.
struct Result {bool drawn=false,restored=true;HRESULT hr=S_OK;const char*stage="not_started";};
inline bool projected_center(const float*vs,const Settings&s,const D3DVIEWPORT9&vp,UINT width,UINT height,float*out){float local[4]={s.center[0],s.center[1],s.center[2],1},world[4]={0,0,0,1},clip[4]={};for(UINT row=0;row<3;++row)for(UINT i=0;i<4;++i)world[row]+=local[i]*vs[row*4+i];for(UINT row=0;row<4;++row)for(UINT i=0;i<4;++i)clip[row]+=world[i]*vs[(78+row)*4+i];if(!std::isfinite(clip[3])||clip[3]<=0)return false;out[0]=(vp.X+(clip[0]/clip[3]*.5f+.5f)*vp.Width+.5f)/width;out[1]=(vp.Y+(-clip[1]/clip[3]*.5f+.5f)*vp.Height+.5f)/height;return std::isfinite(out[0])&&std::isfinite(out[1]);}
inline Result render(IDirect3DDevice9*d,Context&ctx,const DrawArgs&args,const Settings&s,FailPoint fail=FailPoint::none){Result result;Ref<IDirect3DSurface9>target;Ref<IDirect3DVertexBuffer9>vb;Ref<IDirect3DIndexBuffer9>ib;Ref<IDirect3DStateBlock9>saved;
 D3DSURFACE_DESC td={};D3DVERTEXBUFFER_DESC vd={};D3DINDEXBUFFER_DESC id={};D3DVIEWPORT9 viewport={};UINT offset=0,stride=0,numVertices=0;float vs[82*4]={},unpack[4]={},ps[4*4]={},center[2]={};
 auto check=[&](HRESULT hr,const char*stage){if(FAILED(hr)){result.hr=hr;result.stage=stage;return false;}return true;};
 if(!std::isfinite(s.ratio)||s.ratio<1||s.ratio>8||!args.count||args.count%3||args.base<0){result.hr=E_INVALIDARG;result.stage="input";return result;}
 if(!check(d->GetRenderTarget(0,target.out()),"get_target")||!target.p||!check(target.p->GetDesc(&td),"target_desc")||!check(d->GetViewport(&viewport),"viewport")||!check(d->GetStreamSource(0,vb.out(),&offset,&stride),"stream0")||!vb.p||!stride||!check(vb.p->GetDesc(&vd),"vb_desc")||!check(d->GetIndices(ib.out()),"indices")||!ib.p||!check(ib.p->GetDesc(&id),"ib_desc"))return result;
 UINT indexSize=id.Format==D3DFMT_INDEX16?2:id.Format==D3DFMT_INDEX32?4:0;
 if(!indexSize||offset>vd.Size||uint64_t(args.first)+args.count>id.Size/indexSize||(vd.Size-offset)/stride<=UINT(args.base)||td.Width==0||td.Height==0||viewport.MinZ!=0||viewport.MaxZ!=1){result.hr=E_INVALIDARG;result.stage="range_or_depth_domain";return result;}
 numVertices=(vd.Size-offset)/stride-UINT(args.base); // Wide legal range; does not reconstruct original MinVertexIndex/NumVertices.
 if(!check(d->GetVertexShaderConstantF(0,vs,82),"vs_constants")||!check(d->GetVertexShaderConstantF(94,unpack,1),"vs_unpack")||!check(d->GetPixelShaderConstantF(0,ps,4),"ps_constants")||!projected_center(vs,s,viewport,td.Width,td.Height,center)){result.hr=FAILED(result.hr)?result.hr:E_INVALIDARG;result.stage="center_or_constants";return result;}
 if(!ctx.vertex.p&&!check(d->CreateVertexShader(reinterpret_cast<const DWORD*>(PackedLensVSBytes),ctx.vertex.out()),"create_vs"))return result;
 if(!ctx.pixel.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(LensPSBytes),ctx.pixel.out()),"create_ps"))return result;
 if(ctx.width!=td.Width||ctx.height!=td.Height||ctx.format!=td.Format||!ctx.snapshot.p){ctx.reset_default();if(!check(d->CreateTexture(td.Width,td.Height,1,D3DUSAGE_RENDERTARGET,td.Format,D3DPOOL_DEFAULT,ctx.snapshot.out(),nullptr),"create_snapshot")||!check(ctx.snapshot.p->GetSurfaceLevel(0,ctx.snapshotSurface.out()),"snapshot_surface")){ctx.reset_default();return result;}ctx.width=td.Width;ctx.height=td.Height;ctx.format=td.Format;}
 if(fail==FailPoint::before_copy){result.hr=E_FAIL;result.stage="injected_before_copy";return result;}
 if(!check(d->StretchRect(target.p,nullptr,ctx.snapshotSurface.p,nullptr,D3DTEXF_NONE),"copy_current_color"))return result;
 if(fail==FailPoint::after_copy){result.hr=E_FAIL;result.stage="injected_after_copy";return result;}
 if(!check(d->CreateStateBlock(D3DSBT_ALL,saved.out()),"create_stateblock")||!check(saved.p->Capture(),"capture_stateblock"))return result;
 float constants[16]={float(viewport.X),float(viewport.Y),float(viewport.Width),float(viewport.Height),1.f/td.Width,1.f/td.Height,0,0,(viewport.X+.5f*viewport.Width+.5f)/td.Width,(viewport.Y+.5f*viewport.Height+.5f)/td.Height,center[0],center[1],s.ratio,1,s.logFCoef,0};
 bool ready=check(d->SetVertexShader(ctx.vertex.p),"set_vs")&&check(d->SetPixelShader(ctx.pixel.p),"set_ps")&&check(d->SetPixelShaderConstantF(0,constants,4),"set_lens_constants")&&check(d->SetTexture(0,ctx.snapshot.p),"set_snapshot")&&check(d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR),"min_filter")&&check(d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR),"mag_filter")&&check(d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"mip_filter")&&check(d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"address_u")&&check(d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"address_v")&&check(d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE),"sampler_srgb")&&check(d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE),"write_srgb")&&check(d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE),"alpha_test")&&check(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE),"alpha_blend");
 // RT/depth, cull, scissor, stencil, ZFUNC/ZENABLE/ZWRITE and colorwrite stay as originally bound.
 if(ready&&fail!=FailPoint::before_draw){result.drawn=check(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,args.base,0,numVertices,args.first,args.count/3),"replacement_draw");if(result.drawn)result.stage="drawn";}else if(ready){result.hr=E_FAIL;result.stage="injected_before_draw";}
 HRESULT apply=saved.p->Apply();HRESULT vrestore=d->SetVertexShaderConstantF(0,vs,82);HRESULT urestore=d->SetVertexShaderConstantF(94,unpack,1);HRESULT prestore=d->SetPixelShaderConstantF(0,ps,4);result.restored=SUCCEEDED(apply)&&SUCCEEDED(vrestore)&&SUCCEEDED(urestore)&&SUCCEEDED(prestore);if(!result.restored){result.hr=FAILED(apply)?apply:FAILED(vrestore)?vrestore:FAILED(urestore)?urestore:prestore;result.stage="restore_failed";}return result;
}
}
