#pragma once
#include "coverage.hpp"
#include "visible_coverage.hpp"
#include <limits>
#include <new>

namespace bf2oe_mcx_lens {
// Local indices of the eye-side pane in the marked 1P G33 material (part 3).
// All eight shipped alpha-sort sets contain these 16 triangles, with the same
// winding. Their order and position within the native 76-triangle draw vary.
inline constexpr WORD NearPaneIndices[]={
    2,8,10, 6,8,2, 12,2,10, 5,6,2,
    12,14,2, 3,5,2, 14,16,2, 1,3,2,
    16,15,2, 0,1,2, 15,13,2, 4,0,2,
    13,11,2, 7,4,2, 11,9,2, 9,7,2
};

class NearPane {
    coverage::Ref<IDirect3DIndexBuffer9> indices_;
    coverage::Ref<IDirect3DTexture9> sampling_;
    coverage::Ref<IDirect3DSurface9> samplingSurface_;
    UINT samplingWidth_=0,samplingHeight_=0;
    IDirect3DDevice9* device_=nullptr;

    void use_device(IDirect3DDevice9* device){
        if(device_!=device){reset();device_=device;}
    }

    HRESULT prepare(IDirect3DDevice9* device){
        use_device(device);
        if(indices_.p)return S_OK;
        coverage::Ref<IDirect3DIndexBuffer9> buffer;
        HRESULT hr=device->CreateIndexBuffer(sizeof(NearPaneIndices),D3DUSAGE_WRITEONLY,
            D3DFMT_INDEX16,D3DPOOL_DEFAULT,buffer.out(),nullptr);
        if(FAILED(hr))return hr;
        void* data=nullptr;
        hr=buffer.p->Lock(0,sizeof(NearPaneIndices),&data,0);
        if(FAILED(hr))return hr;
        std::memcpy(data,NearPaneIndices,sizeof(NearPaneIndices));
        hr=buffer.p->Unlock();
        if(FAILED(hr))return hr;
        indices_.p=buffer.p;buffer.p=nullptr;
        return S_OK;
    }

public:
    void reset(){
        samplingSurface_.reset();sampling_.reset();indices_.reset();
        samplingWidth_=samplingHeight_=0;device_=nullptr;
    }

    // A single current observation for GPU sampling. Borrowed until the next
    // MSAA resolve/reset; a failed transfer never returns the old contents.
    IDirect3DTexture9* sampling_texture(IDirect3DDevice9* device,const visible_coverage::Context& ctx){
        if(!device)return nullptr;
        use_device(device);
        if(ctx.samples==D3DMULTISAMPLE_NONE)return ctx.texture.p;
        if(!ctx.target.p||!ctx.width||!ctx.height)return nullptr;
        if(!samplingSurface_.p||ctx.width!=samplingWidth_||ctx.height!=samplingHeight_){
            samplingSurface_.reset();sampling_.reset();
            if(FAILED(device->CreateTexture(ctx.width,ctx.height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,
                    D3DPOOL_DEFAULT,sampling_.out(),nullptr))||
               FAILED(sampling_.p->GetSurfaceLevel(0,samplingSurface_.out())))return nullptr;
            samplingWidth_=ctx.width;samplingHeight_=ctx.height;
        }
        return SUCCEEDED(device->StretchRect(ctx.target.p,nullptr,samplingSurface_.p,nullptr,D3DTEXF_NONE))?sampling_.p:nullptr;
    }

    // Caller has already verified the current MCX role, material and binding.
    // Keep the native stream, per-part deformation and projection; privately
    // replace only the index stream for the duration of this observation.
    template<class F>
    coverage::Result observe(IDirect3DDevice9* device,const coverage::DrawArgs& original,F&& capture){
        coverage::Result result;
        const int64_t base=int64_t(original.base)+original.minimum;
        if(!device||original.type!=D3DPT_TRIANGLELIST||original.vertices!=63||
           original.primitives!=76||base>(std::numeric_limits<INT>::max)()){
            result.hr=E_INVALIDARG;result.stage="mcx_near_pane_input";return result;
        }
        result.hr=prepare(device);
        if(FAILED(result.hr)){result.stage="mcx_near_pane_prepare";return result;}
        coverage::Ref<IDirect3DIndexBuffer9> originalBuffer;
        result.hr=device->GetIndices(originalBuffer.out());
        if(FAILED(result.hr)||!originalBuffer.p){
            if(SUCCEEDED(result.hr))result.hr=S_FALSE;
            result.stage="mcx_near_pane_original_indices";return result;
        }
        result.hr=device->SetIndices(indices_.p);
        if(FAILED(result.hr))result.stage="mcx_near_pane_bind";
        else try{
            result=capture(coverage::DrawArgs{D3DPT_TRIANGLELIST,INT(base),0,17,0,16});
        }catch(const std::bad_alloc&){
            result={false,false,E_OUTOFMEMORY,"mcx_near_pane_capture_allocation"};
        }catch(...){
            result={false,false,E_FAIL,"mcx_near_pane_capture_exception"};
        }
        const HRESULT restored=device->SetIndices(originalBuffer.p);
        if(FAILED(restored))result={false,false,restored,"mcx_near_pane_restore_indices"};
        return result;
    }
};
}
