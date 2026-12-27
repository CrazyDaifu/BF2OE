#pragma once
#include "scene_receipt.hpp"
#include "aperture_trial.hpp"
#include "coverage.hpp"
#include "visible_coverage.hpp"
#include "shader_depth_policy.hpp"
#include "R6DrawScope.h"
#include "texture_lens_marker.hpp"
#include "fov_probe.hpp"
#include "capture_projection_policy.hpp"
#include "capture_image_writer.hpp"
#include "mark_notice.hpp"
#include <atomic>
#include <memory>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <utility>
#ifndef BF2OE_CAPTURE_CLOCK
#define BF2OE_CAPTURE_CLOCK() GetTickCount()
#endif

// Explicit F7 diagnostics only. No borrowed game/COM pointer leaves observe().
namespace bf2oe_manual_capture {
constexpr size_t MaxBytes=64u*1024u*1024u, MaxLights=128, MaxDetails=8, MaxImages=4;
// Leave room for fixed records and bounded summary serialization as well as the
// explicitly counted image/program/state payload.
constexpr size_t PayloadLimit=MaxBytes-2u*1024u*1024u;
inline void quoted(std::ostream& s,const std::string& v){s<<'"';for(unsigned char c:v){if(c=='"'||c=='\\')s<<'\\'<<char(c);else if(c<32)s<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<unsigned(c)<<std::dec;else s<<char(c);}s<<'"';}
inline void hr_field(std::ostream& s,const char* name,HRESULT h){s<<'"'<<name<<"HRESULT\":"<<uint32_t(h);}
inline void material_json(std::ostream& s,const r6bridge::MaterialSnapshot& material){
    s<<"{\"class\":"<<unsigned(material.classification)<<",\"reason\":"<<unsigned(material.reason)<<",\"format\":"<<material.format<<",\"alpha\":"<<material.alpha<<",\"techniqueLength\":"<<material.techniqueLength<<",\"technique\":";
    quoted(s,std::string(material.technique,strnlen_s(material.technique,sizeof material.technique)));s<<'}';
}
inline std::atomic<bool>& writer_busy(){static std::atomic<bool> b{false};return b;}
inline std::atomic<bool>& capture_busy(){static std::atomic<bool> b{false};return b;}
inline std::atomic<bool>& physical_down(){static std::atomic<bool> b{false};return b;}
inline std::atomic<unsigned long>& rejected_requests(){static std::atomic<unsigned long> n{0};return n;}
inline std::atomic<unsigned long>& next_session(){static std::atomic<unsigned long> n{0};return n;}
struct Raster {
    coverage::Image image;
    HRESULT hr=S_FALSE;
    bool restored=true;
    // All stages are module-owned literals. Assigning failure information must
    // not allocate while the diagnostic RT is temporarily bound.
    const char* stage="not_requested";
    HRESULT saveHr=S_FALSE;
    const char* saveStage="not_requested";
};
inline Raster read_color(IDirect3DDevice9* d,IDirect3DSurface9* source){
    Raster r;coverage::Ref<IDirect3DSurface9> resolve,system;D3DSURFACE_DESC desc{};
    auto check=[&](HRESULT h,const char* stage){if(FAILED(h)){r.hr=h;r.stage=stage;return false;}return true;};
    if(!d||!source){r.hr=E_INVALIDARG;r.stage="scene_missing_source";return r;}
    if(!check(source->GetDesc(&desc),"scene_desc"))return r;
    if(!desc.Width||!desc.Height||uint64_t(desc.Width)*desc.Height>PayloadLimit/4||
       (desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8)){
        r.stage="scene_size_or_format_unsupported";return r;}
    if(desc.MultiSampleType!=D3DMULTISAMPLE_NONE){
        if(!check(d->CreateRenderTarget(desc.Width,desc.Height,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,resolve.out(),nullptr),"scene_resolve_create")||
           !check(d->StretchRect(source,nullptr,resolve.p,nullptr,D3DTEXF_NONE),"scene_resolve"))return r;
        source=resolve.p;
    }
    if(!check(d->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,system.out(),nullptr),"scene_system_create")||
       !check(d->GetRenderTargetData(source,system.p),"scene_readback"))return r;
    r.image.argb.resize(size_t(desc.Width)*desc.Height);
    D3DLOCKED_RECT lock{};if(!check(system.p->LockRect(&lock,nullptr,D3DLOCK_READONLY),"scene_lock")){r.image.argb.clear();return r;}
    const bool valid=lock.pBits&&lock.Pitch>=int64_t(desc.Width)*4;
    if(valid)for(UINT y=0;y<desc.Height;++y)memcpy(r.image.argb.data()+size_t(y)*desc.Width,static_cast<const BYTE*>(lock.pBits)+size_t(y)*lock.Pitch,size_t(desc.Width)*4);
    const HRESULT unlocked=system.p->UnlockRect();
    if(!valid||FAILED(unlocked)){r.image.argb.clear();r.hr=valid?unlocked:E_FAIL;r.stage="scene_unlock_or_pitch";return r;}
    r.image.width=desc.Width;r.image.height=desc.Height;r.hr=S_OK;r.stage="captured";return r;
}
enum class RawFail { none, after_target };
// Constant-ID geometry only; the original PS alpha/discard/depth semantics are
// deliberately not claimed. Native DS is NEVER unbound, cleared, or written.
inline Raster raw_geometry(IDirect3DDevice9* d,bool unwrapped,const coverage::DrawArgs& draw,RawFail fail=RawFail::none){
    Raster r;if(!unwrapped){r.stage="mask_native_domain_unproven";return r;}
    if(!d||draw.type!=D3DPT_TRIANGLELIST||!draw.vertices||!draw.primitives){r.stage="mask_draw_unsupported";return r;}
    coverage::Ref<IDirect3DSurface9> targets[4],depth,target,resolve;
    coverage::Ref<IDirect3DStateBlock9> state;coverage::Ref<IDirect3DPixelShader9> pixel;
    D3DCAPS9 caps{};D3DSURFACE_DESC desc{},dd{};D3DVIEWPORT9 viewport{};RECT scissor{};float constant[4]{};
    auto check=[&](HRESULT h,const char* stage){if(FAILED(h)){r.hr=h;r.stage=stage;return false;}return true;};
    if(!check(d->GetDeviceCaps(&caps),"mask_caps"))return r;
    const UINT slots=(std::min<UINT>)(caps.NumSimultaneousRTs,4u);if(!slots){r.stage="mask_no_rt";return r;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"mask_get_rt"))return r;}
    if(!targets[0].p||!check(targets[0].p->GetDesc(&desc),"mask_rt_desc"))return r;
    if(!desc.Width||!desc.Height||uint64_t(desc.Width)*desc.Height>4194304u){r.stage="mask_size_unsupported";return r;}
    const HRESULT dh=d->GetDepthStencilSurface(depth.out());if(dh!=D3DERR_NOTFOUND&&!check(dh,"mask_get_ds"))return r;
    if(depth.p){
        if(!check(depth.p->GetDesc(&dd),"mask_ds_desc"))return r;
        if(dd.Width!=desc.Width||dd.Height!=desc.Height||dd.MultiSampleType!=desc.MultiSampleType||dd.MultiSampleQuality!=desc.MultiSampleQuality){r.stage="mask_native_ds_domain_mismatch";return r;}
        coverage::Ref<IDirect3D9> api;D3DDEVICE_CREATION_PARAMETERS creation{};D3DDISPLAYMODE display{};
        if(!check(d->GetDirect3D(api.out()),"mask_api")||!api.p||!check(d->GetCreationParameters(&creation),"mask_creation")||
           !check(d->GetDisplayMode(0,&display),"mask_display")||!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A8R8G8B8,dd.Format),"mask_ds_format"))return r;
    }
    if(!check(d->CreateRenderTarget(desc.Width,desc.Height,D3DFMT_A8R8G8B8,desc.MultiSampleType,desc.MultiSampleQuality,FALSE,target.out(),nullptr),"mask_create_rt")||
       !check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(CoverageIDPS),pixel.out()),"mask_create_ps")||
       !check(d->GetViewport(&viewport),"mask_viewport")||!check(d->GetScissorRect(&scissor),"mask_scissor")||
       !check(d->GetPixelShaderConstantF(0,constant,1),"mask_get_c0")||
       !check(d->CreateStateBlock(D3DSBT_ALL,state.out()),"mask_state")||!check(state.p->Capture(),"mask_state_capture"))return r;
    bool ready=true;for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"mask_detach_mrt");
    ready=ready&&check(d->SetRenderTarget(0,target.p),"mask_set_rt");
    if(ready&&fail==RawFail::after_target){r.hr=E_FAIL;r.stage="mask_test_after_target";ready=false;}
    if(ready){D3DVIEWPORT9 full{0,0,desc.Width,desc.Height,0,1};
        ready=check(d->SetViewport(&full),"mask_clear_viewport")&&check(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE),"mask_clear_scissor")&&
            check(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0),"mask_clear_color_only")&&check(state.p->Apply(),"mask_reapply")&&
            check(d->SetViewport(&viewport),"mask_draw_viewport")&&check(d->SetScissorRect(&scissor),"mask_draw_scissor");}
    const float id[4]{1.f/255.f,0,0,1};
    ready=ready&&check(d->SetPixelShader(pixel.p),"mask_set_ps")&&check(d->SetPixelShaderConstantF(0,id,1),"mask_set_id");
    const struct {D3DRENDERSTATETYPE state;DWORD value;} settings[]={
        {D3DRS_ZENABLE,FALSE},{D3DRS_ZWRITEENABLE,FALSE},{D3DRS_STENCILENABLE,FALSE},{D3DRS_STENCILWRITEMASK,0},
        {D3DRS_STENCILFAIL,D3DSTENCILOP_KEEP},{D3DRS_STENCILZFAIL,D3DSTENCILOP_KEEP},{D3DRS_STENCILPASS,D3DSTENCILOP_KEEP},
        {D3DRS_CCW_STENCILFAIL,D3DSTENCILOP_KEEP},{D3DRS_CCW_STENCILZFAIL,D3DSTENCILOP_KEEP},{D3DRS_CCW_STENCILPASS,D3DSTENCILOP_KEEP},
        {D3DRS_COLORWRITEENABLE,15},{D3DRS_SRGBWRITEENABLE,FALSE},{D3DRS_DITHERENABLE,FALSE},{D3DRS_ALPHATESTENABLE,FALSE},
        {D3DRS_ALPHABLENDENABLE,FALSE},{D3DRS_FOGENABLE,FALSE}};
    for(const auto& setting:settings)if(ready)ready=check(d->SetRenderState(setting.state,setting.value),"mask_readonly_state");
    bool captured=false;if(ready)captured=check(d->DrawIndexedPrimitive(draw.type,draw.base,draw.minimum,draw.vertices,draw.first,draw.primitives),"mask_draw");
    HRESULT restore=S_OK;auto restore_one=[&](HRESULT h){if(FAILED(h)&&SUCCEEDED(restore))restore=h;};
    for(UINT i=1;i<slots;++i)restore_one(d->SetRenderTarget(i,nullptr));
    restore_one(d->SetRenderTarget(0,targets[0].p));for(UINT i=1;i<slots;++i)restore_one(d->SetRenderTarget(i,targets[i].p));
    restore_one(state.p->Apply());restore_one(d->SetPixelShaderConstantF(0,constant,1));restore_one(d->SetViewport(&viewport));restore_one(d->SetScissorRect(&scissor));
    r.restored=SUCCEEDED(restore);if(!r.restored){r.hr=restore;r.stage="mask_restore_failed";return r;}
    if(!captured)return r;
    r=read_color(d,target.p);r.restored=true;if(SUCCEEDED(r.hr))r.stage="raw_geometry_not_alpha_or_visibility";return r;
}
// Same current draw, preserved native DS and the production PS-depth proof.
// Diagnostic only; no classification or effect authorization is granted.
inline Raster visible_geometry(IDirect3DDevice9* d,bool unwrapped,const coverage::DrawArgs& draw,bool visibility=true){
    Raster r;if(!d||!unwrapped){r.stage="visible_native_domain_unproven";return r;}
    visible_coverage::Context context;bf2oe_ps_id::Context retained;
    bf2oe_ps_id::Prepared prepared;const bool clip=bf2oe_shader_depth::current_uses_clip_depth(d);
    if(!clip){const auto result=bf2oe_ps_id::prepare(d,retained,prepared);
        if(!result.eligible){r.hr=result.hr;r.stage=result.stage;return r;}}
    const auto captured=visible_coverage::capture(d,context,draw,{unwrapped,clip,clip?nullptr:&prepared},visibility);
    r.hr=captured.hr;r.stage=captured.stage;r.restored=captured.restored;
    if(!captured.restored||FAILED(captured.hr)||!captured.captured)return r;
    const auto read=visible_coverage::readback(d,context,r.image);
    r.hr=read.hr;r.stage=SUCCEEDED(read.hr)&&read.captured?(visibility?"current_native_visible_same_draw":"current_matched_program_raw_same_draw"):read.stage;
    return r;
}
struct Light {
    unsigned boundaryCount=0;HRESULT boundaryHr=S_FALSE;
    uint64_t ordinal=0;DWORD thread=0;coverage::DrawArgs draw;
    DWORD blend=0,alphaTest=0,zwrite=0;HRESULT blendHr=E_FAIL,testHr=E_FAIL,zwriteHr=E_FAIL;
    r6bridge::MaterialSnapshot material{};bool hasProbe=false;bf2oe_fov_probe::Sample probe{};
    bool projected1P=false,projectionConstantsMatch=false,positionMatrixUsed=false,packed24=false;unsigned priority=0;HRESULT projectionHr=S_FALSE;float projection[8]{};
    bool markerEvaluated=false;bf2oe_texture_marker::Result marker{};
    std::string reason="not_evaluated",captureDecision="not_evaluated";
};
struct Detail {uint64_t ordinal=0;Light light;std::string state;std::vector<BYTE> vs,ps;Raster scene,raw,visible;bool images=false,rawVisibleComparable=false;};
// F7 only. Copy the actual unscaled aperture submitted to the consumers.
// Keep float runs compact on the render thread; expand them only in the writer.
struct SelectedMask {
    const char* status="not_selected";
    unsigned width=0,height=0,limit=0,channel=0;
    uint64_t ordinal=0,visible=0;
    bool rows=false;
    float box[4]{};
    std::vector<float> spans;
    coverage::Image image;
    static bool floats(IDirect3DDevice9* d,IDirect3DTexture9* texture,UINT h,float* dst){
        coverage::Ref<IDirect3DSurface9> src,sys;
        D3DSURFACE_DESC desc{};
        if(!texture||FAILED(texture->GetSurfaceLevel(0,src.out()))||FAILED(src.p->GetDesc(&desc))||
           desc.Width!=1||desc.Height!=h||desc.Format!=D3DFMT_A32B32G32R32F||
           FAILED(d->CreateOffscreenPlainSurface(1,h,desc.Format,D3DPOOL_SYSTEMMEM,sys.out(),nullptr))||
           FAILED(d->GetRenderTargetData(src.p,sys.p)))return false;
        D3DLOCKED_RECT data{};
        if(FAILED(sys.p->LockRect(&data,nullptr,D3DLOCK_READONLY)))return false;
        const bool valid=data.pBits&&data.Pitch>=16;
        if(valid)for(UINT y=0;y<h;++y)std::memcpy(dst+4*y,static_cast<BYTE*>(data.pBits)+y*data.Pitch,16);
        return SUCCEEDED(sys.p->UnlockRect())&&valid;
    }
    void capture(IDirect3DDevice9* d,IDirect3DTexture9* pixels,IDirect3DTexture9* bounds,
                 bool runs,UINT w,UINT h,unsigned percent,uint64_t index,size_t& bytes,IDirect3DTexture9* winner=nullptr) noexcept {
        if(width)return;
        width=w;height=h;ordinal=index;rows=runs;limit=(std::min)(w,h)*percent/100;
        status="read_failed";
        try{
            if(!d||!w||!h||!pixels||!floats(d,bounds,1,box))return;
            for(float v:box)if(!std::isfinite(v))return;
            float choice[4]{};
            if(winner&&floats(d,winner,1,choice)){
                if(choice[1]<-.5f){status="over_limit";return;}
                if(choice[0]<-.5f)channel=5;
                else for(unsigned n=0;n<4;++n)if(choice[n]>.5f)channel=n+1;
            }
            if(box[2]<=box[0]||box[3]<=box[1]){status="empty";return;}
            if(box[0]<0||box[1]<0||box[2]>w||box[3]>h){status="invalid_bounds";return;}
            if(box[2]-box[0]>limit||box[3]-box[1]>limit){status="over_limit";return;}
            const uint64_t cost=uint64_t(w)*h*4+(runs?uint64_t(h)*16:0);
            if(bytes>PayloadLimit||cost>PayloadLimit-bytes){status="budget";return;}
            bytes+=size_t(cost);
            if(runs){
                spans.resize(4*h);
                if(!floats(d,pixels,h,spans.data()))return;
            }else{
                coverage::Ref<IDirect3DSurface9> src;
                if(FAILED(pixels->GetSurfaceLevel(0,src.out())))return;
                auto r=read_color(d,src.p);
                if(r.hr!=S_OK||r.image.width!=w||r.image.height!=h)return;
                image=std::move(r.image);
            }
            status="captured";
        }catch(...){status="allocation_failed";}
    }
    void expand(){
        if(std::strcmp(status,"captured"))return;
        image.width=width;image.height=height;image.argb.resize(size_t(width)*height);
        bool columns=rows&&spans[2]==2.f;visible=0;
        for(UINT y=0;y<height;++y)for(UINT x=0;x<width;++x){
            auto& pixel=image.argb[size_t(y)*width+x];
            bool hit=x>=box[0]&&x<box[2]&&y>=box[1]&&y<box[3];
            if(hit&&rows){
                const UINT k=columns?x-UINT(box[0]):y;
                const UINT v=columns?y:x;
                hit=k<height&&((v>=spans[4*k]&&v<spans[4*k+1])||
                    (spans[2]==3.f&&v>=spans[4*k+2]&&v<spans[4*k+3]));
            }else if(hit)hit=(pixel>>24)==255;
            pixel=hit?0xffffffff:0xff000000;visible+=hit;
        }
        if(!visible)status="empty";
    }
};
struct Job {
    SelectedMask selected;
    bf2oe_scene::Frame sceneReceipt{};
    bf2oe_aperture::Trial aperture;
    const char* modelStage="not_attempted";
    unsigned long serial=0,rejectedBusyRequests=0;DWORD pid=0,requested=0,thread=0;SYSTEMTIME time{};LARGE_INTEGER qpc{};
    uint64_t epoch=0,drawsSeen=0;size_t payloadBytes=0,imageCount=0,genericDetails=0,projectedDetails=0,knownAlphaDetails=0,unknownTechniqueDetails=0,shaderDetails=0,knownAlphaImages=0,otherImages=0;bool truncated=false;
    size_t markerReads=0;
    size_t imageOrdinalStart=0,projectedImageCandidates=0,imageAttempts=0;bool imageCoverageLimited=false;
    std::uint32_t noticeTicket=0;
    std::string completion="present";std::vector<Light> lights;std::vector<Detail> details;
};
inline void boundary_json(std::ostream& s,const Light& r){
    s<<",\"clearCountAtDraw\":"<<r.boundaryCount<<",\"lastClearHrAtDraw\":";
    if(r.boundaryCount)s<<uint32_t(r.boundaryHr);else s<<"null";
}
inline void marker_json(std::ostream& s,const Light& r){
 s<<"{\"evaluated\":"<<(r.markerEvaluated?"true":"false")<<",\"status\":";
 quoted(s,!r.markerEvaluated?"not_evaluated":r.marker.status==bf2oe_texture_marker::Status::Marked?"marked":r.marker.status==bf2oe_texture_marker::Status::Unmarked?"unmarked":"unsupported");
 s<<",\"reason\":";quoted(s,r.markerEvaluated?bf2oe_texture_marker::reason_name(r.marker.reason):"not_evaluated");
 s<<",\"nativeTextureId\":"<<r.marker.nativeTextureId<<",\"bindingSampler\":";
 if(r.marker.bindingSampler<16)s<<r.marker.bindingSampler;else s<<"null";
 s<<",\"bindingTextureId\":"<<r.marker.bindingTextureId<<",\"bindingShaderId\":"<<r.marker.bindingShaderId<<",\"samplerResolution\":";quoted(s,bf2oe_shader_sampler::reason_name(r.marker.samplerResolution));
 s<<",\"sampler0Evaluated\":"<<(r.marker.sampler0Evaluated?"true":"false")<<",\"sampler0TextureId\":"<<r.marker.sampler0TextureId;
 s<<",\"nameBytes\":\"";const char* hex="0123456789abcdef";
 for(unsigned i=0;i<r.marker.length&&i<bf2oe_texture_marker::MaxName;++i){unsigned char c=static_cast<unsigned char>(r.marker.name[i]);if(c=='"'||c=='\\')s<<'\\'<<char(c);else if(c<32||c>=127)s<<"\\u00"<<hex[c>>4]<<hex[c&15];else s<<char(c);}s<<"\"}";
}
inline void words_json(std::ostream& s,const void* data,size_t bytes){s<<'[';const BYTE* p=static_cast<const BYTE*>(data);for(size_t i=0;i<bytes/4;++i){DWORD v;memcpy(&v,p+i*4,4);if(i)s<<',';s<<v;}s<<']';}
// A bounded diagnostic priority, never an effect admission or shader/mesh gate.
// Preserve four generic observations as well, since unknown programs can use a
// different projection layout. Constant-slot contents alone do not prove that
// the current shader uses that matrix. Typed Alpha and shader evidence have
// reserved shares only with the current 1P projection witness, so early world
// passes cannot consume all late detail/images.
inline bool projection_priority(const float p[8],bf2oe_capture_projection::NearViewCheck live=nullptr){
    return bf2oe_capture_projection::first_person_rows(p,p+4,live);
}
template<class S> inline HRESULT program(S* shader,std::vector<BYTE>& bytes,size_t available){
    if(!shader)return S_FALSE;UINT count=0;HRESULT h=shader->GetFunction(nullptr,&count);if(FAILED(h))return h;
    if(count<4||count%4||count>1048576||count>available)return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    bytes.resize(count);UINT got=count;h=shader->GetFunction(bytes.data(),&got);if(FAILED(h)||got!=count){bytes.clear();return FAILED(h)?h:E_UNEXPECTED;}return S_OK;
}
inline void describe(IDirect3DDevice9* d,const Light& light,Detail& out,Job& job){
    std::ostringstream s;coverage::Ref<IDirect3DVertexShader9> vs;coverage::Ref<IDirect3DPixelShader9> ps;coverage::Ref<IDirect3DVertexDeclaration9> decl;
    HRESULT hvs=d->GetVertexShader(vs.out()),hps=d->GetPixelShader(ps.out());
    HRESULT vsRead=FAILED(hvs)?hvs:program(vs.p,out.vs,job.payloadBytes<=PayloadLimit-65536?PayloadLimit-65536-job.payloadBytes:0);job.payloadBytes+=out.vs.size();
    HRESULT psRead=FAILED(hps)?hps:program(ps.p,out.ps,job.payloadBytes<=PayloadLimit-65536?PayloadLimit-65536-job.payloadBytes:0);job.payloadBytes+=out.ps.size();
    s<<'{';hr_field(s,"VS",vsRead);s<<',';hr_field(s,"PS",psRead);s<<",\"vertexShader\":"<<reinterpret_cast<uintptr_t>(vs.p)<<",\"pixelShader\":"<<reinterpret_cast<uintptr_t>(ps.p);
    D3DCAPS9 caps{};const HRESULT ch=d->GetDeviceCaps(&caps);s<<',';hr_field(s,"caps",ch);
    const HRESULT dc=d->GetVertexDeclaration(decl.out());UINT count=0;HRESULT dh=FAILED(dc)?dc:decl.p?decl.p->GetDeclaration(nullptr,&count):S_FALSE;
    std::vector<D3DVERTEXELEMENT9> elements;if(SUCCEEDED(dh)&&count&&count<=65){elements.resize(count);dh=decl.p->GetDeclaration(elements.data(),&count);if(FAILED(dh))elements.clear();}
    s<<',';hr_field(s,"declaration",dh);s<<",\"declaration\":[";
    for(size_t i=0;i<elements.size();++i){if(i)s<<',';const auto& e=elements[i];s<<'['<<e.Stream<<','<<e.Offset<<','<<unsigned(e.Type)<<','<<unsigned(e.Method)<<','<<unsigned(e.Usage)<<','<<unsigned(e.UsageIndex)<<']';}s<<']';
    s<<",\"streams\":[";for(UINT i=0;i<(std::min<UINT>)(caps.MaxStreams,16u);++i){if(i)s<<',';coverage::Ref<IDirect3DVertexBuffer9> vb;UINT offset=0,stride=0,freq=0;D3DVERTEXBUFFER_DESC vd{};
        const HRESULT sh=d->GetStreamSource(i,vb.out(),&offset,&stride),fh=d->GetStreamSourceFreq(i,&freq);const HRESULT bh=vb.p?vb.p->GetDesc(&vd):S_FALSE;
        s<<"{\"slot\":"<<i<<",\"object\":"<<reinterpret_cast<uintptr_t>(vb.p)<<",\"offset\":"<<offset<<",\"stride\":"<<stride<<",\"frequency\":"<<freq<<",\"bytes\":"<<vd.Size<<",\"usage\":"<<vd.Usage<<",\"pool\":"<<unsigned(vd.Pool)<<',';hr_field(s,"stream",sh);s<<',';hr_field(s,"frequency",fh);s<<',';hr_field(s,"buffer",bh);s<<'}';}s<<']';
    coverage::Ref<IDirect3DIndexBuffer9> ib;D3DINDEXBUFFER_DESC id{};const HRESULT ih=d->GetIndices(ib.out()),idh=ib.p?ib.p->GetDesc(&id):S_FALSE;
    s<<",\"indices\":{\"object\":"<<reinterpret_cast<uintptr_t>(ib.p)<<",\"bytes\":"<<id.Size<<",\"format\":"<<unsigned(id.Format)<<",\"usage\":"<<id.Usage<<",\"pool\":"<<unsigned(id.Pool)<<',';hr_field(s,"get",ih);s<<',';hr_field(s,"desc",idh);s<<'}';
    D3DVIEWPORT9 vp{};RECT sc{};HRESULT vh=d->GetViewport(&vp),sch=d->GetScissorRect(&sc);s<<",\"viewportWords\":";words_json(s,&vp,sizeof(vp));s<<',';hr_field(s,"viewport",vh);s<<",\"scissor\": ["<<sc.left<<','<<sc.top<<','<<sc.right<<','<<sc.bottom<<"],";hr_field(s,"scissor",sch);
    s<<",\"renderStates\":[";const D3DRENDERSTATETYPE states[]={D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHAREF,D3DRS_ALPHAFUNC,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_SRCBLENDALPHA,D3DRS_DESTBLENDALPHA,D3DRS_BLENDOPALPHA,D3DRS_CULLMODE,D3DRS_ZENABLE,D3DRS_ZFUNC,D3DRS_ZWRITEENABLE,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS,D3DRS_STENCILENABLE,D3DRS_STENCILFUNC,D3DRS_STENCILREF,D3DRS_STENCILMASK,D3DRS_STENCILWRITEMASK,D3DRS_STENCILFAIL,D3DRS_STENCILZFAIL,D3DRS_STENCILPASS,D3DRS_TWOSIDEDSTENCILMODE,D3DRS_CCW_STENCILFUNC,D3DRS_CCW_STENCILFAIL,D3DRS_CCW_STENCILZFAIL,D3DRS_CCW_STENCILPASS,D3DRS_COLORWRITEENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_MULTISAMPLEANTIALIAS,D3DRS_MULTISAMPLEMASK};
    for(size_t i=0;i<sizeof(states)/sizeof(states[0]);++i){DWORD value=0;HRESULT h=d->GetRenderState(states[i],&value);if(i)s<<',';s<<'['<<unsigned(states[i])<<','<<value<<','<<uint32_t(h)<<']';}s<<']';
    s<<",\"surfaces\":[";for(UINT i=0;i<5;++i){coverage::Ref<IDirect3DSurface9> surf;D3DSURFACE_DESC sd{};HRESULT h=i==4?d->GetDepthStencilSurface(surf.out()):d->GetRenderTarget(i,surf.out());HRESULT desc=surf.p?surf.p->GetDesc(&sd):S_FALSE;if(i)s<<',';s<<"{\"slot\":"<<i<<",\"object\":"<<reinterpret_cast<uintptr_t>(surf.p)<<",\"width\":"<<sd.Width<<",\"height\":"<<sd.Height<<",\"format\":"<<unsigned(sd.Format)<<",\"samples\":"<<unsigned(sd.MultiSampleType)<<",\"quality\":"<<sd.MultiSampleQuality<<',';hr_field(s,"get",h);s<<',';hr_field(s,"desc",desc);s<<'}';}s<<']';
    s<<",\"constants\":{";bool first=true;
    for(unsigned kind=0;kind<2;++kind){DWORD version=0;const auto& code=kind?out.ps:out.vs;if(code.size()>=4)memcpy(&version,code.data(),4);
        const UINT major=(version>>8)&255;const UINT floats=kind?(major>=3?224u:major>=2?32u:major?8u:0u):(std::min<UINT>)(caps.MaxVertexShaderConst,256u);
        if(!first)s<<',';first=false;s<<'"'<<(kind?"PS":"VS")<<"Float\":{\"count\":"<<floats<<",\"words\":";
        std::vector<float> f(size_t(floats)*4);const HRESULT fh=!floats?S_FALSE:kind?d->GetPixelShaderConstantF(0,f.data(),floats):d->GetVertexShaderConstantF(0,f.data(),floats);words_json(s,f.data(),SUCCEEDED(fh)?f.size()*4:0);s<<',';hr_field(s,"get",fh);s<<'}';
        int ints[64]{};BOOL bools[16]{};const HRESULT ni=kind?d->GetPixelShaderConstantI(0,ints,16):d->GetVertexShaderConstantI(0,ints,16),nb=kind?d->GetPixelShaderConstantB(0,bools,16):d->GetVertexShaderConstantB(0,bools,16);
        s<<",\""<<(kind?"PS":"VS")<<"Int\":{\"words\":";words_json(s,ints,SUCCEEDED(ni)?sizeof(ints):0);s<<',';hr_field(s,"get",ni);s<<"},\""<<(kind?"PS":"VS")<<"Bool\":{\"words\":";words_json(s,bools,SUCCEEDED(nb)?sizeof(bools):0);s<<',';hr_field(s,"get",nb);s<<'}';
    }s<<"}}";out.state=s.str();if(job.payloadBytes>PayloadLimit||out.state.size()>PayloadLimit-job.payloadBytes){out.state="{}";job.truncated=true;}job.payloadBytes+=out.state.size();(void)light;
}
inline bool write_file(const std::wstring& path,const void* data,size_t bytes,DWORD& error){
    if(bytes>MAXDWORD){error=ERROR_FILE_TOO_LARGE;return false;}HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE){error=GetLastError();return false;}DWORD written=0;bool okay=WriteFile(f,data,DWORD(bytes),&written,nullptr)!=FALSE;error=okay&&written==bytes?ERROR_SUCCESS:okay?ERROR_WRITE_FAULT:GetLastError();CloseHandle(f);return error==ERROR_SUCCESS;
}
inline bool directory(const std::wstring& path,DWORD& error){if(CreateDirectoryW(path.c_str(),nullptr)){error=0;return true;}error=GetLastError();if(error==ERROR_ALREADY_EXISTS&&(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_DIRECTORY)){error=0;return true;}return false;}
inline std::wstring log_root(){std::vector<wchar_t> path(32768);DWORD n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));if(!n||n>=path.size())return {};std::wstring p(path.data(),n);const auto slash=p.find_last_of(L"\\/");if(slash==std::wstring::npos)return {};p.resize(slash);if(p.compare(0,4,L"\\\\?\\")!=0)p=p.compare(0,2,L"\\\\")==0?L"\\\\?\\UNC\\"+p.substr(2):L"\\\\?\\"+p;return p;}
inline void worker_report(const std::wstring& root,const char* stage,DWORD error) noexcept {
    char line[256];_snprintf_s(line,sizeof(line),_TRUNCATE,"PID=%lu stage=N23_F7_%s error=%lu\r\n",GetCurrentProcessId(),stage,error);OutputDebugStringA(line);
    if(root.empty())return;HANDLE f=CreateFileW((root+L"\\BF2OE\\logs\\BF2OE.LensMVP.log").c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(f!=INVALID_HANDLE_VALUE){DWORD n=0;WriteFile(f,line,DWORD(strlen(line)),&n,nullptr);CloseHandle(f);}
}
inline std::string summary(const Job& job,const std::vector<std::string>& files){
    std::ostringstream s;s<<"{\"stage\":\"N63_F7_user_reported_entity_lens_missed\",\"buildRole\":\"N28_D63_MARKER_RECOVERY_DIAGNOSTICS\",\"captureVersion\":63,\"markKind\":\"missing-lens\",\"hotkey\":\"F7\",\"imageEncoding\":{\"scene\":\"JPEG\",\"sceneQuality\":0.90,\"sceneAlphaStored\":false,\"raw\":\"PNG\",\"rawPixelsExact\":true,\"encodingThread\":\"CPU_writer\"},\"pid\":"<<job.pid<<",\"session\":"<<job.serial<<",\"presentEpoch\":"<<job.epoch<<",\"requestTick\":"<<job.requested<<",\"requestThread\":"<<job.thread<<",\"requestQPC\":"<<job.qpc.QuadPart<<",\"completion\":";quoted(s,job.completion);s<<",\"sceneReceipt\":";job.sceneReceipt.json(s);s<<",\"apertureProbe\":";job.aperture.json(s);
    s<<",\"modelZoomStage\":";quoted(s,job.modelStage);
    const auto& m=job.selected;
    s<<",\"selectedMask\":{\"status\":";quoted(s,m.status);
    s<<",\"channel\":"<<m.channel<<",\"ordinal\":"<<m.ordinal<<",\"width\":"<<m.width<<",\"height\":"<<m.height
     <<",\"extentLimit\":"<<m.limit<<",\"pixels\":"<<m.visible<<",\"bounds\":";
    if(m.visible)s<<'['<<m.box[0]<<','<<m.box[1]<<','<<m.box[2]<<','<<m.box[3]<<']';else s<<"null";
    s<<",\"boundsCenter\":";
    if(m.visible)s<<'['<<(m.box[0]+m.box[2])*.5<<','<<(m.box[1]+m.box[3])*.5<<']';else s<<"null";
    s<<'}';
    s<<",\"existingLensSubmissions\":"<<job.sceneReceipt.submitted;
    s<<",\"commonRenderFrameKnown\":false,\"semanticLensVerified\":false,\"effectPermission\":false,\"sourcePhase\":\"same_draw_pre_native_before_product_attempt\",\"visibleMask\":\"same_draw_native_depth_when_proven\",\"rejectedBusyRequests\":"<<job.rejectedBusyRequests<<",\"imagePriority\":\"actual_position_c78_c81_current_1P_projection_reserves_images_not_effect_permission\",\"genericDetails\":"<<job.genericDetails<<",\"projectedDetails\":"<<job.projectedDetails<<",\"knownAlphaDetails\":"<<job.knownAlphaDetails<<",\"unknownTechniqueDetails\":"<<job.unknownTechniqueDetails<<",\"shaderDetails\":"<<job.shaderDetails<<",\"payloadBytes\":"<<job.payloadBytes<<",\"drawsSeen\":"<<job.drawsSeen<<",\"imageOrdinalStart\":"<<job.imageOrdinalStart<<",\"projectedImageCandidates\":"<<job.projectedImageCandidates<<",\"imageAttempts\":"<<job.imageAttempts<<",\"maxImageAttempts\":"<<MaxImages<<",\"truncated\":"<<(job.truncated?"true":"false")<<",\"draws\":[";
    for(size_t i=0;i<job.lights.size();++i){const auto& r=job.lights[i];if(i)s<<',';s<<"{\"ordinal\":"<<r.ordinal;boundary_json(s,r);s<<",\"thread\":"<<r.thread<<",\"tuple\":["<<unsigned(r.draw.type)<<','<<r.draw.base<<','<<r.draw.minimum<<','<<r.draw.vertices<<','<<r.draw.first<<','<<r.draw.primitives<<"],\"alphaBlend\":"<<r.blend<<",\"alphaTest\":"<<r.alphaTest<<",\"zwrite\":"<<r.zwrite<<",\"stateHRESULTs\":["<<uint32_t(r.blendHr)<<','<<uint32_t(r.testHr)<<','<<uint32_t(r.zwriteHr)<<"],\"projected1P\":"<<(r.projected1P?"true":"false")<<",\"projectionConstantsMatch\":"<<(r.projectionConstantsMatch?"true":"false")<<",\"positionMatrixUsed\":"<<(r.positionMatrixUsed?"true":"false")<<",\"packed24\":"<<(r.packed24?"true":"false")<<",\"capturePriority\":"<<r.priority<<",\"projectionWords\":";words_json(s,r.projection,sizeof(r.projection));s<<',';hr_field(s,"projection",r.projectionHr);s<<",\"material\":";material_json(s,r.material);s<<",\"textureMarker\":";marker_json(s,r);s<<",\"productionReason\":";quoted(s,r.reason);s<<",\"captureDecision\":";quoted(s,r.captureDecision);s<<",\"fovSampleWords\":";words_json(s,&r.probe,r.hasProbe?sizeof(r.probe):0);s<<'}';}
    s<<"],\"details\":[";for(size_t i=0;i<job.details.size();++i){if(i)s<<',';const auto& d=job.details[i];const auto& r=d.light;
        s<<"{\"ordinal\":"<<d.ordinal;boundary_json(s,r);s<<",\"thread\":"<<r.thread<<",\"tuple\":["<<unsigned(r.draw.type)<<','<<r.draw.base<<','<<r.draw.minimum<<','<<r.draw.vertices<<','<<r.draw.first<<','<<r.draw.primitives<<"],\"projected1P\":"<<(r.projected1P?"true":"false")<<",\"projectionConstantsMatch\":"<<(r.projectionConstantsMatch?"true":"false")<<",\"positionMatrixUsed\":"<<(r.positionMatrixUsed?"true":"false")<<",\"packed24\":"<<(r.packed24?"true":"false")<<",\"capturePriority\":"<<r.priority<<",\"projectionWords\":";words_json(s,r.projection,sizeof(r.projection));s<<',';hr_field(s,"projection",r.projectionHr);s<<",\"material\":";material_json(s,r.material);s<<",\"textureMarker\":";marker_json(s,r);s<<",\"productionReason\":";quoted(s,r.reason);s<<",\"captureDecision\":";quoted(s,r.captureDecision);s<<",\"fovSampleWords\":";words_json(s,&r.probe,r.hasProbe?sizeof(r.probe):0);
        s<<",\"state\":"<<d.state<<",\"rawProgramSemantics\":\"production_clip_depth_or_retained_PS\",\"rawVisibleComparable\":"<<(d.rawVisibleComparable?"true":"false")<<",\"imagesRequested\":"<<(d.images?"true":"false")<<",\"scene\":{\"stage\":";quoted(s,d.scene.stage);s<<',';hr_field(s,"read",d.scene.hr);s<<",\"format\":\"JPEG\",\"saveStage\":";quoted(s,d.scene.saveStage);s<<',';hr_field(s,"save",d.scene.saveHr);s<<"},\"raw\":{\"stage\":";quoted(s,d.raw.stage);s<<',';hr_field(s,"read",d.raw.hr);s<<",\"format\":\"PNG\",\"saveStage\":";quoted(s,d.raw.saveStage);s<<',';hr_field(s,"save",d.raw.saveHr);s<<",\"restored\":"<<(d.raw.restored?"true":"false")<<"},\"visible\":{\"stage\":";quoted(s,d.visible.stage);s<<',';hr_field(s,"read",d.visible.hr);s<<",\"format\":\"PNG\",\"saveStage\":";quoted(s,d.visible.saveStage);s<<',';hr_field(s,"save",d.visible.saveHr);s<<",\"restored\":"<<(d.visible.restored?"true":"false")<<"}}";}
    s<<"],\"files\":[";for(size_t i=0;i<files.size();++i){if(i)s<<',';quoted(s,files[i]);}s<<"]}\n";return s.str();
}
inline DWORD WINAPI writer_thread(void* pointer){
    std::unique_ptr<Job> job(static_cast<Job*>(pointer));std::wstring root;
    // The same lease covers pending, render-thread data, and writer CPU data.
    // Release the arrays before making another Device eligible, including all
    // early error returns below.
    struct Finish {std::unique_ptr<Job>& job;bool okay=false;~Finish(){const auto ticket=job?job->noticeTicket:0;job.reset();bf2oe_notice::finish(ticket,okay);capture_busy()=false;writer_busy()=false;}} finish{job};
    try{
#ifdef BF2OE_CAPTURE_WRITER_START
        BF2OE_CAPTURE_WRITER_START();
#endif
        root=log_root();DWORD error=0;if(root.empty()){worker_report(root,"path_failed",ERROR_BAD_PATHNAME);return 1;}
        std::wstring path=root;for(const wchar_t* part:{L"\\BF2OE",L"\\logs",L"\\lens-captures"}){path+=part;if(!directory(path,error)){worker_report(root,"directory_failed",error);return 1;}}
        wchar_t name[160];const auto& t=job->time;_snwprintf_s(name,_countof(name),_TRUNCATE,L"\\%04u%02u%02u-%02u%02u%02u-%03u-pid%lu-%lu",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,job->pid,job->serial);path+=name;
        if(!directory(path,error)){worker_report(root,"session_directory_failed",error);return 1;}
        std::vector<std::string> files;bool okay=true;DWORD firstError=ERROR_SUCCESS;
        auto failed=[&](DWORD code){okay=false;if(firstError==ERROR_SUCCESS)firstError=code;};
        bf2oe_capture_image::Writer images;
        auto& selected=job->selected;
        selected.expand();
        if(selected.visible){
            auto saved=images.write(path+L"\\selected-mask.png",selected.width,selected.height,
                selected.image.argb,bf2oe_capture_image::Format::ExactPng);
            if(SUCCEEDED(saved.hr))files.push_back("selected-mask.png");
            else{selected.status="save_failed";failed(DWORD(saved.hr));}
        }
        for(auto& d:job->details){
            const std::string stem="draw-"+std::to_string(d.ordinal);const std::wstring wide(stem.begin(),stem.end());
            auto bytes=[&](const char* suffix,const std::vector<BYTE>& data){if(data.empty())return;std::string filename=stem+suffix;std::wstring w(filename.begin(),filename.end());if(write_file(path+L"\\"+w,data.data(),data.size(),error))files.push_back(filename);else{failed(error);worker_report(root,"shader_write_failed",error);}};
            bytes("-vs.bin",d.vs);bytes("-ps.bin",d.ps);
            auto image=[&](const char* suffix,Raster& r,bf2oe_capture_image::Format format){if(r.image.argb.empty()){if(FAILED(r.hr)){r.saveHr=r.hr;r.saveStage="image_readback_failed";failed(DWORD(r.hr));worker_report(root,r.saveStage,DWORD(r.hr));}return;}std::string filename=stem+suffix;std::wstring w(filename.begin(),filename.end());
                const auto saved=images.write(path+L"\\"+w,r.image.width,r.image.height,r.image.argb,format);r.saveHr=saved.hr;r.saveStage=saved.stage;
                if(SUCCEEDED(saved.hr))files.push_back(filename);else{failed(DWORD(saved.hr));worker_report(root,saved.stage,DWORD(saved.hr));}};
            image("-scene.jpg",d.scene,bf2oe_capture_image::Format::SceneJpeg);image("-raw.png",d.raw,bf2oe_capture_image::Format::ExactPng);image("-visible.png",d.visible,bf2oe_capture_image::Format::ExactPng);
        }
        job->rejectedBusyRequests=rejected_requests().exchange(0);
        if(job->rejectedBusyRequests){char stage[96];_snprintf_s(stage,sizeof(stage),_TRUNCATE,"requests_rejected_capture_or_writer_busy_count_%lu",job->rejectedBusyRequests);worker_report(root,stage,ERROR_BUSY);}
        const auto text=summary(*job,files);if(!write_file(path+L"\\summary.json",text.data(),text.size(),error)){failed(error);worker_report(root,"summary_write_failed",error);}
        finish.okay=okay&&job->completion=="present";
        worker_report(root,okay?(finish.okay?"capture_complete":"capture_saved_cancelled_or_timed_out"):"capture_partial_failure",okay?0:firstError);
    }catch(...){worker_report(root,"writer_exception",ERROR_UNHANDLED_EXCEPTION);}
    return 0;
}
inline bool submit(std::unique_ptr<Job> job) noexcept {
    bool expected=false;if(!writer_busy().compare_exchange_strong(expected,true)){OutputDebugStringA("BF2OE N23 F7 capture writer busy; request dropped\n");return false;}
    HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&writer_thread),&pinned)){
        worker_report({},"writer_PIN_failed",GetLastError());job.reset();writer_busy()=false;return false;}
    HANDLE thread=CreateThread(nullptr,0,writer_thread,job.get(),0,nullptr);if(!thread){worker_report({},"writer_CreateThread_failed",GetLastError());job.reset();writer_busy()=false;return false;}job.release();CloseHandle(thread);return true;
}
class Capture {
    bool pending_=false,lease_=false;size_t nextImageOrdinal_=0;uint64_t epoch_=0;std::uint32_t noticeTicket_=0;std::unique_ptr<Job> job_;
    void release_lease() noexcept {if(lease_){lease_=false;capture_busy()=false;}}
    static void reject_busy() noexcept {++rejected_requests();bf2oe_notice::busy(7);OutputDebugStringA("BF2OE N23 F7 request_rejected_capture_or_writer_busy; no pending request retained\n");}
public:
    ~Capture(){bf2oe_notice::finish(noticeTicket_,false);job_.reset();release_lease();}
    bool active() const noexcept{return bool(job_);}
    bool restore_failed() const noexcept{return restoreFailed_;}
    void selected_mask(IDirect3DDevice9* d,IDirect3DTexture9* pixels,IDirect3DTexture9* bounds,
                       bool rows,UINT w,UINT h,unsigned percent,IDirect3DTexture9* winner=nullptr)noexcept{
        if(job_)job_->selected.capture(d,pixels,bounds,rows,w,h,percent,job_->drawsSeen,job_->payloadBytes,winner);
    }
    void model_stage(const char* stage)noexcept{if(job_)job_->modelStage=stage;}
    void aperture_clear(IDirect3DDevice9* d,HRESULT hr,bool exact,bool known){
        if(job_)job_->aperture.observe_clear(d,hr,exact,known);
    }
    void aperture_reticle(IDirect3DDevice9* d,const bf2oe_fov_probe::Sample& p,unsigned limit,
                           unsigned sight,unsigned active,unsigned drawn,bf2oe_aperture::ModelRead model,uintptr_t wrapper,bf2oe_aperture::Context* shared,
                           IDirect3DTexture9* support=nullptr){
        if(!job_||restoreFailed_)return;
        auto& a=job_->aperture;
        if(a.ready()&&sight&&active&&active==drawn)
            a.sample(d,p,limit,0,"before_ads_hud",model,wrapper,shared,support);
        a.note_reticle(d,p,sight,active,drawn);
        if(!a.restored)restoreFailed_=true;
    }
    void aperture_sample(IDirect3DDevice9* d,const bf2oe_fov_probe::Sample& p,unsigned limit,bool end,
                         bf2oe_aperture::ModelRead model,uintptr_t wrapper,bf2oe_aperture::Context* shared){
        if(!job_||!job_->aperture.ready()||restoreFailed_)return;
        auto& j=*job_;
        if(!end&&(j.lights.empty()||j.lights.back().ordinal!=j.drawsSeen||
           !j.lights.back().projected1P||!j.lights.back().packed24||
           j.lights.back().blendHr!=S_OK||!j.lights.back().blend||
           j.lights.back().zwriteHr!=S_OK||j.lights.back().zwrite))return;
        j.aperture.sample(d,p,limit,end?0:j.drawsSeen,end?"end_scene_unclassified":"before_projected_alpha",model,wrapper,shared);
        if(j.aperture.attempted&&!end){
            const auto& light=j.lights.back();
            const bool binding=light.markerEvaluated&&bf2oe_texture_marker::current_binding(light.marker);
            j.aperture.material=binding&&light.marker.status==bf2oe_texture_marker::Status::Marked?
                "bound_marker":binding&&bf2oe_texture_marker::scope_glass(light.marker)?
                "bound_glass_hint":light.material.eligible()?"eligible_alpha":"unclassified_alpha";
        }
        if(!j.aperture.restored)restoreFailed_=true;
    }
private:
    bool restoreFailed_=false;
public:
    void key(bool down,bool foreground=true,bool allowed=true) noexcept {
        const bool prior=physical_down().exchange(down);const bool edge=down&&!prior;
        if(!foreground||!edge)return;
        if(!allowed){bf2oe_notice::require_force(7);return;}
        if(job_||pending_||writer_busy()){reject_busy();return;}
        bool expected=false;
        if(!capture_busy().compare_exchange_strong(expected,true)){pending_=false;reject_busy();return;}
        lease_=true;pending_=true;noticeTicket_=bf2oe_notice::begin(7);
    }
    void begin_frame() noexcept {
        ++epoch_;if(!pending_||job_)return;pending_=false;
        try{job_.reset(new Job);job_->noticeTicket=noticeTicket_;job_->imageOrdinalStart=nextImageOrdinal_;job_->serial=++next_session();job_->pid=GetCurrentProcessId();job_->thread=GetCurrentThreadId();job_->requested=BF2OE_CAPTURE_CLOCK();job_->epoch=epoch_;GetLocalTime(&job_->time);QueryPerformanceCounter(&job_->qpc);job_->lights.reserve(MaxLights);job_->details.reserve(MaxDetails);restoreFailed_=false;}
        catch(...){bf2oe_notice::finish(noticeTicket_,false);noticeTicket_=0;job_.reset();release_lease();OutputDebugStringA("BF2OE N23 F7 capture allocation failed\n");}
    }
    void end_frame(const char* reason="present") noexcept {if(!job_)return;const auto ticket=noticeTicket_;try{nextImageOrdinal_=job_->imageCoverageLimited&&job_->projectedImageCandidates?(job_->imageOrdinalStart+1)%job_->projectedImageCandidates:0;job_->completion=reason?reason:"present";if(DWORD(BF2OE_CAPTURE_CLOCK()-job_->requested)>=500u)job_->completion="timeout_500ms";if(submit(std::move(job_)))lease_=false;else bf2oe_notice::finish(ticket,false);}catch(...){job_.reset();bf2oe_notice::finish(ticket,false);OutputDebugStringA("BF2OE N23 F7 capture seal failed\n");}noticeTicket_=0;release_lease();}
    void cancel(const char* reason) noexcept {pending_=false;if(job_)end_frame(reason?reason:"cancelled");else{bf2oe_notice::finish(noticeTicket_,false);noticeTicket_=0;release_lease();}}
    void scene(const bf2oe_scene::Frame& receipt) noexcept {if(job_)job_->sceneReceipt=receipt;}
    void note_reason(const char* reason) noexcept {
        if(job_&&!job_->lights.empty()&&reason)try{
            auto& light=job_->lights.back();if(light.reason!="not_evaluated")return;
            light.reason.assign(reason,0,(std::min)(strlen(reason),size_t(160)));
            for(auto& detail:job_->details)if(detail.ordinal==light.ordinal)detail.light.reason=light.reason;
        }catch(...){}
    }
    void observe(IDirect3DDevice9* d,bool unwrapped,const coverage::DrawArgs& draw,const r6bridge::MaterialSnapshot& material,const bf2oe_fov_probe::Sample* probe=nullptr,const char* productionReason="not_evaluated",bf2oe_texture_marker::Result (*markerReader)(void*)=nullptr,void* markerContext=nullptr,bf2oe_capture_projection::NearViewCheck live=nullptr,const bf2oe_scene::Frame* sceneFrame=nullptr) noexcept {
        if(!job_)return;
        if(DWORD(BF2OE_CAPTURE_CLOCK()-job_->requested)>=500u){
            if(sceneFrame)job_->sceneReceipt=*sceneFrame;
            end_frame("timeout_500ms");return;
        }
        try{
            auto& j=*job_;Light light;light.ordinal=++j.drawsSeen;light.thread=GetCurrentThreadId();light.draw=draw;light.material=material;
            if(sceneFrame){light.boundaryCount=sceneFrame->clears;light.boundaryHr=sceneFrame->clearHr;}
            if(probe){light.probe=*probe;light.hasProbe=true;}if(productionReason)light.reason.assign(productionReason,0,(std::min)(strlen(productionReason),size_t(160)));
            if(!d){light.reason="missing_auxiliary";}else{light.blendHr=d->GetRenderState(D3DRS_ALPHABLENDENABLE,&light.blend);light.testHr=d->GetRenderState(D3DRS_ALPHATESTENABLE,&light.alphaTest);light.zwriteHr=d->GetRenderState(D3DRS_ZWRITEENABLE,&light.zwrite);}
            const bool alpha=(SUCCEEDED(light.blendHr)&&light.blend)||(SUCCEEDED(light.testHr)&&light.alphaTest)||material.eligible();
            if(d&&alpha){
                light.projectionHr=d->GetVertexShaderConstantF(80,light.projection,2);
                light.projectionConstantsMatch=SUCCEEDED(light.projectionHr)&&projection_priority(light.projection,live);
                const bool typed=material.format>=5&&material.alpha==1;
                if(typed||light.projectionConstantsMatch){
                    light.packed24=bf2oe_capture_projection::packed24(d);
                    coverage::Ref<IDirect3DVertexShader9> shader;std::vector<BYTE> code;
                    if((light.packed24||light.projectionConstantsMatch)&&SUCCEEDED(d->GetVertexShader(shader.out()))&&
                       SUCCEEDED(program(shader.p,code,65536))&&!code.empty())
                        light.positionMatrixUsed=bf2oe_capture_projection::position_uses_78_81(reinterpret_cast<const DWORD*>(code.data()),code.size()/4);
                }
                light.projected1P=light.projectionConstantsMatch&&light.positionMatrixUsed;
                const bool transparent=SUCCEEDED(light.blendHr)&&light.blend&&SUCCEEDED(light.zwriteHr)&&!light.zwrite;
                // Reserve bounded F7 detail slots for stock programs too. The
                // independent position-use and layout flags stay literal.
                if(typed&&transparent&&light.projectionConstantsMatch)light.priority=material.eligible()?1u:2u;
                else if(light.projected1P)light.priority=3u;
            }
            if(j.lights.size()==MaxLights){j.lights.erase(j.lights.begin());j.truncated=true;}j.lights.push_back(light);
            auto limitCoverage=[&](){j.imageCoverageLimited=true;};
            auto captureDecision=[&](const char* value){light.captureDecision=value;j.lights.back().captureDecision=value;};
            if(!d||!alpha||draw.type!=D3DPT_TRIANGLELIST||!draw.vertices||!draw.primitives){captureDecision("draw_not_capture_eligible");return;}
            if(light.priority){const size_t ordinal=j.projectedImageCandidates++;
                if(ordinal<j.imageOrdinalStart){captureDecision("projected_ordinal_reserved_for_later_candidate");return;}}
            size_t* used=light.priority==1?&j.knownAlphaDetails:light.priority==2?&j.unknownTechniqueDetails:light.priority==3?&j.shaderDetails:&j.genericDetails;
            const size_t limit=light.priority==1?2:light.priority==2?4:light.priority?1:4;
            if(*used>=limit||j.details.size()>=MaxDetails||j.payloadBytes>=PayloadLimit-65536){captureDecision(j.payloadBytes>=PayloadLimit-65536?"detail_byte_budget":"detail_quota");j.truncated=true;if(light.priority)limitCoverage();return;}
            ++*used;if(light.priority)++j.projectedDetails;
            // Only bounded chosen projected candidates, before auxiliary redraws.
            if(light.priority&&markerReader&&j.markerReads<MaxImages){
                ++j.markerReads;light.marker=markerReader(markerContext);light.markerEvaluated=true;
                j.lights.back().marker=light.marker;j.lights.back().markerEvaluated=true;
            }
            Detail detail;detail.ordinal=light.ordinal;detail.light=light;describe(d,light,detail,j);
            const bool imageShare=light.priority!=0;
            if(imageShare&&j.imageAttempts<MaxImages){
                coverage::Ref<IDirect3DSurface9> target;D3DSURFACE_DESC desc{};HRESULT h=d->GetRenderTarget(0,target.out());if(SUCCEEDED(h)&&target.p)h=target.p->GetDesc(&desc);
                const uint64_t pixels=uint64_t(desc.Width)*desc.Height;
                const uint64_t bytes=pixels<=4194304u?pixels*8u:0;
                const uint64_t reserve=j.selected.width?0:(std::min<uint64_t>)(PayloadLimit,pixels*4+desc.Height*16ull+65536);
                const auto remaining=PayloadLimit-reserve;
                const bool visibleFits=bytes&&j.payloadBytes<=remaining&&pixels*12u<=remaining-j.payloadBytes;
                if(SUCCEEDED(h)&&bytes&&j.payloadBytes<=remaining&&bytes<=remaining-j.payloadBytes&&uint64_t(desc.Width)*desc.Height<=4194304u){
                    captureDecision(visibleFits?"scene_raw_visible_attempted":"scene_raw_attempted_visible_byte_budget");detail.images=true;++j.imageAttempts;++j.imageCount;if(light.priority==1)++j.knownAlphaImages;else ++j.otherImages;detail.scene=read_color(d,target.p);j.payloadBytes+=detail.scene.image.argb.size()*4;
                    detail.raw=visible_geometry(d,unwrapped,draw,false);j.payloadBytes+=detail.raw.image.argb.size()*4;
                    if(!detail.raw.restored){restoreFailed_=true;j.completion="mask_restore_failed";}
                    else if(visibleFits){detail.visible=visible_geometry(d,unwrapped,draw);j.payloadBytes+=detail.visible.image.argb.size()*4;
                        detail.rawVisibleComparable=!detail.raw.image.argb.empty()&&!detail.visible.image.argb.empty()&&SUCCEEDED(detail.raw.hr)&&SUCCEEDED(detail.visible.hr);
                        if(!detail.visible.restored){restoreFailed_=true;j.completion="visible_mask_restore_failed";}}
                    else {detail.visible.stage="visible_skipped_byte_budget";limitCoverage();j.truncated=true;}
                }else{captureDecision("image_byte_budget_or_domain_unavailable");limitCoverage();j.truncated=true;detail.scene.stage="image_budget_or_domain_unavailable";detail.scene.hr=h;detail.raw.stage="image_budget_or_domain_unavailable";}
            }else if(!light.priority){captureDecision("generic_metadata_only");detail.scene.stage=detail.raw.stage="generic_state_only_images_reserved_for_typed_alpha_or_position_witness";}
            else{captureDecision("image_attempt_quota");limitCoverage();j.truncated=true;detail.scene.stage=detail.raw.stage="image_attempt_quota";}
            detail.light.captureDecision=light.captureDecision;j.details.push_back(std::move(detail));if(restoreFailed_)end_frame("mask_restore_failed");
        }catch(...){end_frame("capture_exception");}
    }
};
}
