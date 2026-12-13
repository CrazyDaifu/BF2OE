#pragma once
#include <d3d9.h>
#include <array>
#include <vector>
#include <cstdint>
#include <cstring>
#include "capture_projection_policy.hpp"
#include "shader_depth_policy.hpp"
#include "shader_sampler_binding.hpp"

// Immutable D3D object facts only. None of these facts authorize an effect,
// identify a lens component, or establish current material/projection/visibility.
namespace bf2oe_static_facts {
struct ShaderFacts { bool known=false,legacyK1=false,position78=false; };
struct DeclarationFacts { bool known=false,packed24=false; };
// known means a complete bytecode read was classified. clipDepth=false includes
// an explicit oDepth write AND any body without a conservative clip-depth proof;
// it never means "proved to write depth". Failed/incomplete reads stay unknown.
struct PixelFacts { bool known=false,clipDepth=false;bf2oe_shader_sampler::Resolution diffuseSampler{}; };
struct Counters { uint64_t shaderHits=0,shaderMisses=0,declarationHits=0,declarationMisses=0,apiFailures=0,prewarmAttempts=0,
    pixelHits=0,pixelMisses=0,pixelApiFailures=0,pixelCurrentHits=0,pixelCurrentMisses=0,prewarmOrdinalSkips=0,markerSamplerColdReads=0,markerSamplerBudgetSkips=0; };
inline uint32_t crc(const unsigned char* p,size_t n){
    uint32_t value=~uint32_t(0);
    for(size_t i=0;i<n;++i){value^=p[i];for(unsigned b=0;b<8;++b)value=(value>>1)^((value&1)?0xedb88320u:0);}
    return value^~uint32_t(0);
}
class Context {
    template<class T,class F> struct Entry { T* object=nullptr; F facts{}; };
    std::array<Entry<IDirect3DVertexShader9,ShaderFacts>,16> shaders_{};
    std::array<Entry<IDirect3DVertexDeclaration9,DeclarationFacts>,16> declarations_{};
    std::array<Entry<IDirect3DPixelShader9,PixelFacts>,16> pixels_{};
    size_t nextShader_=0,nextDeclaration_=0,nextPixel_=0;
    uint64_t warmFrame_=0;unsigned warmThisFrame_=0,warmInWindow_=0;uint32_t warmWindow_=0;bool hasWarmFrame_=false,hasWarmWindow_=false;
    unsigned warmSeen_=0,warmNextOrdinal_=0;
    uint64_t markerFrame_=0;uint32_t markerWindow_=0;unsigned markerInFrame_=0,markerInWindow_=0;bool hasMarkerFrame_=false,hasMarkerWindow_=false;
public:
    Counters counters{};
    Context()=default;
    Context(const Context&)=delete;Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void reset_all(){
        for(auto& e:shaders_){if(e.object)e.object->Release();e={};}
        for(auto& e:declarations_){if(e.object)e.object->Release();e={};}
        for(auto& e:pixels_){if(e.object)e.object->Release();e={};}
        nextShader_=nextDeclaration_=nextPixel_=0;warmThisFrame_=warmInWindow_=0;hasWarmFrame_=hasWarmWindow_=false;
        warmSeen_=warmNextOrdinal_=0;
        markerInFrame_=markerInWindow_=0;hasMarkerFrame_=hasMarkerWindow_=false;
    }
    // Call only after the existing HIP material/draw filters, before GetShader
    // or GetDeclaration. Count every eligible draw, even when the work budget is
    // spent. Rotate the next selected ordinal across frames; an early repeated
    // object cannot monopolize the first two positions forever. No COM query is
    // needed for skipped ordinals. Cache hits still consume the query budget:
    // the current object is not known before the bounded Get* call.
    bool allow_prewarm(uint64_t frame,uint32_t nowMs){
        if(!hasWarmFrame_||warmFrame_!=frame){
            if(warmSeen_)warmNextOrdinal_%=warmSeen_;
            else warmNextOrdinal_=0;
            hasWarmFrame_=true;warmFrame_=frame;warmThisFrame_=0;warmSeen_=0;
        }
        const unsigned ordinal=warmSeen_;
        if(warmSeen_!=~0u)++warmSeen_;
        if(!hasWarmWindow_||uint32_t(nowMs-warmWindow_)>=1000u){hasWarmWindow_=true;warmWindow_=nowMs;warmInWindow_=0;}
        if(warmThisFrame_>=2||warmInWindow_>=8)return false;
        if(ordinal!=warmNextOrdinal_){++counters.prewarmOrdinalSkips;return false;}
        warmNextOrdinal_=ordinal==~0u?0:ordinal+1;
        ++warmThisFrame_;++warmInWindow_;++counters.prewarmAttempts;return true;
    }
    ShaderFacts shader(IDirect3DVertexShader9* object){
        if(!object)return {};
        for(const auto& e:shaders_)if(e.object==object){++counters.shaderHits;return e.facts;}
        ++counters.shaderMisses;
        UINT bytes=0;if(FAILED(object->GetFunction(nullptr,&bytes))){++counters.apiFailures;return {};}
        ShaderFacts facts;facts.known=true;
        if(bytes>=8&&bytes%4==0&&bytes<=65536){
            std::vector<DWORD> code(bytes/4);const UINT expected=bytes;
            if(FAILED(object->GetFunction(code.data(),&bytes))||bytes!=expected){++counters.apiFailures;return {};}
            facts.legacyK1=bytes==2788&&crc(reinterpret_cast<const unsigned char*>(code.data()),bytes)==0xee6bce0e;
            facts.position78=bf2oe_capture_projection::position_uses_78_81(code.data(),code.size());
        }
        auto& e=shaders_[nextShader_];object->AddRef();if(e.object)e.object->Release();e={object,facts};
        nextShader_=(nextShader_+1)%shaders_.size();return facts;
    }
    DeclarationFacts declaration(IDirect3DVertexDeclaration9* object){
        if(!object)return {};
        for(const auto& e:declarations_)if(e.object==object){++counters.declarationHits;return e.facts;}
        ++counters.declarationMisses;
        UINT count=0;if(FAILED(object->GetDeclaration(nullptr,&count))){++counters.apiFailures;return {};}
        DeclarationFacts facts;facts.known=true;
        if(count==6){
            D3DVERTEXELEMENT9 got[6]{};
            const D3DVERTEXELEMENT9 expected[]={{0,0,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_DEC3N,0,D3DDECLUSAGE_NORMAL,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,16,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_TEXCOORD,0},{0,20,D3DDECLTYPE_DEC3N,0,D3DDECLUSAGE_TANGENT,0},D3DDECL_END()};
            if(FAILED(object->GetDeclaration(got,&count))||count!=6){++counters.apiFailures;return {};}
            facts.packed24=std::memcmp(got,expected,sizeof(got))==0;
        }
        auto& e=declarations_[nextDeclaration_];object->AddRef();if(e.object)e.object->Release();e={object,facts};
        nextDeclaration_=(nextDeclaration_+1)%declarations_.size();return facts;
    }
    PixelFacts pixel_shader(IDirect3DPixelShader9* object){
        if(!object)return {};
        for(const auto& e:pixels_)if(e.object==object){++counters.pixelHits;return e.facts;}
        ++counters.pixelMisses;
        UINT bytes=0;
        if(FAILED(object->GetFunction(nullptr,&bytes))){++counters.apiFailures;++counters.pixelApiFailures;return {};}
        // Match the pre-existing ADS helper's accepted byte-count range.
        if(bytes<8||bytes%4||bytes>1048576)return {};
        const UINT expected=bytes;std::vector<DWORD> code(bytes/4);
        if(FAILED(object->GetFunction(code.data(),&bytes))||bytes!=expected){++counters.apiFailures;++counters.pixelApiFailures;return {};}
        const PixelFacts facts{true,bf2oe_shader_depth::uses_clip_depth(code.data(),code.size()),bf2oe_shader_sampler::resolve(code.data(),code.size())};
        auto& e=pixels_[nextPixel_];object->AddRef();if(e.object)e.object->Release();e={object,facts};
        nextPixel_=(nextPixel_+1)%pixels_.size();return facts;
    }
    // Cache hits do not consume the cold-read budget. Failed/unknown metadata
    // stays negative in the same COM-pinned cache after a complete bytecode read.
    PixelFacts marker_pixel_shader(IDirect3DPixelShader9* object,uint64_t frame,uint32_t nowMs){
        if(!object)return {};
        for(const auto& e:pixels_)if(e.object==object){++counters.pixelHits;return e.facts;}
        if(!hasMarkerFrame_||markerFrame_!=frame){hasMarkerFrame_=true;markerFrame_=frame;markerInFrame_=0;}
        if(!hasMarkerWindow_||uint32_t(nowMs-markerWindow_)>=1000u){hasMarkerWindow_=true;markerWindow_=nowMs;markerInWindow_=0;}
        if(markerInFrame_>=2||markerInWindow_>=8){++counters.markerSamplerBudgetSkips;PixelFacts facts;facts.diffuseSampler.reason=bf2oe_shader_sampler::Reason::Budget;return facts;}
        ++markerInFrame_;++markerInWindow_;++counters.markerSamplerColdReads;
        return pixel_shader(object);
    }
    bool current_uses_clip_depth(IDirect3DDevice9* device){
        if(!device)return false;
        IDirect3DPixelShader9* shader=nullptr;
        if(FAILED(device->GetPixelShader(&shader))||!shader){++counters.apiFailures;++counters.pixelApiFailures;return false;}
        struct Lease{IDirect3DPixelShader9* value;~Lease(){value->Release();}}lease{shader};
        const uint64_t beforeHits=counters.pixelHits,beforeMisses=counters.pixelMisses;
        const PixelFacts facts=pixel_shader(shader);
        if(counters.pixelHits!=beforeHits)++counters.pixelCurrentHits;
        if(counters.pixelMisses!=beforeMisses)++counters.pixelCurrentMisses;
        return facts.known&&facts.clipDepth;
    }
};
} // namespace bf2oe_static_facts
