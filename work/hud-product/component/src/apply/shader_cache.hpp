#pragma once
#include "position_rewrite.hpp"
#include "../batch_shader_capture.hpp"
#include <d3d9.h>
namespace hudapply {
// Immutable D3D shader identities, held by AddRef. This cache owns programs,
// never a draw's provenance, target, geometry, constants or protection receipt.
class ShaderCache {
public:
    static constexpr unsigned Capacity=8;
    struct Entry {
        IDirect3DVertexShader9* original=nullptr;
        IDirect3DVertexShader9* clone=nullptr;
        IDirect3DVertexShader9* preservedClone=nullptr;
        IDirect3DVertexShader9* weaponPreservedClone=nullptr;
        std::vector<hudp0::Word> words;
        hud_batch_shader::Result inspection;
        hud_batch_shader::Diagnostic diagnostic;
        hudp0::Caps caps{0,0,0};
        unsigned constantBase=0,age=0;
        bool captured=false,oversize=false,snapshotLogged=false,snapshotStored=false,capsOk=false;
        bool preserveRejected=false;
        IDirect3DVertexShader9* shader(PositionRewriteMode mode)const noexcept {
            return mode==PositionRewriteMode::WeaponGuiPreserveYzw?weaponPreservedClone:
                mode==PositionRewriteMode::PreserveYzw?preservedClone:clone;
        }
    };
    struct Observation {
        Entry* entry=nullptr;
        hud_batch_shader::Result inspection;
        hud_batch_shader::Diagnostic diagnostic;
        hudp0::Caps caps{0,0,0};
        D3DCAPS9 nativeCaps{};
        bool captured=false,oversize=false,capsOk=false,hit=false;
    };
private:
    IDirect3DDevice9* device_=nullptr;
    D3DCAPS9 nativeCaps_{};
    hudp0::Caps caps_{0,0,0};
    bool capsRead_=false,capsOk_=false;
    Entry entries_[Capacity];
    unsigned size_=0;
    static void release(Entry& e) {
        if(e.clone)e.clone->Release();
        if(e.preservedClone)e.preservedClone->Release();
        if(e.weaponPreservedClone)e.weaponPreservedClone->Release();
        if(e.original)e.original->Release();
        e=Entry{};
    }
    void touch(Entry& selected,unsigned oldAge) {
        for(auto& e:entries_)if(e.original && &e!=&selected && e.age<oldAge)++e.age;
        selected.age=0;
    }
    Observation result(Entry& e,bool hit) {
        Observation r;r.entry=&e;r.inspection=e.inspection;r.diagnostic=e.diagnostic;
        r.caps=e.caps;r.nativeCaps=nativeCaps_;r.capsOk=e.capsOk;
        r.captured=e.captured;r.oversize=e.oversize;r.hit=hit;return r;
    }
public:
    // The owning Manager explicitly clears on Stop/lost/device change. Never
    // release COM objects from a process/static destructor or a foreign thread.
    ~ShaderCache()=default;
    IDirect3DDevice9* device()const noexcept{return device_;}
    unsigned size()const noexcept{return size_;}
    // Failed program acquisition can still retain the queried device/caps.
    // Transactional clean/drain checks must include that owning reference.
    unsigned residentCount()const noexcept{return size_?size_:(device_?1u:0u);}
    void clear() {
        for(auto& e:entries_)release(e);
        if(device_)device_->Release();
        device_=nullptr;size_=0;capsRead_=capsOk_=false;caps_=hudp0::Caps{0,0,0};nativeCaps_=D3DCAPS9{};
    }
    // Caller owns a current-VS reference and has already established a ready
    // device on the serialized render callback. Transient getter failures are
    // not inserted: later draws may retry them.
    Observation inspect(IDirect3DDevice9* device,IDirect3DVertexShader9* original) {
        Observation failed;
        if(!device||!original)return failed;
        if(device_!=device){clear();device_=device;device_->AddRef();}
        if(!capsRead_){
            if(FAILED(device_->GetDeviceCaps(&nativeCaps_))){
                failed.inspection.reason=hud_batch_shader::UnsupportedCaps;
                hud_batch_shader::diagnosticError(nullptr,&failed.diagnostic,"caps_query_failed");return failed;
            }
            capsRead_=true;caps_.constants=nativeCaps_.MaxVertexShaderConst<256?nativeCaps_.MaxVertexShaderConst:256;
            const bool vs3=nativeCaps_.VertexShaderVersion>=D3DVS_VERSION(3,0);
            caps_.temps=vs3?32u:12u;caps_.slots=vs3?(nativeCaps_.MaxVertexShader30InstructionSlots<32768?nativeCaps_.MaxVertexShader30InstructionSlots:32768):128u;
            capsOk_=nativeCaps_.VertexShaderVersion>=D3DVS_VERSION(1,1)&&caps_.constants&&caps_.slots;
        }
        for(auto& e:entries_)if(e.original==original){const unsigned age=e.age;touch(e,age);return result(e,true);}
        UINT bytes=0;
        if(FAILED(original->GetFunction(nullptr,&bytes)))return failed;
        const bool oversize=bytes>hud_shader_log::MaxWords*sizeof(hudp0::Word);
        if(!bytes||bytes%sizeof(hudp0::Word))return failed;
        std::vector<hudp0::Word> words;
        if(!oversize){
            words.resize(bytes/sizeof(hudp0::Word));UINT got=bytes;
            if(FAILED(original->GetFunction(words.data(),&got))||got!=bytes)return failed;
        }
        const auto limits=words.empty()?caps_:hudp0::profileCaps(words[0],caps_);
        const bool profileSupported=capsOk_&&(words.empty()||words[0]<=nativeCaps_.VertexShaderVersion);
        hud_batch_shader::Diagnostic diagnostic;
        hud_batch_shader::beginDiagnostic(words.empty()?nullptr:words.data(),static_cast<uint32_t>(words.size()),limits,&diagnostic);
        hud_batch_shader::Result inspection;
        if(!profileSupported){inspection.reason=hud_batch_shader::UnsupportedCaps;
            hud_batch_shader::diagnosticError(words.empty()?nullptr:words.data(),&diagnostic,
                !capsOk_?"caps_limits_unsupported":"caps_shader_model_unsupported");}
        else if(oversize)hud_batch_shader::diagnosticError(nullptr,&diagnostic,"invalid_capture");
        else inspection=hud_batch_shader::inspect(words.data(),static_cast<uint32_t>(words.size()),limits,&diagnostic);
        Entry* selected=nullptr;
        for(auto& e:entries_)if(!e.original){selected=&e;break;}
        if(!selected){selected=&entries_[0];for(auto& e:entries_)if(e.age>selected->age)selected=&e;release(*selected);}
        else ++size_;
        selected->original=original;original->AddRef();selected->words=std::move(words);
        selected->inspection=inspection;selected->diagnostic=diagnostic;
        selected->caps=limits;selected->capsOk=profileSupported;
        selected->captured=!oversize;selected->oversize=oversize;touch(*selected,Capacity);
        return result(*selected,false);
    }
    // Shader creation is delayed until the current draw is independently
    // admitted. A transient CreateVertexShader failure remains retryable.
    bool ensureClone(Entry& e,bool& created,PositionRewriteMode mode=PositionRewriteMode::CanonicalAll) {
        created=false;auto& clone=mode==PositionRewriteMode::WeaponGuiPreserveYzw?e.weaponPreservedClone:
            mode==PositionRewriteMode::PreserveYzw?e.preservedClone:e.clone;
        if(clone)return true;
        if(!device_||!e.original||!e.inspection.accepted)return false;
        if(mode==PositionRewriteMode::PreserveYzw&&e.preserveRejected)return false;
        Rewrite rewritten;
        try{rewritten=rewritePosition(e.words,e.caps,mode);}
        catch(const hudp0::Error& error){
            if(mode==PositionRewriteMode::PreserveYzw&&std::string(error.what())=="x_mapping_not_proven"){
                e.preserveRejected=true;return false;
            }
            throw;
        }
        IDirect3DVertexShader9* made=nullptr;
        const HRESULT hr=device_->CreateVertexShader(reinterpret_cast<const DWORD*>(rewritten.words.data()),&made);
        if(FAILED(hr)||!made){if(made)made->Release();return false;}
        clone=made;e.constantBase=rewritten.constantBase;created=true;return true;
    }
};
} // namespace hudapply
