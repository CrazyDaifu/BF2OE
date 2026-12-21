#pragma once
#include <atomic>
#include "../hud_runtime_monitor.hpp"
#include "admission.hpp"
#include "shader_cache.hpp"
#include "applied_position_probe.hpp"
#include "protection_receipt.hpp"
namespace hudapply {
enum class Disposition { NativeFallback, Submitted, RestorationFailed, Busy };
struct Outcome {
    Disposition disposition=Disposition::NativeFallback;
    HRESULT draw=E_FAIL,restore=S_OK; bool submitted=false,applied=false;
    ProtectionReason protection=ProtectionReason::Count;
    uintptr_t primaryTarget=0;
    const char* reason="disabled";
    // Diagnostic-only static stage label; never stores an exception pointer.
    const char* setupStage="not-started";
};
enum class StopStatus { Busy, Drained };
class Manager {
    std::atomic<bool> gate_{false},stop_{false},ack_{false},enabled_{false};
    std::atomic<unsigned> live_{0};
    std::atomic<bool> quarantined_{false};
    uintptr_t owner_=0;
    hudmon::ManagerStats monitorStats_{};
    ShaderCache shaders_;
    IDirect3DDevice9* device_=nullptr; // borrowed from shaders_'s owning reference
    IDirect3DVertexShader9* savedOriginal_=nullptr;
    unsigned slot_=0; hudp0::Matrix saved_{};
    bool shaderTouched_=false,constantsTouched_=false,disabled_=false;
    unsigned long long builds_=0,hits_=0;
    bool enter(uintptr_t thread) noexcept {
        bool expected=false;if(!thread||!gate_.compare_exchange_strong(expected,true))return false;
        if(owner_ && owner_!=thread){gate_.store(false);return false;}
        if(!owner_)owner_=thread;
        return true;
    }
    void leave()noexcept{gate_.store(false);}
    void clear()noexcept {
        shaders_.clear();device_=nullptr;slot_=0;
        live_.store(0);
    }
    static bool knownLost(HRESULT hr)noexcept{return hr==D3DERR_DEVICELOST||hr==D3DERR_DEVICENOTRESET;}
    HRESULT observeCooperative(IDirect3DDevice9* device)noexcept {
        const HRESULT hr=device?device->TestCooperativeLevel():E_FAIL;
        monitorStats_.deviceResult(hr==D3D_OK,knownLost(hr),static_cast<uint32_t>(hr));return hr;
    }
    void releaseLost()noexcept {
        // Lost/failed Reset permits Release but not Get/Set shader state.
        // Device state must be rebuilt by native Reset; no restoration attempt.
        if(savedOriginal_)savedOriginal_->Release();
        savedOriginal_=nullptr;shaderTouched_=constantsTouched_=false;clear();
    }
    HRESULT restore(HRESULT* deviceResult=nullptr,bool retainOriginal=false)noexcept {
        if(device_){const HRESULT hr=observeCooperative(device_);if(deviceResult)*deviceResult=hr;if(hr!=D3D_OK){if(knownLost(hr)){releaseLost();return S_OK;}quarantine();return FAILED(hr)?hr:E_FAIL;}}
        HRESULT a=S_OK,b=S_OK;
        if(constantsTouched_)a=device_->SetVertexShaderConstantF(slot_,saved_[0].data(),4);
        if(shaderTouched_)b=device_->SetVertexShader(savedOriginal_);
        if(SUCCEEDED(a))constantsTouched_=false;
        if(SUCCEEDED(b))shaderTouched_=false;
        if(!retainOriginal&&!shaderTouched_&&!constantsTouched_&&savedOriginal_){savedOriginal_->Release();savedOriginal_=nullptr;}
        return FAILED(a)?a:b;
    }
    void bindCorrection(IDirect3DDevice9* device,IDirect3DVertexShader9* clone,
                        const hudp0::Matrix& rows,Outcome& out) {
        shaderTouched_=true;
        out.setupStage="bind-shader";
        if(FAILED(device->SetVertexShader(clone)))throw hudp0::Error("bind_shader");
        constantsTouched_=true;
        out.setupStage="bind-constants";
        if(FAILED(device->SetVertexShaderConstantF(slot_,rows[0].data(),4)))throw hudp0::Error("bind_constants");
    }
public:
    explicit Manager(bool correctiveTestRequested=false)noexcept:enabled_(correctiveTestRequested){}
    Manager(const Manager&)=delete;Manager& operator=(const Manager&)=delete;
    // Deliberately NO COM cleanup in destruction. Must have process lifetime;
    // explicit render-thread drain before host teardown, never hot-unload.
    ~Manager()=default;
    // Owning callback gate must be held when consulting non-atomic scope state.
    bool nativeFallbackSafe()const noexcept{return !quarantined_.load()&&!shaderTouched_&&!constantsTouched_;}
    void quarantine()noexcept{if(!quarantined_.exchange(true))++monitorStats_.quarantines;monitorStats_.fault(hudmon::Reason::Quarantined);enabled_.store(false);}
    const hudmon::ManagerStats& monitorStats()const noexcept{return monitorStats_;} // owner thread only
    bool isQuarantined()const noexcept{return quarantined_.load();}
    unsigned cacheLive()const noexcept{return live_.load();} // 0..8; device-only ownership also reports 1
    unsigned long long builds()const noexcept{return builds_;} // render-thread only
    unsigned long long hits()const noexcept{return hits_;}
    StopStatus requestStop()noexcept {
        stop_.store(true);enabled_.store(false);
        return ack_.load()?StopStatus::Drained:StopStatus::Busy;
    }
    // Must remain installed while Stop is Busy. No spin/wait, one bounded attempt
    // per owning render callback. May also drain before Reset/device loss.
    StopStatus serviceStop(uintptr_t thread)noexcept {
        if(quarantined_.load()||!stop_.load()||!enter(thread))return StopStatus::Busy;
        if(device_){const HRESULT hr=observeCooperative(device_);if(hr!=D3D_OK){if(knownLost(hr)){releaseLost();ack_.store(true);leave();return StopStatus::Drained;}quarantine();leave();return StopStatus::Busy;}}
        if(FAILED(restore())){leave();return StopStatus::Busy;}
        clear();ack_.store(true);leave();return StopStatus::Drained;
    }
    // No draw here; Reset caller must check false and not revoke/unhook.
    bool beforeReset(uintptr_t thread)noexcept {
        if(quarantined_.load()||!enter(thread))return false;
        ++monitorStats_.beforeResetCalls; // owner pre-Reset drain, NOT Reset success
        if(device_){const HRESULT hr=observeCooperative(device_);if(hr!=D3D_OK){if(knownLost(hr)){releaseLost();++monitorStats_.beforeResetDrained;leave();return true;}quarantine();leave();return false;}}
        bool ok=SUCCEEDED(restore());if(ok){clear();++monitorStats_.beforeResetDrained;}leave();return ok;
    }
    // Host calls BEFORE any state getters in the live evidence collector.
    // No Get/Set state is allowed after TestCooperativeLevel reports non-OK.
    bool deviceReady(uintptr_t thread,IDirect3DDevice9* device)noexcept {
        if(quarantined_.load()||!enter(thread))return false;
        const HRESULT hr=device?observeCooperative(device):E_FAIL;
        bool ready=hr==D3D_OK;
        if(!ready){if(knownLost(hr)){if(!device_||device_==device)releaseLost();}else quarantine();}
        leave();return ready;
    }
    // Caller just established readiness through deviceReady() in this same
    // owning callback. Only immutable program data is reused; no draw authority.
    ShaderCache::Observation inspectShader(uintptr_t thread,IDirect3DDevice9* device)noexcept {
        ShaderCache::Observation observation;
        if(quarantined_.load()||!enter(thread))return observation;
        IDirect3DVertexShader9* current=nullptr;
        try {
            if(stop_.load()||disabled_||!nativeFallbackSafe())throw hudp0::Error("inspection_unavailable");
            if(device_!=device)clear();
            if(!device||FAILED(device->GetVertexShader(&current))||!current)throw hudp0::Error("shader_capture_unavailable");
            observation=shaders_.inspect(device,current);
        }catch(...){hud_batch_shader::diagnosticError(nullptr,&observation.diagnostic,"shader_capture_unavailable");}
        device_=shaders_.device();live_.store(shaders_.residentCount());
        if(current)current->Release();
        leave();return observation;
    }
    Outcome draw(uintptr_t thread,IDirect3DDevice9* device,D3DPRIMITIVETYPE type,
                 UINT start,UINT count,Admission& admission,PositionProbe* probe=nullptr)noexcept {
        Outcome out;
        if(probe)probe->clearInspection();
        if(quarantined_.load()){out.disposition=Disposition::RestorationFailed;out.reason="driver_fault_quarantined";return out;}
        if(!enter(thread)){out.disposition=Disposition::Busy;out.reason="callback_gate_or_thread";return out;}
        if(device){const HRESULT hr=observeCooperative(device);if(hr!=D3D_OK){
            admission.consumed_=true;
            if(knownLost(hr)){if(!device_||device_==device)releaseLost();}
            else {quarantine();out.disposition=Disposition::RestorationFailed;out.restore=FAILED(hr)?hr:E_FAIL;}
            out.reason="device_not_ready";leave();return out;
        }}
        // Stop-request observer services drain without consuming/reusing authority.
        if(stop_.load()) {
            admission.consumed_=true;
            out.restore=restore();if(SUCCEEDED(out.restore)){clear();ack_.store(true);out.reason="stopped";}
            else {out.disposition=Disposition::RestorationFailed;out.reason="stop_restore_failed";}
            leave();return out;
        }
        if(disabled_){admission.consumed_=true;out.disposition=Disposition::RestorationFailed;out.reason="disabled_after_restore_fault";leave();return out;}
        // Never retain old-device COM identities on a new-device callback,
        // including an unadmitted draw. Dirty state above must be repaired first.
        if(device_!=device)clear();
        if(!enabled_.load()){admission.consumed_=true;leave();return out;}
        const bool admitted=admission.valid()&&admission.device_==device&&admission.type_==unsigned(type)&&
            admission.start_==start&&admission.count_==count;
        admission.consumed_=true;
        if(!admitted){out.reason="certificate_or_tuple_rejected";leave();return out;}
        // Fresh post-Commit policy receipt. It is not cached with shader identity.
        out.setupStage="protection";
        const auto protection=captureProtection(device);out.protection=protection.reason;
        if(protection.admitted)out.primaryTarget=protection.primaryTarget;
        if(!protection.admitted){
            out.reason="protection_receipt_rejected";
            if(protection.reason==ProtectionReason::DriverFault){quarantine();out.disposition=Disposition::RestorationFailed;out.restore=E_FAIL;}
            else if(protection.reason==ProtectionReason::DeviceNotReady){
                const HRESULT hr=observeCooperative(device);
                if(knownLost(hr)){if(!device_||device_==device)releaseLost();}
                else if(hr!=D3D_OK){quarantine();out.disposition=Disposition::RestorationFailed;out.restore=FAILED(hr)?hr:E_FAIL;}
            }
            leave();return out;
        }
        IDirect3DVertexShader9* current=nullptr;
        const bool splitCover=admission.coverFirstThenNative_;
        const auto& mixed=admission.mixedHud_;
        HRESULT intermediateRestore=S_OK;
        try {
            out.setupStage="validate-draw";
            if(!device||type!=D3DPT_TRIANGLELIST||!count)throw hudp0::Error("nonordinary_draw");
            if(splitCover&&(admission.kind_!=Kind::WeaponGuiQuad||count!=4||start>UINT32_MAX-12))
                throw hudp0::Error("invalid_cover_split");
            if(mixed.count&&(splitCover||admission.kind_!=Kind::GeneralGuiQuad||
               count>UINT32_MAX/3||start>UINT32_MAX-count*3||!mixed.valid(count*3)))
                throw hudp0::Error("invalid_mixed_hud_draw");
            out.setupStage="validate-rows";
            for(const auto& row:admission.rows_)for(float v:row)if(!std::isfinite(v))throw hudp0::Error("nonfinite_rows");
            if(admission.rows_[3]!=hudp0::Vec4{0,0,0,1})throw hudp0::Error("nonaffine_rows");
            // Admit actual readable state, not a creation-flag whitelist.
            // Protection, declaration, shader and constant getters all remain
            // mandatory; no state is touched before their successful receipts.
            out.setupStage="declaration";
            if(!hudp0::standardDeclaration(device))throw hudp0::Error("declaration");
            out.setupStage="get-vertex-shader";
            if(FAILED(device->GetVertexShader(&current))||!current)throw hudp0::Error("shader");
            out.setupStage="inspect-shader";
            auto program=shaders_.inspect(device,current);device_=shaders_.device();live_.store(shaders_.residentCount());
            if(probe&&program.entry&&program.entry->original==current&&program.captured){
                probe->inspected(program.entry->words,current);
                if(program.capsOk)probe->inspectedState(device,program.nativeCaps);
            }
            if(!program.entry||!program.inspection.accepted)throw hudp0::Error("shader_structure");
            bool created=false;
            const auto mode=admission.kind_==Kind::WeaponGuiQuad?PositionRewriteMode::WeaponGuiPreserveYzw:
                admission.kind_==Kind::FullCanvas||admission.kind_==Kind::OverscanCanvas?
                PositionRewriteMode::CanonicalAll:PositionRewriteMode::PreserveYzw;
            out.setupStage="ensure-clone";
            if(!shaders_.ensureClone(*program.entry,created,mode))throw hudp0::Error("create_shader");
            auto* clone=program.entry->shader(mode);
            if(created)++builds_;else ++hits_;
            slot_=program.entry->constantBase;
            out.setupStage="snapshot-constants";
            if(FAILED(device->GetVertexShaderConstantF(slot_,saved_[0].data(),4)))throw hudp0::Error("constant_snapshot");
            out.setupStage="capture-before";
            if(probe)probe->before(device,current,clone,slot_,admission.rows_,program.nativeCaps);
            savedOriginal_=current;current=nullptr;
            bindCorrection(device,clone,admission.rows_,out);
            out.setupStage="capture-after";
            if(probe)probe->afterBinding(device);
            if(!mixed.count){
                out.submitted=true;out.applied=true;out.disposition=Disposition::Submitted;
                out.setupStage="draw";
                out.draw=device->DrawPrimitive(type,start,splitCover?2u:count);
                out.reason=FAILED(out.draw)?"draw_failed":"ok";
            }else{
                bool corrected=true;
                for(unsigned i=0;i<mixed.count;++i){
                    const auto& run=mixed.runs[i];
                    if(run.corrected!=corrected){
                        HRESULT cooperative=D3D_OK;
                        if(run.corrected){
                            cooperative=observeCooperative(device);
                            if(cooperative!=D3D_OK){
                                if(knownLost(cooperative))releaseLost();else quarantine();
                            }else bindCorrection(device,clone,admission.rows_,out);
                        }else{
                            out.setupStage="restore-between-ranges";
                            intermediateRestore=restore(&cooperative,true);
                        }
                        if(FAILED(intermediateRestore)||cooperative!=D3D_OK||device_!=device){
                            out.draw=FAILED(intermediateRestore)?intermediateRestore:FAILED(cooperative)?cooperative:E_FAIL;
                            out.reason=FAILED(intermediateRestore)?"restore_failed":"range_device_unavailable";
                            break;
                        }
                        corrected=run.corrected;
                    }
                    // Set before invocation. Once any range submits, replaying
                    // the original batch would draw its prefix twice.
                    out.submitted=true;out.applied=out.applied||corrected;out.disposition=Disposition::Submitted;
                    out.setupStage=corrected?"corrected-range":"native-range";
                    out.draw=device->DrawPrimitive(type,start+run.first,run.vertices/3);
                    out.reason=FAILED(out.draw)?"draw_failed":"ok";
                    if(FAILED(out.draw))break;
                }
            }
        }catch(...){out.draw=E_FAIL;out.reason="setup_failed";device_=shaders_.device();live_.store(shaders_.residentCount());}
        HRESULT restoredDevice=D3D_OK;
        out.restore=restore(&restoredDevice);
        if(SUCCEEDED(out.restore)&&FAILED(intermediateRestore))out.restore=intermediateRestore;
        if(FAILED(out.restore)){disabled_=true;enabled_.store(false);out.disposition=Disposition::RestorationFailed;out.reason="restore_failed";}
        if(splitCover&&out.submitted&&SUCCEEDED(out.draw)&&SUCCEEDED(out.restore)){
            if(device_!=device){
                out.draw=FAILED(restoredDevice)?restoredDevice:E_FAIL;
                out.reason="remainder_device_unavailable";
            }else{
                out.setupStage="native-remainder";
                out.draw=device->DrawPrimitive(type,start+6,2);
                out.reason=FAILED(out.draw)?"remainder_draw_failed":"ok";
            }
        }
        if(current)current->Release();
        leave();return out;
    }
};
} // namespace hudapply
