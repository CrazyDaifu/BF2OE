#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <optional>
#define _WIN32_WINNT 0x0601
#include "texture_marker_priority.hpp"
#include "lens_mvp.hpp"
#include "lens_core.hpp"
#include "coverage.hpp"
#include "visible_coverage.hpp"
#include "live_mask_capture.hpp"
#include "live_mask_bounds.hpp"
#include "static_draw_facts.hpp"
#include "fov_diagnostic_protocol.hpp"
#include "occlusion_region.hpp"
#include "shader_depth_policy.hpp"
#include "masked_zoom.hpp"
#include "ads_reticle_clip.hpp"
#include "hud_reticle_scope.hpp"
#include "region_scale.hpp"
#include "mcx_optic_protocol.hpp"
#include "display_settings_protocol.hpp"
#include "lens_effect_policy.hpp"
#include "world_thermal_mask.hpp"
#include "underwater_postprocess.hpp"
#include "swim_postprocess_boundary.hpp"
#include "shaderredux_stage_provider.hpp"
#include "shaderredux_world_clear.hpp"
#include "swim_entry_geometry_boundary.hpp"
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <new>
#include <cstring>
#include <cstdio>
#include <string>
#include "R6BridgeX86.h"
#include "r6_material_install.hpp"

struct Factory;struct Device;struct Swap;
static HMODULE selfModule,mainModule,attachedRenderer;
static std::mutex installMutex,logMutex;
using Create9=IDirect3D9*(WINAPI*)(UINT);
using Create9Ex=HRESULT(WINAPI*)(UINT,IDirect3D9Ex**);
static Create9 originalCreate9;
static Create9Ex originalCreate9Ex;
static bool published,installationComplete;
static DWORD installationError;
static std::atomic<bf2oe_lens_mvp::AdsActive> adsActiveCallback{nullptr};
static std::atomic<bf2oe_fov_probe::Read> fovReadCallback{nullptr};
static std::atomic<bf2oe_lens_mvp::EffectControl> effectControlCallback{nullptr};
static std::atomic<bf2oe_swim_scene::Read> swimSceneCallback{nullptr};
static std::atomic<bool> shaderReduxSwimRegistered{false};
static std::atomic<bool> preHudPostprocessRegistered{false};
static std::atomic<bool> fullScreenThermalWaitReported{false};
static std::atomic<bool> shaderReduxWorldRegistered{false};
static std::atomic<bf2oe_swim_entry::Read> swimEntryCallback{nullptr};
static std::atomic<bool> swimEntryDrawReported{false},swimEntryRejectReported{false};
static thread_local Device* primarySceneDevice=nullptr;
static float configuredRatio=1.5f,configuredMinimum=1.6f;
static DWORD configuredPreserveLensDetails=1;
static DWORD configuredEffects=bf2oe_lens_effect::Magnification;
static bool configuredWeaponEffects=false;
static bool configuredDebugHotkeys=false;
static bf2oe_lens_thermal::Style configuredThermalStyle;
static bool configuredThermalEnemyOnly=false;
static bool reticleScopeInstalled=false;
static bool thermal_available(){return (configuredEffects&bf2oe_lens_effect::Thermal)!=0;}
static bool world_mask_available(){return (configuredEffects&bf2oe_lens_effect::PostProcessing)!=0;}
static std::int32_t configuredRegionScalePercent=0;
struct Totals{std::atomic<unsigned long>factories{0},devices{0},liveFactories{0},liveDevices{0},liveSwaps{0},resets{0},nativeDraws{0},replacementDraws{0};};
static Totals totals;
static bool log_directory(const std::wstring& path,DWORD& error) {
    DWORD attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES){
        error=GetLastError();
        if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)return false;
        if(!CreateDirectoryW(path.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS){error=GetLastError();return false;}
        attributes=GetFileAttributesW(path.c_str());
        if(attributes==INVALID_FILE_ATTRIBUTES){error=GetLastError();return false;}
    }
    if(!(attributes&FILE_ATTRIBUTE_DIRECTORY)){error=ERROR_DIRECTORY;return false;}
    error=ERROR_SUCCESS;return true;
}
static bool lens_log_path(HMODULE module,std::wstring& path,DWORD& error,const char*& failureStage) {
    failureStage="main_module_path";
    std::vector<wchar_t> name(32768);
    DWORD length=GetModuleFileNameW(module,name.data(),static_cast<DWORD>(name.size()));
    if(!length||length>=name.size()){error=length?ERROR_FILENAME_EXCED_RANGE:GetLastError();return false;}
    path.assign(name.data(),length);const size_t slash=path.find_last_of(L"\\/");
    if(slash==std::wstring::npos){error=ERROR_BAD_PATHNAME;return false;}path.resize(slash);
    if(path.compare(0,4,L"\\\\?\\")!=0){
        if(path.compare(0,2,L"\\\\")==0)path=L"\\\\?\\UNC\\"+path.substr(2);
        else path=L"\\\\?\\"+path;
    }
    if(path.size()+sizeof(L"\\BF2OE\\logs\\BF2OE.LensMVP.log")/sizeof(wchar_t)>=32768){error=ERROR_FILENAME_EXCED_RANGE;return false;}
    path+=L"\\BF2OE";failureStage="BF2OE_directory";if(!log_directory(path,error))return false;
    path+=L"\\logs";failureStage="logs_directory";if(!log_directory(path,error))return false;
    path+=L"\\BF2OE.LensMVP.log";failureStage="log_file";return true;
}
static void report_failure(const char* stage,DWORD error) noexcept {
    char message[192];_snprintf_s(message,sizeof(message),_TRUNCATE,"BF2OE Lens MVP diagnostic write failed: stage=%s error=%lu\n",stage,error);OutputDebugStringA(message);
}
static void report(const char* stage,HRESULT hr=S_OK,unsigned long long candidates=0,unsigned long long selected=0,unsigned long long replaced=0,unsigned long long adsSkipped=0,unsigned long long adsErrors=0) noexcept {
    try {
        std::lock_guard<std::mutex> lock(logMutex);std::wstring path;DWORD error=0;const char* failureStage=nullptr;
        if(!lens_log_path(mainModule?mainModule:selfModule,path,error,failureStage)){report_failure(failureStage,error);return;}
        HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){report_failure("log_file_open",GetLastError());return;}
        char line[1024];const int count=_snprintf_s(line,sizeof(line),_TRUNCATE,"PID=%lu stage=%s hr=0x%08lx role=N28_D63_MARKER_RECOVERY_DIAGNOSTICS ratio=%.6g threshold=%.6g preserve_lens_details=%lu region_scale_percent=%ld threshold_policy=target_strict_gt candidates=%llu selected=%llu replacements=%llu ads_skipped=%llu ads_errors=%llu\n",GetCurrentProcessId(),stage,static_cast<unsigned long>(hr),configuredRatio,configuredMinimum,configuredPreserveLensDetails,static_cast<long>(configuredRegionScalePercent),candidates,selected,replaced,adsSkipped,adsErrors);
        DWORD written=0;bool okay=false;
        if(count<=0)error=ERROR_INSUFFICIENT_BUFFER;
        else if(!WriteFile(file,line,static_cast<DWORD>(count),&written,nullptr))error=GetLastError();
        else {okay=written==static_cast<DWORD>(count);error=okay?ERROR_SUCCESS:ERROR_WRITE_FAULT;}
        CloseHandle(file);if(!okay)report_failure("log_file_write",error);
    }catch(...){OutputDebugStringA("BF2OE Lens MVP diagnostic write failed");}
}
#include "mcx_world_scene.hpp"
#include "material_candidate.hpp"
#include "auxiliary_device.hpp"
#include "manual_capture.hpp"
#include "performance_capture.hpp"
#include "motion_schedule_capture.hpp"
#include "mark_overlay.hpp"
#include "model_optic_draw.hpp"
#include "lens_summary.hpp"
#include "delegates.hpp"

static bool valid_ads_callback(bf2oe_lens_mvp::AdsActive callback,HMODULE main){
    if(!callback)return false;MEMORY_BASIC_INFORMATION info={};
    if(VirtualQuery(reinterpret_cast<LPCVOID>(callback),&info,sizeof(info))!=sizeof(info)||info.State!=MEM_COMMIT||info.Type!=MEM_IMAGE||info.AllocationBase!=main||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const DWORD access=info.Protect&0xff;return access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
}
#include "sight_render_binding.hpp"
#include "model_optic_view.hpp"
extern "C" bf2oe_ads_sight::Lookup __cdecl BF2OELensMVPAdsSightInitialize(
    HMODULE renderer,HMODULE main,bf2oe_ads_sight::Read read) {
    if(!main||!valid_ads_callback(reinterpret_cast<bf2oe_lens_mvp::AdsActive>(read),main))return nullptr;
    std::lock_guard<std::mutex> guard(installMutex);
    const char* stage=nullptr;
    const auto lookup=bf2oe_sight_render::bind(renderer,read,stage);
    report(lookup?"ads_sight_bound":stage,lookup?S_OK:E_FAIL);
    return lookup;
}
static BOOL ads_query_seh(bf2oe_lens_mvp::AdsActive callback,bool* failed){
    __try {return callback();}
    __except(GetExceptionCode()==0xe06d7363?EXCEPTION_CONTINUE_SEARCH:EXCEPTION_EXECUTE_HANDLER){*failed=true;return FALSE;}
}
static bool ads_query(bool& failed) noexcept {
    auto callback=adsActiveCallback.load();if(!callback){failed=true;return false;}
    try {return ads_query_seh(callback,&failed)!=FALSE;}catch(...){failed=true;return false;}
}

static bool swim_scene_sample(bf2oe_swim_scene::Sample& sample) noexcept {
    const auto read=swimSceneCallback.load();
    if(!read)return false;
    __try {
        if(read(&sample)!=1)return false;
        return sample.size==sizeof(sample)&&sample.session!=0&&
               sample.diveActive<=1&&sample.inWater<=1&&sample.eyeDepthMetres>=-1000.f&&sample.eyeDepthMetres<=1000.f;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
static int fov_query_seh(bf2oe_fov_probe::Read read,bf2oe_fov_probe::Sample* sample,bool* failed){
    __try {return read(sample);}
    __except(GetExceptionCode()==0xe06d7363?EXCEPTION_CONTINUE_SEARCH:EXCEPTION_EXECUTE_HANDLER){*failed=true;return 0;}
}
static bool fov_query(bf2oe_fov_probe::Sample& sample) noexcept {
    auto read=fovReadCallback.load();if(!read)return false;bool failed=false;
    try {return fov_query_seh(read,&sample,&failed)!=0&&!failed&&sample.size==sizeof(sample);}
    catch(...){return false;}
}

static int effect_query_seh(bf2oe_lens_mvp::EffectControl callback,int request,
        uint32_t player,uint32_t actor,uint32_t weapon,bool* failed){
    __try {return callback(request,player,actor,weapon);}
    __except(GetExceptionCode()==0xe06d7363?EXCEPTION_CONTINUE_SEARCH:EXCEPTION_EXECUTE_HANDLER){*failed=true;return 0;}
}
static bool effect_query(int request,const bf2oe_fov_probe::Sample* sample=nullptr) noexcept {
    auto callback=effectControlCallback.load();if(!callback)return false;bool failed=false;
    try {return effect_query_seh(callback,request,sample?sample->player:0,
        sample?sample->actor:0,sample?sample->weapon:0,&failed)==1&&!failed;}
    catch(...){return false;}
}
static unsigned effect_scalar(int request,unsigned value=0,unsigned actor=0,unsigned weapon=0) noexcept {
    auto callback=effectControlCallback.load();if(!callback)return 0;bool failed=false;
    try{const unsigned result=unsigned(effect_query_seh(callback,request,value,actor,weapon,&failed));return failed?0:result;}catch(...){return 0;}
}
static unsigned __cdecl ads_reticle_active() noexcept {
    // Native HUD selection can intentionally reference the hip GUI while the
    // weapon's ADS level stays nonzero (side sights and profile overrides).
    return (configuredEffects&bf2oe_lens_effect::ComponentFlags)?effect_scalar(bf2oe_lens_effect::AdsHudReferenceRequest):0;
}
static unsigned ads_reticle_sight(const bf2oe_fov_probe::Sample& owner) noexcept {
    return effect_scalar(bf2oe_lens_effect::AdsReticleSightRequest,owner.player,owner.actor,owner.weapon);
}
static unsigned weapon_effects(const bf2oe_fov_probe::Sample* sample=nullptr) noexcept {
    using namespace bf2oe_lens_effect;
    if(!configuredWeaponEffects)return configuredEffects;
    auto callback=effectControlCallback.load();if(!callback)return 0;bool failed=false;
    try{
        const unsigned value=unsigned(effect_query_seh(callback,WeaponSettingsRequest,
            sample?sample->player:0,sample?sample->actor:0,sample?sample->weapon:0,&failed));
        return !failed&&(value&~All)==WeaponSettingsTag?value&configuredEffects:0;
    }catch(...){return 0;}
}
static int weapon_sight_query(int request,const bf2oe_fov_probe::Sample& sample) noexcept {
    auto callback=effectControlCallback.load();if(!callback)return 0;
    bool failed=false;
    try{
        const int state=effect_query_seh(callback,request,sample.player,sample.actor,sample.weapon,&failed);
        return !failed&&(state==1||state==2)?state:0;
    }catch(...){return 0;}
}
static bf2oe_mcx_optic::State mcx_optic_query(const bf2oe_fov_probe::Sample& sample) noexcept {
    if(!sample.ads||!sample.player||!sample.actor||!sample.weapon||!sample.zoom)return bf2oe_mcx_optic::Unknown;
    auto callback=effectControlCallback.load();if(!callback)return bf2oe_mcx_optic::Unknown;bool failed=false;
    try {const auto value=uint32_t(effect_query_seh(callback,bf2oe_mcx_optic::Request,sample.player,sample.actor,sample.weapon,&failed));
        return failed?bf2oe_mcx_optic::Unknown:bf2oe_mcx_optic::decode(value);}
    catch(...){return bf2oe_mcx_optic::Unknown;}
}
static int effect_mode() noexcept {
    auto callback=effectControlCallback.load();if(!callback)return 0;bool failed=false;
    try {const int result=effect_query_seh(callback,5,0,0,0,&failed);return failed?0:result;}
    catch(...){return 0;}
}
static bool effect_ratio(const bf2oe_fov_probe::Sample& sample,float& ratio) noexcept {
    auto callback=effectControlCallback.load();if(!callback)return false;bool failed=false;
    try {
        const int bits=effect_query_seh(callback,4,sample.player,sample.actor,sample.weapon,&failed);
        static_assert(sizeof(bits)==sizeof(ratio),"paired effective ratio bits");memcpy(&ratio,&bits,sizeof(ratio));
        return !failed&&std::isfinite(ratio)&&ratio>=1.f&&ratio<=configuredRatio;
    }catch(...){return false;}
}

using bf2oe_capture_projection::first_person_rows;
using bf2oe_capture_projection::NearViewCheck;
static NearViewCheck near_view_check(bool active) noexcept {
    return active?bf2oe_sight_pose::confirms_near_rows:nullptr;
}

Factory::Factory(IDirect3D9* value):real(value){real->QueryInterface(__uuidof(IDirect3D9Ex),reinterpret_cast<void**>(&ext));++totals.factories;++totals.liveFactories;}
Factory::~Factory(){if(ext)ext->Release();real->Release();--totals.liveFactories;}
HRESULT Factory::QueryInterface(REFIID id,void** output){if(!output)return E_POINTER;*output=nullptr;if(id==IID_IUnknown||id==__uuidof(IDirect3D9)||(ext&&id==__uuidof(IDirect3D9Ex))){*output=this;AddRef();return S_OK;}if(id==__uuidof(IDirect3D9Ex))return E_NOINTERFACE;return real->QueryInterface(id,output);}
ULONG Factory::AddRef(){return ++refs;}ULONG Factory::Release(){const ULONG count=--refs;if(!count)delete this;return count;}
HRESULT Factory::CreateDevice(UINT adapter,D3DDEVTYPE type,HWND window,DWORD flags,D3DPRESENT_PARAMETERS* parameters,IDirect3DDevice9** output){
    if(!output)return D3DERR_INVALIDCALL;IDirect3DDevice9* created=nullptr;const HRESULT hr=real->CreateDevice(adapter,type,window,flags,parameters,&created);*output=created;
    if(SUCCEEDED(hr)&&created){try{*output=new Device(created,this);}catch(...){report("device_wrapper_failed_original_device_retained",E_OUTOFMEMORY);}}return hr;
}
HRESULT Factory::CreateDeviceEx(UINT adapter,D3DDEVTYPE type,HWND window,DWORD flags,D3DPRESENT_PARAMETERS* parameters,D3DDISPLAYMODEEX* mode,IDirect3DDevice9Ex** output){
    if(!output)return D3DERR_INVALIDCALL;if(!ext){*output=nullptr;return D3DERR_NOTAVAILABLE;}IDirect3DDevice9Ex* created=nullptr;const HRESULT hr=ext->CreateDeviceEx(adapter,type,window,flags,parameters,mode,&created);*output=created;
    if(SUCCEEDED(hr)&&created){try{*output=new Device(created,this);}catch(...){report("device_ex_wrapper_failed_original_device_retained",E_OUTOFMEMORY);}}return hr;
}
Device::Device(IDirect3DDevice9* value,Factory* factory):real(value),owner(factory),performance(configuredDebugHotkeys){
    if(!configuredEffects)mode=resetResumeMode=LensMode::Off;
    real->QueryInterface(__uuidof(IDirect3DDevice9Ex),reinterpret_cast<void**>(&ext));
    bf2oe_auxiliary::Route route=bf2oe_auxiliary::Route::Passthrough;
    auxiliary=bf2oe_auxiliary::acquire(real,route);
    auxiliaryNative=route!=bf2oe_auxiliary::Route::Passthrough;
    owner->AddRef();++totals.devices;++totals.liveDevices;
    const char* stage=route==bf2oe_auxiliary::Route::SystemDevice?"auxiliary_windows_d3d9_native_device":
        route==bf2oe_auxiliary::Route::UnwrappedProxy?"N4_auxiliary_unwrapped_native_draw_retains_proxy":
        "N4_auxiliary_normal_D3D9_no_supported_unwrap";
    report(stage);
    if(configuredEffects)effect_scalar(28,unsigned(mode));
    report(configuredDebugHotkeys?"device_created_debug_hotkeys_on":"device_created_debug_hotkeys_off");
}
void Device::clear_effect(){if(mode!=LensMode::Normal)effect_scalar(28,unsigned(mode));effect_query(0);effectArmed=false;effectPlayer=effectActor=effectWeapon=pairedZoom=pairedLevel=0;}
bool Device::current_tail(float* ratio){
    if(mode!=LensMode::Normal||!effectArmed||!fov_query(probe)||probe.ads||probe.level||
       !probe.player||!probe.actor||!probe.weapon||!probe.zoom||probe.player!=effectPlayer||
       probe.actor!=effectActor||probe.weapon!=effectWeapon||!effect_query(2,&probe))return false;
    float value=0;if(!effect_ratio(probe,value))return false;if(ratio)*ratio=value;probeRead=true;return true;
}
void Device::clear_probe(bool){
    modelPass.retire();modelPass.forget();reticleClip.invalidate();textureMarkers.clear();selectedMarked=false;
    seekLateSidePane=false;
    mcxQueryFrame=~uint64_t(0);probe={};probeRead=false;zoom.replayReady=false;
    currentLiveMask=false;thermalPostReplay.clear();
}
void Device::clear_gpu(){
    lensSummary.reset();clear_probe();modelPass.reset();mcxWorld.reset();reticleClip.reset();
    thermalPostColor.clear();thermalPostColorReady=false;worldHeat.reset();sceneColor.reset();
    worldBoundarySeen=nearViewActive=worldHeatAdsKnown=worldHeatAds=false;
    worldMaskEffect=worldEnemyTeam=0;worldEnemyDrawn=false;effect_scalar(28,0);
    staticFacts.reset_all();liveBounds.reset_all();liveCapture.reset_all();
    lateSideBounds.reset_all();lateSideCapture.reset_all();
    markerOverlay.reset_all();zoom.reset_all();
}
bf2oe_mcx_optic::State Device::current_mcx_optic(const bf2oe_fov_probe::Sample& sample){
    const std::array<uint32_t,4> ownerKey{sample.player,sample.actor,sample.weapon,sample.zoom};
    if(mcxQueryFrame!=frameSerial||mcxQueryOwner!=ownerKey){
        mcxQueryState=mcx_optic_query(sample);mcxQueryOwner=ownerKey;mcxQueryFrame=frameSerial;
    }
    return mcxQueryState;
}
bf2oe_texture_marker::Result Device::read_texture_marker(const r6bridge::Token* token,bool manual){
    auto& diag=performance.frame().diagnostic;
    if(!token||!r6bridge::ConsumedCurrent(*token))return {};
    if(manual)++diag.manualMarkerReads;else ++diag.markerNameReads;auto result=r6bridge::ReadTextureMarker(*token,0);
    if(result.reason==bf2oe_texture_marker::Reason::BindingUnknown){
        lens::Ref<IDirect3DPixelShader9> shader;
        bf2oe_shader_sampler::Resolution sampler{};
        if(SUCCEEDED(auxiliary->GetPixelShader(shader.out()))&&shader.p)
            sampler=staticFacts.marker_pixel_shader(shader.p,frameSerial,GetTickCount()).diffuseSampler;
        result.samplerResolution=sampler.reason;
        if(sampler.reason==bf2oe_shader_sampler::Reason::Resolved&&sampler.slot<16){
            lens::Ref<IDirect3DBaseTexture9> texture;
            result.bindingSampler=sampler.slot;
            const bool bound=SUCCEEDED(auxiliary->GetTexture(sampler.slot,texture.out()))&&texture.p;
            if(bound){
                result=r6bridge::ReadTextureMarker(*token,uint32_t(reinterpret_cast<uintptr_t>(texture.p)));
                lens::Ref<IDirect3DPixelShader9> currentShader;
                if(FAILED(auxiliary->GetPixelShader(currentShader.out()))||currentShader.p!=shader.p){
                    result.status=bf2oe_texture_marker::Status::Unsupported;result.reason=bf2oe_texture_marker::Reason::ShaderChanged;
                }
            }
            result.bindingSampler=sampler.slot;result.samplerResolution=sampler.reason;
            result.bindingTextureId=bound?uint32_t(reinterpret_cast<uintptr_t>(texture.p)):0;
            result.bindingShaderId=uint32_t(reinterpret_cast<uintptr_t>(shader.p));
            // Keep the legacy slot-zero diagnostic truthful. It is unevaluated
            // when the shader's diffuse semantic resolves to another slot.
            if(sampler.slot==0){result.sampler0Evaluated=true;result.sampler0TextureId=bound?uint32_t(reinterpret_cast<uintptr_t>(texture.p)):0;}
        }else result.reason=bf2oe_texture_marker::Reason::SamplerUnknown;
    }
    if(!manual){diag.markerReason=bf2oe_texture_marker::reason_name(result.reason);
    diag.samplerResolution=bf2oe_shader_sampler::reason_name(result.samplerResolution);
    memcpy(diag.markerName,result.name,sizeof(diag.markerName));
    if(result.status==bf2oe_texture_marker::Status::Marked)++diag.markerSeen;
    else if(result.status==bf2oe_texture_marker::Status::Unsupported)++diag.markerUnsupported;}
    return result;
}
void Device::gate(const char* reason,HRESULT hr){
    auto& receipt=performance.frame().sceneReceipt;
    if(!receipt.firstGate)receipt.firstGate=reason;
    if(currentTextureMarker.status==bf2oe_texture_marker::Status::Marked){auto& d=performance.frame().diagnostic;++d.markerRejected;d.markerReason=reason?reason:"unknown_gate";}manualCapture.note_reason(reason);++gates[reason?reason:"unknown_gate"];if(FAILED(hr))lastError=hr;if(rejectReports++<8)report(reason?reason:"unknown_gate",hr);}
void Device::report_mode(const char* stage,HRESULT hr){char line[256];_snprintf_s(line,sizeof(line),_TRUNCATE,"mode=%s detail_redraws=%llu spatial_percent=%u radial_valid=%u radii_px=%.3f,%.3f %s",mode==LensMode::Normal?"Normal":mode==LensMode::Force?"Force":"Off",detailRedraws,spatialTransitionPercent,cachedRadial.valid?1u:0u,cachedRadial.radiusX,cachedRadial.radiusY,stage);report(line,hr,candidates,selected,replacements,adsSkipped,adsErrors);}
void Device::report_gates(){for(const auto& item:gates){char line[192];_snprintf_s(line,sizeof(line),_TRUNCATE,"gate_total_%s=%llu",item.first.c_str(),item.second);report_mode(line);}report_mode("N4_session_summary",lastError);}
Device::~Device(){
    motionSchedule.stop(effect_scalar,"device_destroyed");
    if(primarySceneDevice==this)primarySceneDevice=nullptr;
    underwater.reset();
    performance.cancel("device_destroy");manualCapture.cancel("device_destroy");r6bridge::InvalidateAll();clear_effect();clear_gpu();if(auxiliary)auxiliary->Release();if(ext)ext->Release();real->Release();owner->Release();--totals.liveDevices;report("device_destroyed_GPU_references_released",S_OK,candidates,selected,replacements,adsSkipped,adsErrors);
}
HRESULT Device::QueryInterface(REFIID id,void** output){if(!output)return E_POINTER;*output=nullptr;if(id==IID_IUnknown||id==__uuidof(IDirect3DDevice9)||(ext&&id==__uuidof(IDirect3DDevice9Ex))){*output=this;AddRef();return S_OK;}if(id==__uuidof(IDirect3DDevice9Ex))return E_NOINTERFACE;return real->QueryInterface(id,output);}
ULONG Device::AddRef(){return ++refs;}
ULONG Device::Release(){const ULONG count=--refs;if(!count){{std::lock_guard<std::recursive_mutex> lock(mutex);mode=LensMode::Off;clear_effect();clear_gpu();}delete this;}return count;}
HRESULT Device::GetDirect3D(IDirect3D9** output){if(!output)return D3DERR_INVALIDCALL;*output=owner;owner->AddRef();return S_OK;}
void Device::set_mode(LensMode next){
    if(resetPending){report_mode("mode_request_while_device_reset_pending",E_FAIL);return;}
    if(next==mode)return;
    modelPass.retire();
    r6bridge::InvalidateAll();
    if(next!=LensMode::Off&&captureDisabled){report_mode("mode_request_disabled_after_GPU_restore_failure",E_FAIL);return;}
    // Resources survive ADS/mode transitions; only borrowed contents and arm
    // are invalidated. Every later candidate clears/renders/reads a fresh mask.
    clear_effect();clear_probe();report_gates();mode=next;effect_scalar(28,extentResetPending?0u:unsigned(mode));
    hadAds=searchStarted=searchTimedOut=acceptedEver=false;
    frameEligible=frameComposited=false;started=0;gates.clear();
    candidates=selected=replacements=adsSkipped=adsErrors=detailRedraws=0;reports=rejectReports=adsSkipReports=adsErrorReports=0;lastError=S_OK;
    report_mode("mode_changed_F9_Normal_F8_Force_GPU_retained_no_image_diagnostics_world_already_drawn_not_rewound");
}
void Device::tick(){
    if(!configuredEffects&&!configuredDebugHotkeys)return;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(configuredEffects&&!extentResetPending)effect_scalar(28,captureDisabled||resetPending?0u:unsigned(mode));
    if(configuredDebugHotkeys){
        DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        const bool foreground=pid==GetCurrentProcessId();
        if(configuredEffects){
            const bool down=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
            const bool forceDown=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
            if(foreground){
                if(down&&!keyDown){set_mode(mode==LensMode::Normal?LensMode::Off:LensMode::Normal);bf2oe_notice::mode_changed(9,unsigned(mode),captureDisabled);}
                // F8 wins when both keys are pressed in the same poll.
                if(forceDown&&!forceKeyDown){set_mode(mode==LensMode::Force?LensMode::Normal:LensMode::Force);bf2oe_notice::mode_changed(8,unsigned(mode),captureDisabled);}
            }
            keyDown=down;forceKeyDown=forceDown;
        }
        const bool allowMark=!configuredEffects||(mode==LensMode::Force&&!captureDisabled);
        manualCapture.key((GetAsyncKeyState(VK_F7)&0x8000)!=0,foreground,allowMark);
        manualCapture.begin_frame();
        if(manualCapture.active())seal_scene();
        if(performance.enabled())performance.key((GetAsyncKeyState(VK_F6)&0x8000)!=0,foreground,true);
    }
    if(!configuredEffects)return;
    auto callback=effectControlCallback.load();
    bf2oe_lens_display::Parameters display;
    if(callback){try{bool failed=false;const int raw=effect_query_seh(callback,8,0,0,0,&failed);
        if(!failed)bf2oe_lens_display::decode(unsigned(raw),display);
    }catch(...){report_mode("display_settings_callback_failed_defaults",E_FAIL);}}
    unsigned extentPercent=bf2oe_component_extent::DefaultPercent;
    if(callback){try{bool failed=false;const int raw=effect_query_seh(callback,32,0,0,0,&failed);
        if(!failed)extentPercent=bf2oe_component_extent::sanitize(unsigned(raw));
    }catch(...){report_mode("maximum_extent_callback_failed_default",E_FAIL);}}
    if(spatialTransitionPercent!=display.percent||maximumExtentPercent!=extentPercent){
        if(maximumExtentPercent!=extentPercent){
            textureMarkers.clear();selectedMarked=false;extentResetPending=true;extentResetAcknowledged=false;clear_effect();
        }
        maximumExtentPercent=extentPercent;
        spatialTransitionPercent=display.percent;
        clear_probe();zoom.reset_default();
        report_mode("display_settings_changed_mask_and_replay_invalidated");
    }
    // A busy native lock is not a reset acknowledgment. Retry even at the same cap.
    if(extentResetPending){
        if(!extentResetAcknowledged)extentResetAcknowledged=effect_scalar(28,0)==1u;
        if(extentResetAcknowledged&&effect_scalar(28,captureDisabled||resetPending?0u:unsigned(mode))==1u){
            extentResetPending=false;extentResetAcknowledged=false;
        }
    }
}
void Device::seal_scene(){
    if(!configuredDebugHotkeys&&!resetTrace.waiting)return;
    auto& receipt=performance.frame().sceneReceipt;
    if(bf2oe_sight_pose::interval.wrapper)
        bf2oe_sight_pose::merge_timing(uintptr_t(this),resetTrace,frameSerial,receipt.modelTiming);
    receipt.stamp(resetTrace,frameSerial,uintptr_t(real),uintptr_t(auxiliary),uintptr_t(this),configuredDebugHotkeys);
    receipt.baseValid=mcxWorld.valid&&mcxWorld.frame==frameSerial;
    manualCapture.scene(receipt);
}
void Device::finish_frame(){
    r6bridge::InvalidateAll();
    std::lock_guard<std::recursive_mutex> lock(mutex);
    thermalPostReplay.clear();thermalPostColorReady=false;
    // Keep string hashing and first-use messages out of the common draw loop.
    const auto& heat=performance.frame().diagnostic.thermal;
    if(heat.ordinaryQueued)gates["world_heat_draw_queued"]+=heat.ordinaryQueued;
    const auto countHeat=[&](const char* name,unsigned count){
        if(!count)return;
        auto& total=gates[name];
        if(!total)report_mode(name);
        total+=count;
    };
    countHeat("world_worn_kit_seen",heat.wornSeen);
    countHeat("world_worn_kit_heat_queued",heat.wornQueued);
    countHeat("world_vehicle_heat_queued",heat.vehicleQueued);
    seal_scene();
    // The current frame is appended below. Poll only a previous serial.
    if(lensSummary.serial&&lensSummary.serial!=performance.sample_serial())
        lensSummary.poll(performance.pending_sample(lensSummary.serial));
    modelPass.retire();selectedMarked=false;
    mcxWorld.begin_frame(worldBoundarySeen);worldHeat.begin_frame();sceneColor.reset();
    shaderReduxMaskDomain={};shaderReduxHeatBoundary=shaderReduxHeatStaged=false;
    worldBoundarySeen=nearViewActive=worldHeatAdsKnown=worldHeatAds=false;
    worldMaskEffect=worldEnemyTeam=0;worldEnemyDrawn=false;
    if(configuredDebugHotkeys)manualCapture.end_frame();
    textureMarkers.finish(frameSerial);
    if(performance.enabled()){
        bf2oe_fov_diagnostic::Snapshot fovSnapshot;
        if(auto callback=effectControlCallback.load()){try{
            bool failed=false;const int raw=effect_query_seh(callback,bf2oe_fov_diagnostic::Request,0,0,0,&failed);
            if(!failed)bf2oe_fov_diagnostic::decode(unsigned(raw),fovSnapshot);
        }catch(...){fovSnapshot={};}}
        auto& fovDiag=performance.frame().diagnostic;
        fovDiag.nativeFovPhase=fovSnapshot.phase;fovDiag.nativeFovReason=fovSnapshot.reason;
        fovDiag.nativeTransitionMs=fovSnapshot.transitionMs;fovDiag.nativeMappedPermille=fovSnapshot.mappedPermille;
        fovDiag.staticShaderHits=staticFacts.counters.shaderHits;fovDiag.staticDeclarationHits=staticFacts.counters.declarationHits;
        fovDiag.staticPrewarmAttempts=staticFacts.counters.prewarmAttempts;
        fovDiag.staticPixelCurrentHits=staticFacts.counters.pixelCurrentHits;fovDiag.staticPixelCurrentMisses=staticFacts.counters.pixelCurrentMisses;
        fovDiag.staticPixelHits=staticFacts.counters.pixelHits;fovDiag.staticPixelMisses=staticFacts.counters.pixelMisses;
        fovDiag.markerSamplerColdReads=staticFacts.counters.markerSamplerColdReads;fovDiag.markerSamplerBudgetSkips=staticFacts.counters.markerSamplerBudgetSkips;
        fovDiag.staticPixelApiFailures=staticFacts.counters.pixelApiFailures;fovDiag.staticPrewarmOrdinalSkips=staticFacts.counters.prewarmOrdinalSkips;

        // Actual camera CPU inputs/output, including unarmed native zoom. The last
        // verified call wins within a Present; this does not measure GPU coverage.
        if(auto callback=effectControlCallback.load()){try{
            fovDiag.episodeStatus=effect_scalar(31);
            bool failed=false;const unsigned before=unsigned(effect_query_seh(callback,27,0,0,0,&failed));
            if(!failed&&before){
                unsigned values[5]{};
                for(unsigned i=0;i<5;++i)values[i]=unsigned(effect_query_seh(callback,int(22+i),0,0,0,&failed));
                const unsigned after=unsigned(effect_query_seh(callback,27,0,0,0,&failed));
                if(!failed&&bf2oe_perf::complete_camera_words(before,after,values)){
                    fovDiag.actualCameraAttempt=before;fovDiag.actualCameraCurrentBits=values[0];
                    fovDiag.actualCameraTargetBits=values[1];fovDiag.actualCameraDefaultBits=values[2];
                    fovDiag.actualCameraScaleBits=values[3];fovDiag.actualCameraOutputBits=values[4];
                }
            }
        }catch(...){fovDiag.actualCameraAttempt=0;}}

        // Read-only preparation diagnostics. One rotating level per Present, with
        // a revision bracket so a weapon/scale change cannot mix the level fields.
        if(auto callback=effectControlCallback.load()){try{
            bool failed=false;
            const unsigned before=unsigned(effect_query_seh(callback,20,0,0,0,&failed));
            if(!failed&&before){
                const unsigned index=preparationIndex;
                const unsigned status=unsigned(effect_query_seh(callback,13,index,0,0,&failed));
                const unsigned raw=unsigned(effect_query_seh(callback,11,index,0,0,&failed));
                const unsigned gain=unsigned(effect_query_seh(callback,12,index,0,0,&failed));
                const unsigned after=unsigned(effect_query_seh(callback,20,0,0,0,&failed));
                if(!failed&&before==after&&(status>>24)==0x55u){
                    fovDiag.preparationRevision=before;fovDiag.preparationIndex=index;fovDiag.preparationStatus=status;
                    fovDiag.preparationRawBits=raw;fovDiag.preparationGainBits=gain;
                    const unsigned count=status&127u;preparationIndex=count?(index+1u)%count:0u;
                }
            }
            const unsigned referenceBefore=unsigned(effect_query_seh(callback,21,0,0,0,&failed));
            const unsigned reference=unsigned(effect_query_seh(callback,14,0,0,0,&failed));
            if(!failed&&(reference>>24)==0x56u){
                const unsigned animation=unsigned(effect_query_seh(callback,17,0,0,0,&failed));
                const unsigned attempts=unsigned(effect_query_seh(callback,18,0,0,0,&failed));
                const unsigned successes=unsigned(effect_query_seh(callback,19,0,0,0,&failed));
                const unsigned referenceAfter=unsigned(effect_query_seh(callback,21,0,0,0,&failed));
                if(!failed&&(reference&16u)&&referenceBefore&&referenceBefore==referenceAfter){
                    fovDiag.referenceStatus=reference;fovDiag.referenceAnimation=animation;
                    fovDiag.referenceAttempts=attempts;fovDiag.referenceSuccesses=successes;
                }else if(!failed&&!(reference&16u)){
                    // One atomic Unknown/reason word is still useful at expiry;
                    // never join it to animation/counters from another snapshot.
                    fovDiag.referenceStatus=reference;
                }
            }
        }catch(...){fovDiag.preparationRevision=0;fovDiag.preparationStatus=0;fovDiag.referenceStatus=0;}}
    }

    if(mode!=LensMode::Off){
        bool failed=false;const bool ads=ads_query(failed);
        const bool tail=!failed&&!ads&&current_tail();
        if(!ads&&!tail){clear_effect();if(hadAds){clear_probe(!failed);hadAds=searchStarted=searchTimedOut=acceptedEver=false;report_mode("ADS_exit_original_FOV_and_draw_GPU_retained");}}
        else if(!frameEligible){
            // Keep only the arm for a short gap after a real paired composite.
            // Request 3 still expires the applied camera ticket on every Present.
            bool keepArm=false;
            if(!keepArm&&ads&&!failed&&mode==LensMode::Normal&&effectArmed&&pairedZoom&&
               frameSerial-pairedFrame<=3u&&DWORD(GetTickCount()-pairedTick)<=120u){
                bf2oe_fov_probe::Sample current{};
                keepArm=fov_query(current)&&current.ads&&current.player==effectPlayer&&
                    current.actor==effectActor&&current.weapon==effectWeapon&&
                    current.zoom==pairedZoom&&current.level==pairedLevel&&effect_mode()==1;
            }
            if(!keepArm)clear_effect();
        }
    }
    // This is only a bounded applied-ticket epoch, not a proven world-frame ID.
    if(configuredEffects){if(mode==LensMode::Normal)effect_query(3);else clear_effect();}
    if(performance.enabled()){
        auto& diag=performance.frame().diagnostic;
        diag.configuredLensRatio=configuredRatio;diag.configuredMinimumMagnification=configuredMinimum;
        diag.sampled=(frameSerial%64u)==0;diag.searchTimedOut=searchTimedOut;diag.hadAds=hadAds;diag.acceptedEver=acceptedEver;
        diag.maximumExtentPercent=maximumExtentPercent;diag.divisor=1;diag.spatialPercent=spatialTransitionPercent;diag.refreshFrames=1;
        diag.radialValid=cachedRadial.valid;diag.radialReason=cachedRadial.reason;
        diag.currentMaskReady=currentLiveMask;diag.currentMaskFrame=currentLiveMask?currentLiveFrame:0;
        diag.actualMaskDivisor=currentLiveMask?1u:0u;
        if(mode==LensMode::Normal&&performance.check_thermal_gap()){
            bf2oe_fov_probe::Sample current{};
            if(fov_query(current)&&current.ads&&current.level&&(weapon_effects(&current)&bf2oe_lens_effect::Thermal))
                performance.thermal_gap({current.player,current.actor,current.weapon,current.zoom});
        }
    }
    performance.end_frame(unsigned(mode));currentLiveMask=false;
    ++frameSerial;
    frameEligible=frameComposited=false;
    seekLateSidePane=false;
}
void Device::draw_marker(IDirect3DSurface9* backbuffer){
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const bool warmShared=modelPass.componentsPending&&bf2oe_model::catalog.hasShared.load(std::memory_order_relaxed);
    if(mode!=LensMode::Off&&(modelPass.preparePending||warmShared)&&!resetPending&&!captureDisabled&&
       (configuredEffects&bf2oe_lens_effect::ComponentFlags)){
        coverage::Ref<IDirect3DSurface9> primary;
        if(auxiliary->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,primary.out())==S_OK&&primary.p==backbuffer){
            if(modelPass.preparePending){
                modelPass.preparePending=false;
                modelPass.prepare(auxiliary,primary.p,zoom,&liveCapture,&liveBounds);
            }
            if(warmShared)modelPass.warm_components(auxiliary,primary.p);
        }
    }
    if(!configuredDebugHotkeys)return;
    const auto view=bf2oe_notice::snapshot();const auto modeView=bf2oe_notice::mode_snapshot();
    if(view.phase==bf2oe_notice::Phase::Hidden&&!modeView.visible)return;
    bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Overlay);
    const auto result=bf2oe_mark_overlay::draw(auxiliary,markerOverlay,backbuffer,view,gameSceneBegun,modeView);
    auto& diag=performance.frame().diagnostic;
    diag.overlayRaster+=markerOverlay.costs.raster;diag.overlayCreate+=markerOverlay.costs.create;
    diag.overlayUpload+=markerOverlay.costs.upload;diag.overlayDraw+=markerOverlay.costs.draw;
    if(!result.restored){mode=LensMode::Off;captureDisabled=true;clear_effect();gate("marker_overlay_restore_failed",result.hr);}
}
HRESULT Device::BeginScene() {
    const HRESULT hr=real->BeginScene();
    if(SUCCEEDED(hr)) {
        gameSceneBegun=true;
        bf2oe_sight_render::begin_scene(uintptr_t(this));
        if(configuredDebugHotkeys&&(mode!=LensMode::Off||performance.recording()))
            bf2oe_sight_pose::interval={uintptr_t(this),resetTrace.device,resetTrace.generation,frameSerial,{}};
        const bool worldV1=shaderReduxWorldRegistered.load();
        if(preHudPostprocessRegistered.load()||swimSceneCallback.load()||worldV1)primarySceneDevice=this;
        if(worldV1&&world_mask_available()&&shaderReduxClear.owned()&&shaderReduxVerifiedFrame!=frameSerial&&
           !r6bridge::WorldThermalSupported()&&bf2oe_world_thermal_layout::matches(attachedRenderer,mainModule)){
            r6bridge::ConfigureWorldThermal(reinterpret_cast<uintptr_t>(attachedRenderer),
                reinterpret_cast<uintptr_t>(mainModule),bf2oe_world_thermal_layout::worn_kit_matches(mainModule));
            report("world_soldier_heat_binding_verified");
        }
    }
    return hr;
}
HRESULT Device::EndScene() {
    if(primarySceneDevice==this){
        bf2oe_swim_entry_boundary::finish();
        primarySceneDevice=nullptr;
    }
    if(manualCapture.active()&&gameSceneBegun&&!replacing&&!resetPending&&mode==LensMode::Force){
        std::lock_guard<std::recursive_mutex> lock(mutex);
        bf2oe_fov_probe::Sample current{};
        if(fov_query(current)){
            replacing=true;
            manualCapture.aperture_sample(auxiliary,current,maximumExtentPercent,true,bf2oe_model::observe,uintptr_t(this),&modelPass.geometry);
            replacing=false;
            if(manualCapture.restore_failed()){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("F7_aperture_restore_failed",E_FAIL);}
        }
    }
    const HRESULT hr=real->EndScene();
    if(SUCCEEDED(hr)){
        gameSceneBegun=false;modelPass.retire();
        bf2oe_sight_render::begin_scene(0);
        if(bf2oe_sight_pose::interval.wrapper)
            bf2oe_sight_pose::merge_timing(uintptr_t(this),resetTrace,frameSerial,performance.frame().sceneReceipt.modelTiming);
    }
    return hr;
}
void Device::draw_swim_postprocess() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!gameSceneBegun||resetPending||underwater.restoreFailed||underwater.frame==frameSerial)return;
    bf2oe_swim_scene::Sample sample={sizeof(sample),0,0,0};
    const bool haveSample=swim_scene_sample(sample);
    const bool tracking=underwater.transition.submerged||underwater.transition.level>0.f||
        underwater.transition.surfaceLevel>0.f||SwimSurfaceDropsPolicy::tracking(underwater.drops);
    if(!tracking&&(!haveSample||(!sample.diveActive&&!sample.inWater)))return;

    auto& receipt=performance.frame().sceneReceipt;
    receipt.water="entered";
    // One primary backbuffer only. Offscreen captures, mirrors and other view
    // targets cannot either advance the transition or claim this frame.
    lens::Ref<IDirect3DSurface9> target,backbuffer;
    D3DSURFACE_DESC desc{};
    D3DVIEWPORT9 viewport{};
    if(FAILED(auxiliary->GetRenderTarget(0,target.out()))||!target.p||
       FAILED(auxiliary->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,backbuffer.out()))||
       target.p!=backbuffer.p||
       FAILED(target.p->GetDesc(&desc))||FAILED(auxiliary->GetViewport(&viewport)))return;
    for(DWORD slot=1;slot<4;++slot){
        lens::Ref<IDirect3DSurface9> other;
        if(SUCCEEDED(auxiliary->GetRenderTarget(slot,other.out()))&&other.p)return;
    }
    receipt.swim={uintptr_t(target.p),0,viewport};
    if(!haveSample) {
        underwater.clear_transition();
        underwater.frame=frameSerial;
        return;
    }
    const DWORD now=GetTickCount();
    if(underwater.sampled&&now-underwater.lastSample>250u)underwater.clear_transition();
    underwater.frame=frameSerial;
    const float dt=underwater.sampled?float(now-underwater.lastSample)*.001f:0.f;
    if(!underwater.sampled||underwater.transition.session!=sample.session){
        underwater.phaseStart=now;
        underwater.breathProgress=0.f;
    }
    underwater.lastSample=now;
    underwater.sampled=true;
    const float strength=SwimPostProcessPolicy::update(underwater.transition,
        {sample.session,true,sample.diveActive!=0,sample.eyeDepthMetres,sample.inWater!=0},dt);
    if(strength<=0.f||sample.submergedMs||
       (underwater.transition.submerged&&sample.eyeDepthMetres>=SwimPostProcessPolicy::EnterDepthMetres)){
        constexpr unsigned allowance=bf2oe_swim_scene::BreathDurationMs;
        const float progress=float(std::min(sample.submergedMs,allowance))/float(allowance);
        if(strength<=0.f||progress>=underwater.breathProgress)underwater.breathProgress=progress;
        else underwater.breathProgress=std::max(progress,underwater.breathProgress-
            std::min(dt,SwimPostProcessPolicy::MaxStepSeconds)/SwimPostProcessPolicy::FadeOutSeconds);
    }
    const float surfaceStrength=SwimPostProcessPolicy::surfaceStrength(underwater.transition);
    const auto drops=SwimSurfaceDropsPolicy::update(underwater.drops,
        {sample.session,true,sample.diveActive!=0,sample.eyeDepthMetres},dt);
    if((strength<=0.f&&drops.strength<=0.f&&surfaceStrength<=0.f)||
       (underwater.waitingToRetry&&now-underwater.lastFailure<250u))return;
    const float phase=float((now-underwater.phaseStart)%8000u)*(6.2831853072f/8000.f);
    const auto result=bf2oe_underwater::draw(auxiliary,underwater,target.p,desc,viewport,
        strength,phase,drops,surfaceStrength,underwater.breathProgress);
    receipt.water=!result.restored?"restore_failed":result.hr==S_OK?"submitted":"rejected";
    if(!result.restored) {
        underwater.restoreFailed=true;
        report("swim_postprocess_state_restore_failed",result.hr);
    } else if(SUCCEEDED(result.hr)) {
        underwater.waitingToRetry=false;
        if(!swimDrawReported){
            swimDrawReported=true;
            report("swim_postprocess_first_primary_scene_draw");
        }
        if(drops.strength>0.f&&!swimDropsReported){
            swimDropsReported=true;
            report("swim_surface_drops_first_primary_scene_draw");
        }
    } else {
        underwater.waitingToRetry=true;
        underwater.lastFailure=now;
        if(!swimDrawErrorReported){
            swimDrawErrorReported=true;
            report("swim_postprocess_primary_scene_draw_unavailable",result.hr);
        }
    }
}

// N-01 fallback for weapons without a physical lens model: grade the whole main
// scene at the verified pre-HUD stage. It is intentionally admitted only when no
// lens composite succeeded this frame, so an entity lens keeps priority. HUD/UI
// drawn after this callback is never part of the snapshot or the composite.
void Device::draw_fullscreen_thermal() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    using namespace bf2oe_lens_effect;
    if(mode!=LensMode::Normal||!gameSceneBegun||resetPending||replacing||captureDisabled||
       extentResetPending||frameComposited||fullScreenThermalFrame==frameSerial)return;
    if(!thermal_available())return;
    bf2oe_fov_probe::Sample current{};
    if(!fov_query(current)||!current.ads||!current.level||
       !current.player||!current.actor||!current.weapon||!current.zoom)return;
    // Respects Lens.PostProcess=1, the per-slot T toggle and global component
    // permission. Enemy-highlight weapons and non-ADS owners never reach here.
    if((weapon_effects(&current)&Thermal)==0)return;
    if(effect_scalar(FullScreenThermalRequest,current.player,current.actor,current.weapon)!=1u)return;
    // N-01: hold the fallback until the live ADS transition completes. A waiting
    // frame must not consume this Present interval's single attempt, so this gate
    // stays ahead of frameSerial. Missing/invalid transitions fail open (0).
    if(effect_scalar(AdsTransitionWaitRequest,current.player,current.actor,current.weapon)!=0){
        if(!fullScreenThermalWaitReported.exchange(true))
            report("fullscreen_thermal_wait_ads_transition");
        return;
    }
    // One attempt per Present interval: a failure is not retried in this frame,
    // and a success blocks the later HUD-reticle aperture from compositing again.
    fullScreenThermalFrame=frameSerial;
    auto& frame=performance.frame();
    auto& diag=frame.diagnostic;
    auto& receipt=frame.sceneReceipt;
    diag.thermal.requested=true;

    coverage::Ref<IDirect3DSurface9> target,depth;
    D3DSURFACE_DESC desc{};
    D3DVIEWPORT9 viewport{};
    if(FAILED(auxiliary->GetRenderTarget(0,target.out()))||!target.p||
       FAILED(auxiliary->GetDepthStencilSurface(depth.out()))||!depth.p||
       FAILED(auxiliary->GetViewport(&viewport))||FAILED(target.p->GetDesc(&desc))){
        gate("fullscreen_thermal_target_unavailable",E_FAIL);return;
    }
    if(desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8){
        gate("fullscreen_thermal_target_format",D3DERR_NOTAVAILABLE);return;
    }
    masked_zoom::Settings settings{};
    settings.thermal=true;settings.enemyHighlight=false;
    // worldHeat.texture() only authorizes the target that published the heat map;
    // a different pre-HUD target uses the same neutral fallback as consume_aperture.
    const char* why=nullptr;
    const bool enemyOnly=configuredThermalEnemyOnly;
    if(worldMaskEffect!=Thermal)why="world_heat_view_effect_unavailable";
    else if(enemyOnly&&!worldEnemyTeam)why="world_heat_local_team_unverified";
    else if(!world_heat_mask_ready())why="world_heat_no_confirmed_boundary";
    else if(enemyOnly&&!worldEnemyDrawn)why="world_heat_no_enemy_draw";
    else if(enemyOnly&&worldEnemyTeam!=
            effect_scalar(EnemyTeamRequest,current.player,current.actor,current.weapon))
        why="world_heat_team_changed";
    else settings.heat=worldHeat.texture(target.p,viewport,why);
    bool neutral=false;
    if(!settings.heat){
        diag.thermal.note_consumer_denial(why);
        settings.heat=worldHeat.neutral_texture(auxiliary);
        neutral=settings.heat!=nullptr;
    }
    if(!settings.heat){gate("fullscreen_thermal_heat_unavailable",E_FAIL);return;}
    // Same per-weapon palette/admission rule as consume_aperture; the modifier
    // default remains the fallback when the packet tag or re-encode is invalid.
    settings.thermalStyle=configuredThermalStyle;
    const unsigned stylePacket=effect_scalar(bf2oe_lens_thermal::Request,
        current.player,current.actor,current.weapon);
    if((stylePacket&bf2oe_lens_thermal::PacketMask)==bf2oe_lens_thermal::PacketTag){
        const auto style=bf2oe_lens_thermal::decode(stylePacket);
        if(bf2oe_lens_thermal::encode(style)==stylePacket)settings.thermalStyle=style;
    }
    // Full coverage, no magnification, no spatial transition and no detail replay.
    settings.centerX=float(desc.Width)*.5f-.5f;settings.centerY=float(desc.Height)*.5f-.5f;
    settings.ratio=1.f;settings.opacity=1.f;settings.featherPixels=0.f;
    settings.spatialPercent=0u;settings.maximumExtentPercent=maximumExtentPercent;
    settings.liveBounds=nullptr;settings.seedRows=false;
    settings.recoveryMask=nullptr;settings.recoveryBounds=nullptr;settings.fallbackScale=0;
    settings.worldScene=nullptr;
    const masked_zoom::Domain domain{target.p,depth.p,viewport,false};
    masked_zoom::Result result{};
    try{
        struct Replacing {
            bool& value;
            explicit Replacing(bool& flag):value(flag){value=true;}
            ~Replacing(){value=false;}
        } replacingScope(replacing);
        bf2oe_perf::Timer timing(frame,bf2oe_perf::Composite);
        result=masked_zoom::render_fullscreen_thermal(auxiliary,zoom,domain,settings);
    }catch(...){
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
        gate("fullscreen_thermal_exception",E_FAIL);return;
    }
    if(!result.restored){
        // The kernel could not prove the original D3D state/targets back. Follow
        // the existing consume_aperture policy: stop further private GPU work.
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
        gate("fullscreen_thermal_restore_failed",result.hr);return;
    }
    if(!result.drawn||FAILED(result.hr)){gate(result.stage,result.hr);return;}
    diag.thermal.note_submission(true,false,neutral);
    receipt.maskStage="before_hud";
    receipt.mask="fullscreen_thermal";
    ++receipt.submitted;
    frameEligible=true;acceptedEver=true;frameComposited=true;
    ++replacements;++totals.replacementDraws;
    const char* stage=neutral?"fullscreen_thermal_neutral_before_hud":"fullscreen_thermal_before_hud";
    if(neutral&&why){
        char detail[192];_snprintf_s(detail,sizeof(detail),_TRUNCATE,"%s reason=%s",stage,why);
        if(++gates[stage]==1)report_mode(detail);
    }else if(++gates[stage]==1)report_mode(stage);
}

void __cdecl bf2oe_swim_entry_boundary::submit(void* renderer) {
    const auto read=swimEntryCallback.load();
    auto* active=primarySceneDevice;
    if(!read||!active||!active->gameSceneBegun||active->resetPending||
       active->swimEntryFrame==active->frameSerial)return;
    auto* data=static_cast<const BYTE*>(renderer);
    if(!data||data[bf2oe_swim_boundary::NearViewFlag]!=1||!data[0x69d]||
       *reinterpret_cast<IDirect3DDevice9* const*>(data+bf2oe_swim_boundary::DeviceSlot)!=
           static_cast<IDirect3DDevice9*>(active))return;
    bf2oe_swim_entry::Draw sample{};
    sample.size=sizeof(sample);
    if(read(&sample)!=1)return;
    if(draw(renderer,sample)){
        active->swimEntryFrame=active->frameSerial;
        if(!swimEntryDrawReported.exchange(true))report("swim_entry_first_weapon_geometry_queued");
    }else{
        finish();
        if(!swimEntryRejectReported.exchange(true))report("swim_entry_weapon_geometry_rejected");
    }
}

// RendDX9 supplies this renderer instance at the verified pre-HUD stage.
// Match its device to our live device in this thread's BeginScene interval.
void __cdecl bf2oe_swim_boundary::submit(void* renderer) {
    bf2oe_swim_entry_boundary::finish();
    auto* active=primarySceneDevice;
    const bool preHud=preHudPostprocessRegistered.load();
    if(!active||(!preHud&&!swimSceneCallback.load()))return;
    auto* data=static_cast<const BYTE*>(renderer);
    if(!data||data[NearViewFlag]!=1||
       *reinterpret_cast<IDirect3DDevice9* const*>(data+DeviceSlot)!=
           static_cast<IDirect3DDevice9*>(active))return;
    // N-01 full-screen thermal fallback first; the stock swim effect stays last.
    if(preHud){
        try{active->draw_fullscreen_thermal();}
        catch(...){report("fullscreen_thermal_dispatch_failed",E_FAIL);}
    }
    // Safe no-op without a swim reader: no sample and no retained transition.
    try{active->draw_swim_postprocess();}
    catch(...){report("swim_postprocess_dispatch_failed",E_FAIL);}
}

void Device::draw_shaderredux_swim(IDirect3DDevice9* device,std::uint64_t frame) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!gameSceneBegun||resetPending||frame<=shaderReduxSwimFrame||
       (device!=real&&device!=auxiliary&&device!=static_cast<IDirect3DDevice9*>(this)))return;
    bf2oe_swim_entry_boundary::finish();
    // Same order as the native pre-HUD seam: thermal fallback, then swim.
    try{draw_fullscreen_thermal();}
    catch(...){report("fullscreen_thermal_shaderredux_dispatch_failed",E_FAIL);}
    draw_swim_postprocess();
    if(underwater.frame==frameSerial){
        if(!shaderReduxSwimFrame)report("swim_postprocess_shaderredux_prehud_observed");
        shaderReduxSwimFrame=frame;
    }
}

static void __cdecl shaderredux_swim_stage(unsigned stage,IDirect3DDevice9* device,
                                         std::uint64_t frame,HRESULT result) {
    using namespace bf2oe_shaderredux_stage;
    auto* active=primarySceneDevice;
    if(!active)return;
    if(stage==BeforeWorldClear||stage==AfterWorldClear){
        if(!shaderReduxWorldRegistered.load()||!active->shaderReduxClear.active())return;
        try{active->shaderredux_world_clear(stage,device,frame,result);}
        catch(...){active->shaderReduxClear.reject();report("shaderredux_world_consumer_exception",E_FAIL);}
        return;
    }
    if(stage!=BeforeHud||!device||!frame||result!=S_OK||!shaderReduxSwimRegistered.load())return;
    try{active->draw_shaderredux_swim(device,frame);}
    catch(...){report("swim_postprocess_shaderredux_dispatch_failed",E_FAIL);}
}

// Only the outer primary presentation owns the shared render interval.
struct PresentScope {
    static thread_local unsigned depth;
    Device& device;
    bool entered=false,primary=false,motionPending=false;
    uint64_t began=0;
    PresentScope(Device& d,IDirect3DSwapChain9* swap=nullptr):device(d){
        if(swap){
            coverage::Ref<IDirect3DSwapChain9> main;
            if(FAILED(d.real->GetSwapChain(0,main.out()))||!main.p)return;
            if(main.p!=swap){
                coverage::Ref<IUnknown> actual,expected;
                if(FAILED(swap->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(actual.out())))||
                   FAILED(main.p->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(expected.out())))||
                   !actual.p||actual.p!=expected.p)return;
            }
        }
        entered=true;
        primary=depth++==0;
    }
    void before(){
        if(!primary)return;
        auto& d=device;
        if(configuredDebugHotkeys){
            bool down=(GetAsyncKeyState(VK_F10)&0x8000)&&(GetAsyncKeyState(VK_CONTROL)&0x8000);
            if(d.motionSchedule.needsPresent(down)){
                std::lock_guard<std::recursive_mutex> lock(d.mutex);
                motionPending=d.motionSchedule.before(effect_scalar);
                if(down){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);down=pid==GetCurrentProcessId();}
                d.motionSchedule.key(down,effect_scalar);
            }
        }
        d.finish_frame();d.tick();
        if(configuredDebugHotkeys||(d.mode!=LensMode::Off&&(d.modelPass.preparePending||
           (d.modelPass.componentsPending&&bf2oe_model::catalog.hasShared.load(std::memory_order_relaxed))))){
            coverage::Ref<IDirect3DSurface9> back;
            if(SUCCEEDED(d.real->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,back.out())))d.draw_marker(back.p);
        }
        if(d.performance.enabled())began=bf2oe_perf::clock();
    }
    ~PresentScope(){if(entered)--depth;}
    HRESULT after(HRESULT hr){
        if(primary){
            if(device.performance.enabled())device.performance.present_return(bf2oe_perf::clock()-began);
            if(motionPending){
                std::lock_guard<std::recursive_mutex> lock(device.mutex);
                device.motionSchedule.after(hr,effect_scalar);
            }
        }
        return hr;
    }
};
thread_local unsigned PresentScope::depth=0;

HRESULT Device::Present(const RECT* source,const RECT* destination,HWND window,const RGNDATA* region){
    PresentScope present(*this);
    present.before();
    return present.after(real->Present(source,destination,window,region));
}
HRESULT Device::PresentEx(const RECT* source,const RECT* destination,HWND window,const RGNDATA* region,DWORD flags){
    if(!ext)return D3DERR_NOTAVAILABLE;
    PresentScope present(*this);
    present.before();
    return present.after(ext->PresentEx(source,destination,window,region,flags));
}
void Device::scene_event(const char* event,unsigned id,HRESULT hr,const bf2oe_scene::Snapshot& x,
                         const D3DPRESENT_PARAMETERS* request){
    const auto& v=x.bound.vp;
    char msg[576];
    _snprintf_s(msg,sizeof(msg),_TRUNCATE,
        "%s processStartFileTime=%llu qpc=%llu tid=%lu wrapperDevice=%p device=%p nativeDevice=%p deviceEpoch=%u generation=%u attempt=%u interval=%llu nested=%u back=%p color=%p depth=%p viewport=%lu,%lu,%lu,%lu windowed=%d requested=%u,%u",
        event,resetTrace.created,bf2oe_scene::now(),GetCurrentThreadId(),this,real,auxiliary,resetTrace.device,
        resetTrace.generation,id,frameSerial,unsigned(resetTrace.uncertain),(void*)x.back,(void*)x.bound.color,
        (void*)x.bound.depth,v.X,v.Y,v.Width,v.Height,request?int(request->Windowed):-1,
        request?request->BackBufferWidth:0,request?request->BackBufferHeight:0);
    report(msg,hr);
}
void Device::begin_reset(const char* stage) {
    shaderReduxClear.reset();shaderReduxMaskDomain={};
    shaderReduxHeatStaged=shaderReduxHeatBoundary=false;
    motionSchedule.stop(effect_scalar,"device_reset");
    if(primarySceneDevice==this)primarySceneDevice=nullptr;
    underwater.reset();
    swimDrawReported=swimDropsReported=swimDrawErrorReported=false;
    if(!resetPending){resetResumeMode=captureDisabled?LensMode::Off:mode;resetPending=true;}
    performance.cancel("device_reset");manualCapture.cancel("device_reset");performance.reset_interval();r6bridge::InvalidateAll();
    mode=LensMode::Off;clear_effect();clear_gpu();hadAds=searchStarted=acceptedEver=false;
    ++totals.resets;report(stage);
}

void Device::finish_reset(HRESULT hr,const char* stage) {
    if(FAILED(hr))return;
    // Keep the existing mode policy. A positive HRESULT is not a verified reset.
    if(hr!=S_OK)stage="reset_nonzero_status_mode_restored_recovery_unknown";
    gameSceneBegun=false;
    mode=captureDisabled?LensMode::Off:resetResumeMode;
    resetPending=false;
    effect_scalar(28,unsigned(mode));
    report_mode(stage);
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* parameters){
    std::lock_guard<std::recursive_mutex> lock(mutex);
    seal_scene();
    const auto id=resetTrace.begin();
    scene_event("lens_Reset_request",id,S_FALSE,resetPending?bf2oe_scene::Snapshot{}:bf2oe_scene::Snapshot::read(auxiliary),parameters);
    begin_reset("Reset_inactive_private_resources_released");
    const HRESULT hr=real->Reset(parameters);
    resetTrace.finish(hr);
    scene_event("lens_Reset_return",id,hr,hr!=S_OK?bf2oe_scene::Snapshot{}:bf2oe_scene::Snapshot::read(auxiliary));
    finish_reset(hr,"Reset_success_user_mode_restored");
    return hr;
}
HRESULT Device::ResetEx(D3DPRESENT_PARAMETERS* parameters,D3DDISPLAYMODEEX* displayMode){
    if(!ext)return D3DERR_NOTAVAILABLE;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    seal_scene();
    const auto id=resetTrace.begin();
    scene_event("lens_ResetEx_request",id,S_FALSE,resetPending?bf2oe_scene::Snapshot{}:bf2oe_scene::Snapshot::read(auxiliary),parameters);
    begin_reset("ResetEx_inactive_private_resources_released");
    const HRESULT hr=ext->ResetEx(parameters,displayMode);
    resetTrace.finish(hr);
    scene_event("lens_ResetEx_return",id,hr,hr!=S_OK?bf2oe_scene::Snapshot{}:bf2oe_scene::Snapshot::read(auxiliary));
    finish_reset(hr,"ResetEx_success_user_mode_restored");
    return hr;
}
bool Device::world_heat_requested(){
    if(!worldHeatAdsKnown){
        using namespace bf2oe_lens_effect;
        worldMaskEffect=weapon_effects()&PostProcessing;
        const bool enemyOnly=worldMaskEffect==EnemyHighlight||
            (worldMaskEffect==Thermal&&configuredThermalEnemyOnly);
        worldEnemyTeam=enemyOnly?effect_scalar(EnemyTeamRequest):0;
        worldHeatAds=enemyOnly?(worldEnemyTeam==1||worldEnemyTeam==2):worldMaskEffect==Thermal;
        worldHeatAdsKnown=true;
        if(worldMaskEffect==Thermal)performance.frame().diagnostic.thermal.requested=true;
        if(worldMaskEffect==EnemyHighlight)performance.frame().diagnostic.thermal.highlightRequested=true;
    }
    return worldHeatAds;
}
void Device::observe_mcx_world(bool boundary){
    if(mcxWorld.done||!configuredWeaponEffects||!(configuredEffects&bf2oe_lens_effect::All)||
       mode==LensMode::Off||!gameSceneBegun||replacing||!auxiliaryNative)return;
    auto& receipt=performance.frame().sceneReceipt;
    if(!mcxWorld.checked||boundary){
        mcxWorld.checked=true;
        bool failed=false;bf2oe_fov_probe::Sample current{};
        const bool ads=ads_query(failed)&&!failed;
        const bool resolved=ads&&fov_query(current)&&current.ads&&current.player&&current.actor&&current.weapon&&current.zoom;
        mcxWorld.retryAtWeapon=ads&&!resolved;
        const unsigned effects=resolved?weapon_effects(&current)&bf2oe_lens_effect::All:0;
        mcxWorld.wanted=effects&&(current_mcx_optic(current)==bf2oe_mcx_optic::Combined||
            (boundary&&(effects&bf2oe_lens_effect::PostProcessing)));
        if(mcxWorld.wanted)mcxWorld.current=bf2oe_mcx_scene::owner(current);
    }
    if(!mcxWorld.wanted&&(boundary||!mcxWorld.retryAtWeapon))return;
    if(!boundary){
        if(r6bridge::WorldDepthClearSupported()&&!worldBoundarySeen&&!mcxWorld.allowEarlyScan)return;
        // Check current projected POSITION before treating this draw as the
        // beginning of first-person geometry. A transparent first draw seals
        // the fallback; a later opaque draw cannot reconstruct the world.
        float projection[8];lens::Ref<IDirect3DVertexShader9> vs;
        if(FAILED(auxiliary->GetVertexShaderConstantF(80,projection,2))||
           !first_person_rows(projection,projection+4,near_view_check(nearViewActive))||FAILED(auxiliary->GetVertexShader(vs.out()))||
           !vs.p||!staticFacts.shader(vs.p).position78)return;
        receipt.snapshot="opaque_fallback_rejected";
        mcxWorld.done=true;
        DWORD blend=0,zwrite=0,z=0;
        if(FAILED(auxiliary->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend))||blend||
           FAILED(auxiliary->GetRenderState(D3DRS_ZWRITEENABLE,&zwrite))||!zwrite||
           FAILED(auxiliary->GetRenderState(D3DRS_ZENABLE,&z))||z!=D3DZB_TRUE||
           !bf2oe_capture_projection::packed24(auxiliary))return;
        bf2oe_fov_probe::Sample current{};
        if(!fov_query(current)||!current.ads||!current.player||!current.actor||!current.weapon||!current.zoom||
           (!mcxWorld.retryAtWeapon&&bf2oe_mcx_scene::owner(current)!=mcxWorld.current)||
           current_mcx_optic(current)!=bf2oe_mcx_optic::Combined||!(weapon_effects(&current)&bf2oe_lens_effect::All))return;
        mcxWorld.current=bf2oe_mcx_scene::owner(current);mcxWorld.wanted=true;
    }
    mcxWorld.done=true;
    const bool saved=mcxWorld.capture(auxiliary,frameSerial);
    mcxWorld.capturedAtBoundary=saved&&boundary;
    receipt.snapshot=saved?(boundary?"world_clear":"opaque_fallback"):"capture_failed";
    if(saved)receipt.base={uintptr_t(mcxWorld.target.p),uintptr_t(mcxWorld.depth.p),mcxWorld.viewport};
    ++gates[saved?(boundary?"mcx_world_before_weapon_depth":"mcx_world_before_opaque_1P"):"mcx_world_snapshot_failed"];
}
bool Device::world_heat_device() const noexcept {
    if(shaderReduxWorldRegistered.load())
        return shaderReduxClear.owned()&&shaderReduxVerifiedFrame!=frameSerial&&
            primarySceneDevice==this&&!resetPending;
    // A direct DXVK device can carry the same typed world draws and native
    // world clear. Never infer a world boundary from a generic Z clear.
    return auxiliaryNative||(auxiliary==real&&real&&!resetPending&&r6bridge::WorldThermalSupported());
}

bool Device::world_heat_boundary() const noexcept {
    return shaderReduxWorldRegistered.load()?shaderReduxHeatBoundary:worldBoundarySeen;
}

bool Device::world_heat_mask_ready() const noexcept {
    return shaderReduxWorldRegistered.load()?shaderReduxMaskDomain.color!=0:worldBoundarySeen;
}

bf2oe_v1_clear::Domain Device::shaderredux_clear_domain(IDirect3DDevice9* device) const noexcept {
    bf2oe_v1_clear::Domain domain{};
    if(device!=real||auxiliary!=real||primarySceneDevice!=this||!gameSceneBegun||resetPending||replacing)
        return domain;
    coverage::Ref<IDirect3DSurface9> rt,ds;
    if(FAILED(device->GetRenderTarget(0,rt.out()))||!rt.p||
       FAILED(device->GetDepthStencilSurface(ds.out()))||!ds.p||
       FAILED(device->GetViewport(&domain.viewport)))return {};
    domain.device=reinterpret_cast<std::uintptr_t>(device);
    domain.color=reinterpret_cast<std::uintptr_t>(rt.p);
    domain.depth=reinterpret_cast<std::uintptr_t>(ds.p);
    domain.thread=GetCurrentThreadId();
    return domain;
}

void Device::shaderredux_world_clear(unsigned stage,IDirect3DDevice9* device,std::uint64_t frame,HRESULT hr) {
    const auto domain=shaderredux_clear_domain(device);
    if(stage==bf2oe_shaderredux_stage::AfterWorldClear){
        shaderReduxClear.after(frame,hr,domain);
        return;
    }
    if(!shaderReduxClear.before(frame,hr,domain)||shaderReduxHeatBoundary||!world_mask_available()||
       !world_heat_device()||!r6bridge::WorldThermalSupported()||!world_heat_requested()||
       !worldHeat.pending()||(worldMaskEffect!=bf2oe_lens_effect::Thermal&&!worldEnemyDrawn))return;
    shaderReduxHeatStaged=prepare_world_heat();
    if(captureDisabled)shaderReduxClear.reject();
}

bool Device::prepare_world_heat(){
    replacing=true;
    const auto result=worldHeat.before_world_clear(auxiliary);
    replacing=false;
    auto& diag=performance.frame().diagnostic.thermal;
    if(!result.restored){
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(result.stage,result.hr);
    }else if(++gates[result.stage]==1){
        report_mode(result.stage,result.hr);
    }
    if(!result.ready||!result.restored){diag.replayFailure=result.stage;return false;}
    diag.maskState=!std::strcmp(result.stage,"world_heat_cold_frame_ready")?"cold":
        !std::strcmp(result.stage,"world_heat_fire_frame_ready")?"fire_only":
        !std::strcmp(result.stage,"world_heat_partial_frame_ready")?"world_partial":"world";
    return true;
}

bool Device::finish_shaderredux_world_clear(HRESULT hr,const bf2oe_v1_clear::Domain& entered) {
    using bf2oe_v1_clear::Finish;
    const bool seen=shaderReduxClear.seen();
    const auto returned=seen&&hr==S_OK?shaderredux_clear_domain(real):bf2oe_v1_clear::Domain{};
    const auto outcome=shaderReduxClear.finish(hr,returned);
    auto& frame=performance.frame();
    auto& diag=frame.diagnostic.thermal;
    const bool verified=outcome!=Finish::Rejected;
    if(verified){
        shaderReduxHeatBoundary=true;
        nearViewActive=true;
        diag.boundarySource="v1";
        diag.boundaryOutcome=outcome==Finish::OwnerVerified?"owner_verified":"confirmed";
        const bf2oe_scene::Domain proved{returned.color,returned.depth,returned.viewport};
        frame.sceneReceipt.boundary(hr,bf2oe_scene::Snapshot::read(auxiliary,&proved),configuredDebugHotkeys);
        if(outcome==Finish::OwnerVerified){
            shaderReduxVerifiedFrame=frameSerial;
            report("shaderredux_world_device_verified_via_forwarded_clear");
        }else if(shaderReduxHeatStaged){
            shaderReduxMaskDomain=returned;
            diag.maskReady=true;
            if(++gates["shaderredux_world_heat_confirmed"]==1)report_mode("shaderredux_world_heat_confirmed");
        }
    }else if(seen||(shaderReduxMaskDomain.color&&shaderReduxMaskDomain.color==entered.color&&
                   shaderReduxMaskDomain.depth==entered.depth)){
        // before_world_clear can already have closed the draw queue. Invalidate
        // its result explicitly; an ordinary depth notification is insufficient.
        shaderReduxHeatBoundary=true;
        shaderReduxMaskDomain={};
        worldHeat.discard_frame();
        diag.maskReady=false;
        diag.maskState="none";
        diag.boundarySource="v1";
        diag.boundaryOutcome=hr==S_OK?"rejected":"failed";
        frame.sceneReceipt.boundary(hr==S_OK?S_FALSE:hr,{},configuredDebugHotkeys);
    }else if(worldHeatAds){
        worldHeat.other_depth_clear(auxiliary);
    }
    shaderReduxHeatStaged=false;
    return verified;
}

HRESULT Device::Clear(DWORD count,const D3DRECT* rects,DWORD flags,D3DCOLOR color,float depth,DWORD stencil){
    if(!(flags&(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER)))
        return real->Clear(count,rects,flags,color,depth,stencil);
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const bool modelClear=!replacing&&modelPass.invalidate_on_clear(auxiliary,flags);
    if((flags&D3DCLEAR_ZBUFFER)&&(modelClear||!modelPass.ready()))nearViewActive=false;
    auto& receipt=performance.frame().sceneReceipt;
    if(configuredDebugHotkeys&&!replacing&&!count&&!rects&&flags==D3DCLEAR_ZBUFFER&&depth==1.f)
        motionSchedule.fullDepthCandidate();
    if(!r6bridge::InWorldDepthClear()||count||rects||flags!=D3DCLEAR_ZBUFFER||depth!=1.f){
        if(!replacing&&(modelClear||!modelPass.ready()))receipt.sceneValid=false;
        if(!replacing&&(flags&D3DCLEAR_TARGET)){
            if(sceneColor.p){
                coverage::Ref<IDirect3DSurface9> bound;
                if(FAILED(auxiliary->GetRenderTarget(0,bound.out()))||bound.p==sceneColor.p)sceneColor.reset();
            }
            mcxWorld.invalidate_bound(auxiliary);
        }
        const bool fullDepth=!count&&!rects&&flags==D3DCLEAR_ZBUFFER&&depth==1.f;
        bf2oe_v1_clear::Domain entered{};
        bool trackV1=false;
        const bool motionBoundary=configuredDebugHotkeys&&motionSchedule.active();
        if(fullDepth&&(mode!=LensMode::Off||motionBoundary)&&!replacing&&shaderReduxWorldRegistered.load()&&
           !shaderReduxClear.active()&&(!shaderReduxHeatBoundary||shaderReduxMaskDomain.color)){
            entered=shaderredux_clear_domain(real);
            if(entered.device)trackV1=shaderReduxClear.begin(frameSerial,entered);
        }
        if(!replacing&&worldHeatAds){
            if((flags&D3DCLEAR_TARGET)&&worldHeat.other_color_clear(auxiliary)){
                shaderReduxMaskDomain={};
                auto& heat=performance.frame().diagnostic.thermal;
                heat.maskReady=false;heat.maskState="none";
            }
            if(!trackV1&&(flags&D3DCLEAR_ZBUFFER))worldHeat.other_depth_clear(auxiliary);
        }
        const HRESULT native=real->Clear(count,rects,flags,color,depth,stencil);
        const bool verifiedWorld=trackV1&&finish_shaderredux_world_clear(native,entered);
        if(verifiedWorld&&motionBoundary&&gameSceneBegun&&!resetPending&&(auxiliaryNative||auxiliary==real))
            motionSchedule.boundary(auxiliary,native,effect_scalar,auxiliaryNative?"forwarded_native":"forwarded_passthrough");
        if(fullDepth&&!replacing&&mode!=LensMode::Off&&gameSceneBegun&&!resetPending&&
           (verifiedWorld||!modelPass.ready()))
            modelPass.boundary(auxiliary,native,verifiedWorld);
        if(!replacing&&manualCapture.active()&&(flags&D3DCLEAR_ZBUFFER))
            manualCapture.aperture_clear(auxiliary,native,fullDepth,verifiedWorld);
        return native;
    }
    auto& heat=performance.frame().diagnostic.thermal;
    heat.boundarySource="stock";
    if(worldBoundarySeen){
        sceneColor.reset();mcxWorld.invalidate_bound(auxiliary);worldHeat.discard_frame();
        heat.maskReady=false;heat.maskState="none";
    }
    else if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&!shaderReduxWorldRegistered.load()&&
            world_heat_device()&&r6bridge::WorldThermalSupported()&&
            worldHeat.pending()&&world_heat_requested()&&
            (worldMaskEffect==bf2oe_lens_effect::Thermal||worldEnemyDrawn)){
        heat.maskReady=prepare_world_heat();
    }
    const bool firstWorldBoundary=!worldBoundarySeen;
    worldBoundarySeen=true;
    const HRESULT hr=real->Clear(count,rects,flags,color,depth,stencil);
    heat.boundaryOutcome=hr!=S_OK?"failed":firstWorldBoundary?"confirmed":"duplicate";
    if(firstWorldBoundary&&!replacing&&mode!=LensMode::Off&&gameSceneBegun&&!resetPending)
        modelPass.boundary(auxiliary,hr,true);
    if(!replacing&&manualCapture.active())manualCapture.aperture_clear(auxiliary,hr,true,firstWorldBoundary);
    if(motionSchedule.active()&&gameSceneBegun&&!replacing&&!resetPending&&(auxiliaryNative||auxiliary==real))
        motionSchedule.boundary(auxiliary,hr,effect_scalar,auxiliaryNative?"renderer_native":"renderer_passthrough");
    if(hr!=S_OK){
        // RendDX9 can keep drawing after this clear fails. Discard the staged
        // world evidence and keep collection closed for the rest of this frame.
        sceneColor.reset();
        mcxWorld.done=true;
        mcxWorld.valid=mcxWorld.capturedAtBoundary=false;
        worldHeat.discard_frame();
        heat.maskReady=false;heat.maskState="none";
    }else if(firstWorldBoundary){
        nearViewActive=gameSceneBegun&&!replacing&&auxiliaryNative;
        // Record the live main-view target even without thermal. This is only
        // a surface/viewport receipt, with no copied pixels or GPU work.
        if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&auxiliaryNative&&(performance.recording()||manualCapture.active()||resetTrace.waiting)){
            if(FAILED(auxiliary->GetViewport(&sceneViewport))||
               FAILED(auxiliary->GetRenderTarget(0,sceneColor.out())))sceneColor.reset();
        }
        receipt.sceneRecorded=sceneColor.p!=nullptr;
    }
    const bool observe=hr==S_OK&&firstWorldBoundary&&gameSceneBegun&&!replacing&&auxiliaryNative&&
        !resetPending&&(resetTrace.waiting||performance.recording()||manualCapture.active()||worldHeatAds);
    const bf2oe_scene::Domain recorded{uintptr_t(sceneColor.p),0,sceneViewport};
    receipt.boundary(hr,observe?bf2oe_scene::Snapshot::read(auxiliary,receipt.sceneRecorded?&recorded:nullptr):bf2oe_scene::Snapshot{},configuredDebugHotkeys);
    if(resetTrace.waiting){
        receipt.stamp(resetTrace,frameSerial,uintptr_t(real),uintptr_t(auxiliary),uintptr_t(this),configuredDebugHotkeys);
        if(!resetTrace.resources&&receipt.recovery(resetTrace)){
            resetTrace.resources=true;
            scene_event("lens_primary_world_resources",resetTrace.attempt,hr,{receipt.scene,receipt.back});
        }
    }
    if(SUCCEEDED(hr)&&firstWorldBoundary)observe_mcx_world(true);
    return hr;
}
// Only a current, independently confirmed screen overlay can reject
// inference. Explicit Texture1 markers and direct glass do not use this gate.
static bool suppress_screen_hole(Device& device,const bf2oe_fov_probe::Sample& current,unsigned sight){
    if(sight!=bf2oe_hud_gui::NativeAim&&sight!=bf2oe_hud_gui::DedicatedMain&&sight!=bf2oe_hud_gui::GeometryOnly)return false;
    const auto overlay=bf2oe_sight_render::fullscreen(uintptr_t(&device),current.actor,current.weapon,current.zoom,current.level);
    if(!overlay.instance||!bf2oe_model::still_displayed({overlay.instance,overlay.mesh,overlay.lod,overlay.revision},current))
        return false;
    auto& receipt=device.performance.frame().sceneReceipt;
    receipt.lens.sight=sight;
    receipt.lens.fullscreen=true;
    receipt.lens.reject("confirmed_fullscreen");
    device.manualCapture.model_stage("confirmed_fullscreen");
    return true;
}

bool Device::draw_model_optic(const coverage::DrawArgs& draw,const r6bridge::Token& token,
                              const r6bridge::MaterialSnapshot& material,bool solid,masked_zoom::Replay* replay,bf2oe_model::Attachment link,const bf2oe_fov_probe::Sample* observed){
    if(mode==LensMode::Off||modelPass.attempted||resetPending||extentResetPending||!gameSceneBegun||replacing||
       frameComposited||(reticleClip.valid&&reticleClip.frame==frameSerial)||
       material.format<5||draw.type!=D3DPT_TRIANGLELIST||
       draw.base<0||draw.minimum||!r6bridge::ConsumedCurrent(token))return false;
    if(solid){
        if(material.alpha||material.classification!=r6bridge::MaterialClass::KnownReject||
           material.reason!=r6bridge::MaterialReason::AlphaMismatch||
           !bf2oe_model::catalog.possibleTube(draw.vertices,draw.primitives))return false;
    }else if(material.alpha!=1||!(bf2oe_material::eligible(material)||bf2oe_material::probe_unknown_technique(material))||
             !bf2oe_model::catalog.possible(draw.vertices,draw.primitives))return false;
    bf2oe_fov_probe::Sample current{};
    if(observed)current=*observed;
    else if(!fov_query(current)||!current.ads||!current.level)return false;
    bf2oe_model::Observation proof;
    const auto domain=bf2oe_scene::Snapshot::read(auxiliary);
    if(!modelPass.owns(domain)){
        manualCapture.model_stage("model_target_unavailable");return false;
    }
    const auto& v=domain.bound.vp;
    if(solid){
        bf2oe_model::Displayed live{};
        if(!r6bridge::DisplayedOpticLod(token,current.weapon,live.instance,live.mesh,live.lod,&link))return false;
        ++performance.frame().sceneReceipt.lens.candidates;
    }
    const auto child=link.path[0];
    auto geometryOwner=current;
    if(child)geometryOwner.weapon=child;
    bf2oe_model::observe_segment(proof,geometryOwner,uintptr_t(this),v.Width,v.Height,UINT(draw.base),draw.vertices,draw.primitives);
    if(!proof.selection.sharedSegment&&proof.selection.otherFaces&&current_mcx_optic(current)==bf2oe_mcx_optic::Base)
        proof.selection.use_alternate();
    const auto& a=proof.selection.anchor;
    // The tube gives the optical axis. A separate coaxial overlay identifies
    // the first safe pre-reticle draw, after the remaining opaque geometry.
    const bool tube=a.role==bf2oe_model::Role::Tube;
    const bool lateTube=tube&&proof.selection.overlay.role==bf2oe_model::Role::Flat;
    if(solid?(!tube||(lateTube&&!proof.selection.eyeFaces)):(tube&&!lateTube))return false;
    const auto& segment=lateTube&&!solid?proof.selection.overlay:a;
    // The current vertex shader is the projection for an identified glass
    // surface. Only an inferred hole needs the separate camera projection.
    const bool opticalMaterial=a.matchedFaces;
    const auto sight=ads_reticle_sight(current);
    const bool reacquire=(tube||a.role==bf2oe_model::Role::Ring)&&
        !std::strcmp(proof.status,"queued_projection_mismatch")&&
        modelPass.axisHistory.matches(proof,current,sight,frameSerial,domain.bound);
    auto& evidence=performance.frame().sceneReceipt.lens;
    evidence.attachmentDepth=link.depth;evidence.role=unsigned(a.role);evidence.sight=sight;
    const bool surface=proof.glass(opticalMaterial)&&!solid;
    if(a.filled&&!a.matchedFaces&&surface&&!bf2oe_hud_gui::geometry_optic(sight,current_mcx_optic(current)))return false;
    if(child&&(!bf2oe_hud_gui::geometry_optic(sight,current_mcx_optic(current))||
       (!surface&&!tube&&a.role!=bf2oe_model::Role::Ring&&!(a.role==bf2oe_model::Role::Flat&&proof.selection.guideCount))))return false;
    // Unconfirmed overlays can be decals. Only use their projected position
    // to guide the depth search, never its bounding rectangle as coverage.
    const auto* previous=a.role==bf2oe_model::Role::Flat&&!proof.pixel.valid?
        modelPass.recent(proof,current,sight,frameSerial):nullptr;
    const bool flatHint=!surface&&!solid&&a.role==bf2oe_model::Role::Flat&&
        (proof.pixel.valid||previous)&&bf2oe_hud_gui::geometry_optic(sight,current_mcx_optic(current));
    if(!surface&&((!proof.seed()&&!reacquire&&!flatHint)||!modelPass.ready()||!modelPass.clear.bound.matches(domain.bound))){
        evidence.reject(proof.status);manualCapture.model_stage(proof.status);return false;
    }
    if(segment.base!=UINT(draw.base)||segment.vertices!=draw.vertices||segment.faces!=draw.primitives||
       !r6bridge::MatchesOpticSegment(token,proof.instance,proof.mesh,proof.lod,segment.slot,segment.base,
                                    segment.vertices,segment.faces,draw.first,solid)||
       proof.revision!=bf2oe_sight::Revision(proof.mesh)){
        evidence.reject("draw_or_revision_mismatch");manualCapture.model_stage("draw_or_revision_mismatch");return false;
    }
    // Instance and role are proved independently of the technique label.
    // Reject the same mesh's depth-only, additive and color-disabled passes.
    DWORD blend=0,zwrite=0,dest=0,color=0,z=0;
    if(auxiliary->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend)!=S_OK||
       auxiliary->GetRenderState(D3DRS_ZWRITEENABLE,&zwrite)!=S_OK||
       (solid?(blend||auxiliary->GetRenderState(D3DRS_ZENABLE,&z)!=S_OK||z!=D3DZB_TRUE):
               (!blend||zwrite||auxiliary->GetRenderState(D3DRS_DESTBLEND,&dest)!=S_OK||
        (dest!=D3DBLEND_INVSRCALPHA&&(!surface||dest==D3DBLEND_ONE))))||
       auxiliary->GetRenderState(D3DRS_COLORWRITEENABLE,&color)!=S_OK||(color&7)!=7){
        evidence.reject("not_optical_color_pass");manualCapture.model_stage("not_optical_color_pass");return false;
    }
    if(tube||a.role==bf2oe_model::Role::Ring){
        if(!child&&(lateTube||!proof.selection.eyeFaces)&&suppress_screen_hole(*this,current,sight))return false;
        // Require independent sight identity. Only the observed aperture
        // sets the pixel extent, never the diameter of the model.
        if(bf2oe_hud_gui::geometry_sight(sight)!=bf2oe_hud_gui::NativeAim&&sight!=bf2oe_hud_gui::DedicatedMain){
            manualCapture.model_stage("frame_needs_optical_sight");return false;
        }
    }
    if((sight&&!bf2oe_hud_gui::geometry_optic(sight,current_mcx_optic(current)))||
       !r6bridge::ConsumedCurrent(token))return false;
    auto& plan=performance.frame().sceneReceipt;
    if(!plan.candidateOrdinal)plan.candidateOrdinal=plan.indexedDraws;
    // A weak overlay supplies a guide only. It cannot consume the interval.
    if(flatHint){
        modelPass.offer_plane(proof,current,sight,plan.indexedDraws,previous);
        return false;
    }
    if(!surface&&!reacquire)modelPass.remember_axis(proof,current,sight,frameSerial);
    // The original solid draw is still bound. Project the actual inner
    // loop now, but let a later glass or marked draw win before HUD.
    bf2oe_model::Aperture cap{};
    if(solid&&proof.selection.eyeFaces&&proof.seed()&&proof.near_axis()){
        replacing=true;
        cap=modelPass.surface(auxiliary,proof,draw,domain.bound,liveCapture,liveBounds,maximumExtentPercent,
                              false,current,sight,frameSerial);
        replacing=false;
        if(!cap.restored)return consume_aperture(cap,domain.bound,current,sight,"model_frame_cap",replay,&draw);
    }
    if(solid&&lateTube&&!cap.ready)return false;
    if(solid&&!reacquire&&(lateTube||(domain.bound.color==domain.back&&reticleScopeInstalled&&ads_reticle_active()))){
        modelPass.pending={{{current.player,current.actor,current.weapon,current.zoom,current.level,sight},
            {proof.instance,proof.mesh,proof.lod,proof.revision,link},UINT(proof.pixel.x),UINT(proof.pixel.y),plan.indexedDraws},cap};
        if(cap.ready)modelPass.attempted=false;
        manualCapture.model_stage(lateTube?"frame_cap_waiting_overlay":cap.ready?"frame_cap_waiting_hud":"tube_waiting_hud");
        return false;
    }
    if(lateTube&&!solid){
        const auto& pending=modelPass.pending;
        if(pending.cap.ready&&pending.owner.matches(current,sight)&&pending.model.instance==proof.instance&&
           pending.model.mesh==proof.mesh&&pending.model.lod==proof.lod&&pending.model.revision==proof.revision&&
           pending.model.link.same(link)){
            cap=pending.cap;modelPass.attempted=true;
        }
    }
    auto& timing=plan.modelTiming;
    if(configuredDebugHotkeys){
        timing.note(current.weapon,current.zoom,current.level,proof.lod);
        timing.matchQpc=bf2oe_scene::now();
    }
    manualCapture.model_stage("matched_current_segment");
    replacing=true;
    const auto mask=cap.ready?cap:surface?
        modelPass.surface(auxiliary,proof,draw,domain.bound,liveCapture,liveBounds,maximumExtentPercent,opticalMaterial,current,sight,frameSerial):
        reacquire?modelPass.opening(auxiliary,{reinterpret_cast<IDirect3DSurface9*>(domain.bound.color),
            reinterpret_cast<IDirect3DSurface9*>(domain.bound.depth),v,modelPass.axisHistory.x,
            modelPass.axisHistory.y,maximumExtentPercent,false,true}):
        modelPass.draw(auxiliary,proof,maximumExtentPercent);
    replacing=false;
    auto& receipt=performance.frame().sceneReceipt;
    receipt.blend=blend;receipt.zwrite=zwrite;
    const char* path=cap.ready?"model_frame_cap":reacquire?"current_depth_reacquired":lateTube?"model_tube_before_overlay":proof.selection.sharedSegment?"model_shared_pane":solid?"model_opaque_tube":a.role==bf2oe_model::Role::Ring?"model_open_ring":
        a.role==bf2oe_model::Role::Dual?"model_eye_pane":"model_native_glass";
    const bf2oe_model::Displayed clipSource{proof.instance,proof.mesh,proof.lod,proof.revision,link};
    if(!consume_aperture(mask,domain.bound,current,sight,path,replay,&draw,false,(child||a.filled)?&clipSource:nullptr))
        return false;
    if(configuredDebugHotkeys)timing.submitQpc=bf2oe_scene::now();
    manualCapture.model_stage("gpu_submitted");
    ++gates["model_optic_gpu_submitted"];
    return true;
}

static bf2oe_reticle_clip::Key aperture_key(const bf2oe_scene::Domain& domain,
    const bf2oe_fov_probe::Sample& current,const coverage::DrawArgs* draw){
    bf2oe_reticle_clip::Key key{current.player,current.actor,current.weapon,current.zoom};
    if(draw){
        key[8]=draw->type;key[9]=draw->base;key[10]=draw->minimum;key[11]=draw->vertices;
        key[12]=draw->first;key[13]=draw->primitives;
    }
    const auto& v=domain.vp;
    key[14]=v.X;key[15]=v.Y;key[16]=v.Width;key[17]=v.Height;
    key[20]=domain.color;key[21]=domain.depth;
    return key;
}

bool Device::publish_aperture_clip(const bf2oe_model::Aperture& mask,const bf2oe_scene::Domain& domain,
    const bf2oe_fov_probe::Sample& current,const bf2oe_reticle_clip::Key& key,unsigned sight,bool sidePane,
    const bf2oe_model::Displayed* clipSource){
    if(!reticleScopeInstalled||!(configuredEffects&bf2oe_lens_effect::AdsReticleClip)||
       !bf2oe_hud_gui::clip_matches(sight,sidePane))return false;
    const auto& v=domain.vp;
    if(!reticleClip.publish(auxiliary,key,frameSerial,v.Width,v.Height,v,maximumExtentPercent,
                           {},mask.pixels,mask.bounds,mask.rows,{}))return false;
    ++performance.frame().diagnostic.hudPublished;
    reticleClip.sight=sight;reticleClip.level=current.level;
    clipModel={};
    if(clipSource)clipModel=*clipSource;
    else if(mask.competition){
        const auto& h=modelPass.history;
        clipModel={h.instance,h.mesh,h.lod,h.revision};
    }else if(mask.rows&&modelPass.binding.sight)clipModel=modelPass.displayed;
    reticleClip.alone=true;
    seekLateSidePane=false;
    return true;
}

void Device::capture_late_side_clip(const coverage::DrawArgs& draw,const bf2oe_scene::Domain& domain,
    const bf2oe_fov_probe::Sample& current,unsigned sight,const bf2oe_model::Displayed& clipSource){
    // The earlier glass can still be used by thermal replay. Keep these
    // targets separate and never replace its color or camera authorization.
    seekLateSidePane=false;
    auto* color=reinterpret_cast<IDirect3DSurface9*>(domain.color);
    auto* depth=reinterpret_cast<IDirect3DSurface9*>(domain.depth);
    const live_mask_capture::ModelDraw source{};
    replacing=true;
    const auto captured=live_mask_capture::capture(auxiliary,lateSideCapture,draw,false,color,depth,1,
        live_mask_capture::FailPoint::none,&source,&lateSideBounds);
    replacing=false;
    if(!captured.restored){
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
        gate("late_side_clip_restore_failed",captured.hr);return;
    }
    if(!captured.captured||FAILED(captured.hr))return;
    const bf2oe_model::Aperture mask{true,true,S_OK,lateSideCapture.texture.p,
                                     lateSideBounds.levels.back()->texture.p,false};
    if(publish_aperture_clip(mask,domain,current,aperture_key(domain,current,&draw),sight,true,&clipSource)){
        ++performance.frame().diagnostic.markerSelected;
        manualCapture.model_stage("late_side_reticle");
    }
}

bool Device::consume_aperture(const bf2oe_model::Aperture& mask,const bf2oe_scene::Domain& domain,
    const bf2oe_fov_probe::Sample& current,unsigned sight,const char* path,masked_zoom::Replay* prepared,
    const coverage::DrawArgs* draw,bool sidePane,const bf2oe_model::Displayed* clipSource){
    if(!mask.restored){
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
        gate("model_optic_restore_failed",mask.hr);return false;
    }
    if(!mask.ready||!mask.pixels||!mask.bounds||FAILED(mask.hr)){
        manualCapture.model_stage("aperture_unavailable");return false;
    }
    const auto effects=weapon_effects(&current);
    const auto& v=domain.vp;
    auto* target=reinterpret_cast<IDirect3DSurface9*>(domain.color);
    auto* depth=reinterpret_cast<IDirect3DSurface9*>(domain.depth);
    auto& frame=performance.frame();auto& diag=frame.diagnostic;
    auto& receipt=frame.sceneReceipt;
    const auto key=aperture_key(domain,current,draw);
    frame.selectedKey=key;++selected;++frame.count[bf2oe_perf::SelectedNew];
    receipt.maskStage=!draw?"before_hud":!std::strcmp(path,"model_opaque_tube")?"after_opaque":
        !std::strcmp(path,"model_tube_before_overlay")?"before_overlay":"before_surface";
    receipt.maskOrdinal=receipt.indexedDraws;
    if(!receipt.candidateOrdinal)receipt.candidateOrdinal=receipt.maskOrdinal;
    receipt.supportDraws=modelPass.hintCount;
    auto& evidence=receipt.lens;
    evidence.select(mask.channels);
    if(mask.channels)std::memcpy(evidence.slots,mask.slots,sizeof evidence.slots);
    evidence.sight=sight;evidence.limit=(std::min)(v.Width,v.Height)*maximumExtentPercent/100;
    if(clipSource)evidence.attachmentDepth=clipSource->link.depth;
    auto& multi=modelPass.competing;
    auto* winner=mask.competition?multi.winners[multi.previous].texture.p:nullptr;
    if(performance.manual_window()&&!manualCapture.active()){
        replacing=true;
        const bool restored=lensSummary.issue(auxiliary,mask.pixels,mask.bounds,winner,mask.rows,v.Width,v.Height,
            evidence.limit,performance.sample_serial(),evidence);
        replacing=false;
        if(!restored){
            captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
            gate("lens_summary_restore_failed",E_FAIL);return false;
        }
    }
    if(manualCapture.active())manualCapture.selected_mask(auxiliary,mask.pixels,mask.bounds,mask.rows,
                                                          v.Width,v.Height,maximumExtentPercent,winner);
    receipt.mask=path;frameEligible=true;acceptedEver=true;currentLiveMask=true;currentLiveFrame=frameSerial;
    // Snapshot the original, unscaled aperture before applying any effect.
    // Clip authorization is separate from magnification, heat and highlight.
    // An ordinary BF2OELENS tag proves a lens, not its association with SIDE.
    if(!sidePane&&bf2oe_hud_gui::side_sight(sight)&&reticleScopeInstalled&&
       (configuredEffects&bf2oe_lens_effect::AdsReticleClip)&&
       !(reticleClip.valid&&reticleClip.frame==frameSerial))seekLateSidePane=true;
    publish_aperture_clip(mask,domain,current,key,sight,sidePane,clipSource);
    bool magnify=(effects&bf2oe_lens_effect::Magnification)!=0;
    float ratio=configuredRatio;
    bool paired=false;
    if(mode==LensMode::Normal){
        if(effectArmed&&(!magnify||effectPlayer!=current.player||effectActor!=current.actor||
           effectWeapon!=current.weapon||pairedZoom!=current.zoom||pairedLevel!=current.level))clear_effect();
        const int camera=magnify?effect_mode():0;
        magnify=magnify&&effect_query(9,&current);
        if(magnify&&camera==2)magnify=effect_query(6,&current);
        else if(magnify&&camera==1){
            // An inferred hole can be empty on the GPU. It may use the
            // original field of view but must never arm the camera by itself.
            if(mask.cameraSurface&&effect_query(1,&current)){
                effectArmed=true;effectPlayer=current.player;effectActor=current.actor;
                effectWeapon=current.weapon;pairedZoom=current.zoom;pairedLevel=current.level;
                paired=effect_query(2,&current)&&effect_ratio(current,ratio);
                magnify=paired;
            }else if(effectArmed){
                magnify=effect_query(2,&current)&&effect_ratio(current,ratio);
                paired=magnify;
            }
        }else magnify=false;
        diag.normalAdmission=magnify?"current_camera_admitted":"no_zoom_admission";
    }
    if(paired){pairedFrame=frameSerial;pairedTick=GetTickCount();}
    if(!magnify)ratio=1.f;
    diag.finalFov=!magnify?"no_magnification":paired?"paired_admitted":"original_fov";
    const bool thermal=(effects&bf2oe_lens_effect::Thermal)!=0;
    const bool highlight=!thermal&&(effects&bf2oe_lens_effect::EnemyHighlight)!=0;
    diag.thermal.requested|=thermal;diag.thermal.highlightRequested|=highlight;
    masked_zoom::Settings settings{};
    bool neutral=false;
    if(thermal||highlight){
        const bool enemyOnly=highlight||configuredThermalEnemyOnly;
        const char* why=nullptr;
        if(worldMaskEffect!=(thermal?bf2oe_lens_effect::Thermal:bf2oe_lens_effect::EnemyHighlight))
            why="world_heat_view_effect_unavailable";
        else if(enemyOnly&&!worldEnemyTeam)why="world_heat_local_team_unverified";
        else if(!world_heat_mask_ready())why="world_heat_no_confirmed_boundary";
        else if(enemyOnly&&!worldEnemyDrawn)why="world_heat_no_enemy_draw";
        else if(enemyOnly&&worldEnemyTeam!=
                effect_scalar(bf2oe_lens_effect::EnemyTeamRequest,current.player,current.actor,current.weapon))
            why="world_heat_team_changed";
        else settings.heat=worldHeat.texture(target,v,why);
        if(!settings.heat)diag.thermal.note_consumer_denial(why);
        if(thermal&&!settings.heat){
            settings.heat=worldHeat.neutral_texture(auxiliary);
            neutral=settings.heat!=nullptr;
        }
        settings.thermal=thermal&&settings.heat;
        settings.enemyHighlight=highlight&&settings.heat;
        settings.thermalStyle=configuredThermalStyle;
        if(thermal){
            const unsigned packet=effect_scalar(bf2oe_lens_thermal::Request,
                current.player,current.actor,current.weapon);
            const bf2oe_lens_thermal::Style style=bf2oe_lens_thermal::decode(packet);
            if((packet&bf2oe_lens_thermal::PacketMask)==bf2oe_lens_thermal::PacketTag&&
               bf2oe_lens_thermal::encode(style)==packet)settings.thermalStyle=style;
        }
        if(settings.enemyHighlight){
            const unsigned packed=effect_scalar(bf2oe_lens_effect::EnemyColorRequest);
            settings.enemyColor=(packed>>24)==(bf2oe_lens_effect::EnemyColorTag>>24)?
                packed&0xffffffu:bf2oe_lens_effect::DefaultEnemyColor;
        }
    }
    if(!magnify&&!settings.heat){
        manualCapture.model_stage(reticleClip.valid&&reticleClip.frame==frameSerial?"reticle_only":"mask_only");
        return false;
    }
    const std::array<uint32_t,4> ownerKey{current.player,current.actor,current.weapon,current.zoom};
    if((settings.heat&&mcxWorld.capturedAtBoundary)||current_mcx_optic(current)==bf2oe_mcx_optic::Combined)
        settings.worldScene=mcxWorld.get(frameSerial,ownerKey,target,depth,v);
    settings.centerX=v.X+v.Width*.5f-.5f;settings.centerY=v.Y+v.Height*.5f-.5f;
    settings.ratio=ratio;settings.maximumExtentPercent=maximumExtentPercent;
    settings.spatialPercent=magnify?spatialTransitionPercent:0;
    settings.liveBounds=mask.bounds;settings.seedRows=mask.rows;
    const int scale=magnify?configuredRegionScalePercent:0;
    if(settings.heat&&r6bridge::ThermalPostSupported())prepared=&thermalPostReplay;
    const bool recordComposite=performance.enabled()||resetTrace.waiting;
    if(recordComposite){
        diag.lastComposite.begin(frameSerial,unsigned(mode),key,current);
        diag.submittedLensRatio=ratio;
    }
    receipt.composite=domain;receipt.baseUsed=settings.worldScene!=nullptr;
    replacing=true;
    const auto result=[&](){
        bf2oe_perf::Timer timing(frame,bf2oe_perf::Composite);
        return masked_zoom::render_gpu_data(auxiliary,zoom,mask.pixels,v.Width,v.Height,
            {0,0,v.Width,v.Height},{target,depth,v,true},settings,scale,masked_zoom::FailPoint::none,prepared);
    }();
    replacing=false;
    if(recordComposite){
        diag.lastComposite.complete(result.drawn,result.restored,uint32_t(result.hr),result.stage);
        diag.lastComposite.maskPath=result.maskPath;diag.lastComposite.regionPercent=scale;
        diag.lastComposite.edgeReserve=result.edgeReserve;diag.lastComposite.largeReserve=result.largeReserve;
    }
    if(!result.restored){
        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
        gate("model_composite_restore_failed",result.hr);return false;
    }
    if(!result.drawn||FAILED(result.hr)){gate(result.stage,result.hr);return false;}
    diag.thermal.note_submission(settings.thermal,settings.enemyHighlight,neutral);
    reticleClip.alone=false;
    ++receipt.submitted;frameComposited=true;++replacements;++totals.replacementDraws;
    return true;
}

HRESULT Device::try_lens(const coverage::DrawArgs& draw,masked_zoom::Replay* prepared,
    const r6bridge::MaterialSnapshot& material,const r6bridge::Token* token,bool,std::optional<DrawBinding>* binding){
    if(mode==LensMode::Off||!token||!gameSceneBegun||replacing||resetPending||extentResetPending||
       captureDisabled||draw.type!=D3DPT_TRIANGLELIST)return S_FALSE;
    const bool solid=material.alpha==0;
    if(solid?!bf2oe_model::catalog.possibleTube(draw.vertices,draw.primitives):
       (material.alpha!=1||material.format<5||draw.vertices<3||!draw.primitives))return S_FALSE;
    auto& frame=performance.frame();
    const bool earlierAperture=frameComposited||modelPass.attempted;
    const bool lateSide=earlierAperture&&seekLateSidePane&&!solid;
    if(modelPass.attempted&&(selectedMarked||solid)&&!lateSide)return S_FALSE;
    ++frame.sceneReceipt.tries;++frame.count[bf2oe_perf::Candidates];++candidates;
    bool failed=false;
    hadAds=ads_query(failed);
    if(!hadAds||failed){++adsSkipped;if(failed)++adsErrors;return S_FALSE;}
    if(solid)return S_FALSE;
    // One proof per submitted draw. Never share an instance or owner read
    // across two callbacks, even when tuple and frame numbers coincide.
    std::optional<DrawBinding> local;
    auto& context=binding?*binding:local;
    auto& evidence=context.emplace();
    auto& current=evidence.owner;
    auto& live=evidence.live;
    if(!fov_query(current)||!current.ads||!current.level){context.reset();return S_FALSE;}
    if(!r6bridge::DisplayedOpticLod(*token,current.weapon,live.instance,live.mesh,live.lod,
           bf2oe_model::catalog.possible(draw.vertices,draw.primitives)?&live.link:nullptr)){
        context.reset();return S_FALSE;
    }
    ++frame.sceneReceipt.lens.candidates;
    textureMarkers.current_owner({current.player,current.actor,current.weapon,current.zoom});
    // The name is an explicit author selection. Revalidate the actual
    // Texture1 sampler every draw; never authorize from cached text.
    currentTextureMarker=read_texture_marker(token);
    const auto& marker=currentTextureMarker;
    using namespace bf2oe_texture_marker;
    const bool marked=marker.status==Status::Marked&&current_binding(marker);
    if(marked){
        const auto role=optic_role_hint(marker);
        if(lateSide&&role!=OpticRole::Side)return S_FALSE;
        const auto sight=ads_reticle_sight(current);
        const auto optic=current_mcx_optic(current);
        bf2oe_model::Observation markedProof{};
        auto& shape=markedProof.selection;
        bf2oe_model::catalog.get(live.mesh,bf2oe_sight::Revision(live.mesh),live.lod,shape);
        if(shape.sharedSegment){
            const auto view=bf2oe_scene::Snapshot::read(auxiliary);
            if(!modelPass.owns(view))return S_FALSE;
            auto geometryOwner=current;
            if(live.link.path[0])geometryOwner.weapon=live.link.path[0];
            bf2oe_model::observe(markedProof,geometryOwner,uintptr_t(this),view.bound.vp.Width,view.bound.vp.Height);
            if(!shape.sharedSegment||!markedProof.width)return S_FALSE;
        }else if(shape.otherFaces&&optic==bf2oe_mcx_optic::Base)shape.use_alternate();
        const auto& pane=shape.anchor;
        const bool matchesPane=pane.role==bf2oe_model::Role::Dual&&pane.base==UINT(draw.base)&&
            pane.vertices==draw.vertices&&pane.faces==draw.primitives&&
            r6bridge::MatchesOpticSegment(*token,live.instance,live.mesh,live.lod,pane.slot,pane.base,
                                        pane.vertices,pane.faces,draw.first,false);
        const bool sidePane=role==OpticRole::Side;
        if((sidePane&&!bf2oe_hud_gui::side_sight(sight))||
           (role==OpticRole::Near&&optic!=bf2oe_mcx_optic::Combined)||
           (role==OpticRole::Main&&optic==bf2oe_mcx_optic::Combined)||
           (!sidePane&&role!=OpticRole::None&&sight&&!bf2oe_hud_gui::geometry_optic(sight,optic))||
           optic==bf2oe_mcx_optic::Transition||
           ((shape.sharedSegment||(role==OpticRole::None&&shape.otherFaces))&&!matchesPane)){
            frame.sceneReceipt.lens.reject("marker_role_or_binding");
            ++frame.diagnostic.markerRejected;return S_FALSE;
        }
        if(earlierAperture&&!(lateSide&&sidePane&&!matchesPane)){
            textureMarkers.late(marker,frameSerial);++frame.diagnostic.markerDeferred;return S_FALSE;
        }
        DWORD blend=0,write=0,color=0,dest=0;
        if(auxiliary->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend)!=S_OK||!blend||
           auxiliary->GetRenderState(D3DRS_ZWRITEENABLE,&write)!=S_OK||write||
           auxiliary->GetRenderState(D3DRS_DESTBLEND,&dest)!=S_OK||dest==D3DBLEND_ONE||
           auxiliary->GetRenderState(D3DRS_COLORWRITEENABLE,&color)!=S_OK||!(color&7))return S_FALSE;
        const auto snapshot=bf2oe_scene::Snapshot::read(auxiliary);
        if(!modelPass.owns(snapshot)||!r6bridge::ConsumedCurrent(*token))return S_FALSE;
        live.revision=bf2oe_sight::Revision(live.mesh);
        if(earlierAperture){
            capture_late_side_clip(draw,snapshot.bound,current,sight,live);
            return S_FALSE;
        }
        textureMarkers.defer(true,frameSerial);
        replacing=true;
        if(!matchesPane)shape={};
        const auto mask=modelPass.surface(auxiliary,markedProof,draw,snapshot.bound,liveCapture,liveBounds,
                                          maximumExtentPercent,false,current,sight,frameSerial,true);
        replacing=false;
        if(mask.ready){
            selectedMarked=true;++frame.diagnostic.markerSelected;
            // Prefer this draw next frame too, but never reuse the mask or
            // grant permission without checking the current sampler again.
            textureMarkers.reserveFrame=frameSerial+1;
            frame.diagnostic.markerReason="current_texture1_gpu_mask";
            manualCapture.model_stage("texture1_gpu_mask");
        }
        return consume_aperture(mask,snapshot.bound,current,sight,"texture1_marked",prepared,&draw,sidePane,
                                (sidePane||live.link.path[0])?&live:nullptr)?S_OK:S_FALSE;
    }
    if(frameComposited||modelPass.attempted||textureMarkers.defer(false,frameSerial))return S_FALSE;
    return draw_model_optic(draw,*token,material,false,prepared,live.link,&current)?S_OK:S_FALSE;
}
IDirect3DSurface9* Device::thermal_post_target() const {
    if(replacing||!gameSceneBegun||!frameComposited||!thermalPostReplay.owner)return nullptr;
    return thermalPostReplay.gpuActive?thermalPostReplay.gpu.target.p:thermalPostReplay.target.p;
}
bool Device::save_thermal_post_color(IDirect3DSurface9* target) {
    if(thermalPostColorReady)return true;
    // One color copy for the first proven native write in this frame. The
    // snapshot includes any native lens detail already drawn into this scene.
    D3DSURFACE_DESC desc{};
    thermalPostColorReady=SUCCEEDED(target->GetDesc(&desc))&&
        thermalPostColor.size(auxiliary,desc.Width,desc.Height,desc.Format)&&
        SUCCEEDED(auxiliary->StretchRect(target,nullptr,thermalPostColor.surface.p,nullptr,D3DTEXF_NONE));
    if(!thermalPostColorReady){
        performance.frame().diagnostic.thermal.postCopyFailed=true;
        thermalPostReplay.clear();
    }
    return thermalPostColorReady;
}
void Device::restore_thermal_post_color(uint64_t frame,IDirect3DSurface9* output) {
    if(frame!=frameSerial||!thermalPostColorReady||!thermal_post_target())return;
    replacing=true;
    const auto result=masked_zoom::restore_lens_color(auxiliary,zoom,thermalPostReplay,thermalPostColor.texture.p,output);
    replacing=false;
    auto& heat=performance.frame().diagnostic.thermal;
    if(!result.restored||!result.drawn||FAILED(result.hr))heat.postRestoreFailed=true;
    else if(output)++heat.finalTargetRestores;
    else ++heat.sameTargetRestores;
    if(!result.restored){mode=LensMode::Off;captureDisabled=true;clear_effect();clear_gpu();gate(result.stage,result.hr);}
    else if(!result.drawn||FAILED(result.hr))thermalPostReplay.clear();
    else ++gates["thermal_lens_restored_after_native_post"];
}
static bool thermal_backbuffer_target(IDirect3DDevice9* device,IDirect3DSurface9* scene,IDirect3DSurface9* output) {
    coverage::Ref<IDirect3DSurface9> back;
    D3DSURFACE_DESC sourceDesc{}, outputDesc{};
    D3DVIEWPORT9 viewport{};
    return SUCCEEDED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,back.out()))&&back.p==output&&
        SUCCEEDED(scene->GetDesc(&sourceDesc))&&SUCCEEDED(output->GetDesc(&outputDesc))&&
        sourceDesc.Width==outputDesc.Width&&sourceDesc.Height==outputDesc.Height&&sourceDesc.Format==outputDesc.Format&&
        SUCCEEDED(device->GetViewport(&viewport))&&viewport.X==0&&viewport.Y==0&&
        viewport.Width==outputDesc.Width&&viewport.Height==outputDesc.Height;
}
static bool thermal_final_source(IDirect3DDevice9* device,IDirect3DSurface9* scene) {
    coverage::Ref<IDirect3DSurface9> sampled;
    coverage::Ref<IDirect3DBaseTexture9> bound;
    coverage::Ref<IDirect3DTexture9> texture;
    return SUCCEEDED(device->GetTexture(0,bound.out()))&&bound.p&&
        SUCCEEDED(bound.p->QueryInterface(__uuidof(IDirect3DTexture9),reinterpret_cast<void**>(texture.out())))&&texture.p&&
        SUCCEEDED(texture.p->GetSurfaceLevel(0,sampled.out()))&&sampled.p==scene;
}
HRESULT Device::draw_thermal_post(D3DPRIMITIVETYPE type,INT base,UINT minimum,UINT vertices,UINT first,UINT primitives){
    auto& heat=performance.frame().diagnostic.thermal;
    heat.nativePostFlags|=r6bridge::ThermalPostEffects();
    auto* target=thermal_post_target();
    coverage::Ref<IDirect3DSurface9> bound;
    bool saved=false,finalOutput=false;
    const bool nativeFinalOutput=r6bridge::InThermalFinalOutput();
    const bool tinnitusOutput=r6bridge::InThermalTinnitusOutput();
    if(target&&SUCCEEDED(auxiliary->GetRenderTarget(0,bound.out()))&&bound.p){
        // The stock final blit samples the optical scene. Tinnitus samples
        // history textures and can output straight to the default backbuffer.
        finalOutput=target!=bound.p&&(nativeFinalOutput||tinnitusOutput)&&
            type==D3DPT_TRIANGLELIST&&vertices==4&&primitives==2&&
            thermal_backbuffer_target(auxiliary,target,bound.p)&&
            (!nativeFinalOutput||thermal_final_source(auxiliary,target));
        saved=(target==bound.p||finalOutput)&&save_thermal_post_color(target);
    }
    auto& receipt=performance.frame().sceneReceipt;
    if(nativeFinalOutput||tinnitusOutput)receipt.terminal=saved?"saved":"unprotected";
    if(nativeFinalOutput&&!saved)++heat.unprotectedFinalDraws;
    const auto frame=frameSerial;
    const HRESULT hr=real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);
    if(saved&&SUCCEEDED(hr)){
        const unsigned restores=heat.finalTargetRestores;
        restore_thermal_post_color(frame,finalOutput?bound.p:nullptr);
        if(frame==frameSerial&&finalOutput)
            receipt.terminal=heat.finalTargetRestores!=restores?"restored":"restore_unconfirmed";
        if(tinnitusOutput&&finalOutput&&heat.finalTargetRestores!=restores&&
           ++gates["thermal_tinnitus_backbuffer_restored"]==1)
            report_mode("thermal_tinnitus_backbuffer_restored");
    }
    return hr;
}
HRESULT Device::StretchRect(IDirect3DSurface9* source,const RECT* sourceRect,
        IDirect3DSurface9* target,const RECT* targetRect,D3DTEXTUREFILTERTYPE filter) {
    if(!source||!target||source==target||sourceRect||targetRect||!r6bridge::InThermalPost())
        return real->StretchRect(source,sourceRect,target,targetRect,filter);
    std::lock_guard<std::recursive_mutex> lock(mutex);
    performance.frame().diagnostic.thermal.nativePostFlags|=r6bridge::ThermalPostEffects();
    // Protect only a full native effects write back to this frame's bound
    // optical target. Copies into temporary surfaces retain the original path.
    coverage::Ref<IDirect3DSurface9> bound;
    const bool saved=target==thermal_post_target()&&SUCCEEDED(auxiliary->GetRenderTarget(0,bound.out()))&&
        target==bound.p&&save_thermal_post_color(target);
    const auto frame=frameSerial;
    const HRESULT hr=real->StretchRect(source,sourceRect,target,targetRect,filter);
    if(saved&&SUCCEEDED(hr))restore_thermal_post_color(frame);
    return hr;
}
HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type,INT base,UINT minimum,UINT vertices,UINT first,UINT primitives){
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(r6bridge::InThermalPost())return draw_thermal_post(type,base,minimum,vertices,first,primitives);
    if(!replacing)++performance.frame().sceneReceipt.indexedDraws;
    auto& wrapperDiag=performance.frame().diagnostic;
    if(wrapperDiag.enabled)wrapperDiag.sampled=(frameSerial%64u)==0;
    bf2oe_perf::DiagnosticTimer wrapperTiming(wrapperDiag,4);
    bf2oe_texture_marker::forget(currentTextureMarker);
    r6bridge::MaterialSnapshot material{};r6bridge::Token token{};
    bool materialMatched=false;
    const bool hasMaterialScope=r6bridge::Current(token);
    if(hasMaterialScope)materialMatched=r6bridge::Consume(token,
        {reinterpret_cast<uint32_t>(this),static_cast<uint32_t>(type),base,minimum,vertices,first,primitives},
        replacing?r6bridge::DrawRole::Auxiliary:r6bridge::DrawRole::Original,material);
    if(!mcxWorld.done&&type==D3DPT_TRIANGLELIST&&primitives&&vertices)observe_mcx_world(false);
    bool recordedWorldHeat=false;
    // Once the current view has no requested effect, skip all remaining
    // world classification until the next frame. The lens still checks
    // the current owner's settings independently at composition time.
    if(materialMatched&&!world_heat_boundary()&&(!worldHeatAdsKnown||worldHeatAds)&&
       world_mask_available()&&mode!=LensMode::Off&&!replacing&&gameSceneBegun&&world_heat_device()&&
       (worldHeatAdsKnown||(r6bridge::WorldThermalSupported()&&world_heat_requested()))){
        const char* wornRejection=nullptr;
        bf2oe_world_heat::SoldierSample soldier{};
        const auto heat=r6bridge::ClassifyWorldDraw(token,worldEnemyTeam,
            worldMaskEffect==bf2oe_lens_effect::Thermal,wornRejection,&soldier);
        if(wornRejection){
            wrapperDiag.thermal.note_queue_rejection(wornRejection);
            if(++gates[wornRejection]==1)report_mode(wornRejection);
        }
        const unsigned cold=worldHeat.cooling(soldier,worldEnemyTeam);
        if(heat!=r6bridge::HeatSource::None&&cold<255){
            const bool wornKit=heat==r6bridge::HeatSource::WornGear;
            const bool vehicleDraw=heat==r6bridge::HeatSource::Vehicle;
            if(wornKit)++wrapperDiag.thermal.wornSeen;
            using bf2oe_world_heat::Source;
            const Source source=wornKit?Source::WornGear:vehicleDraw?Source::Vehicle:Source::Soldier;
            const auto queued=worldHeat.record(auxiliary,{type,base,minimum,vertices,first,primitives},source,cold);
            if(queued.hr!=S_OK)wrapperDiag.thermal.note_queue_rejection(queued.stage);
            if(worldEnemyTeam&&queued.hr==S_OK)worldEnemyDrawn=true;
            if(queued.hr==S_OK&&!std::strcmp(queued.stage,"world_heat_draw_queued"))
                ++wrapperDiag.thermal.ordinaryQueued;
            else if(++gates[queued.stage]==1&&source==Source::Soldier&&
                    !std::strncmp(queued.stage,"world_heat_soldier_",sizeof("world_heat_soldier_")-1))
                report_mode(queued.stage);
            recordedWorldHeat=true;
            if(source==Source::Soldier){
                if(queued.hr==S_OK)++wrapperDiag.thermal.worldSoldierQueued;
                else ++wrapperDiag.thermal.worldSoldierRejected;
            }
            if(vehicleDraw){
                if(queued.hr==S_OK)++wrapperDiag.thermal.vehicleQueued;
                else ++wrapperDiag.thermal.worldVehicleRejected;
            }
            if(wornKit){
                if(queued.hr==S_OK){
                    ++wrapperDiag.thermal.wornQueued;
                }else{
                    ++wrapperDiag.thermal.worldWornRejected;
                    if(++gates["world_worn_kit_heat_not_queued"]==1){
                        char stage[108];_snprintf_s(stage,sizeof(stage),_TRUNCATE,"world_worn_kit_heat_not_queued reason=%s",queued.stage);
                        report_mode(stage,queued.hr);
                    }
                }
            }
        }
    }
    if(!replacing&&manualCapture.active()){
        bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::F7Capture);performance.frame().f7Active=true;
        bf2oe_fov_probe::Sample markedProbe{};const bool markedProbeRead=fov_query(markedProbe);
        struct MarkerCaptureContext {Device* device;const r6bridge::Token* token;};
        MarkerCaptureContext markerContext{this,materialMatched?&token:nullptr};
        const auto markerSnapshot=[](void* opaque)->bf2oe_texture_marker::Result {
            const auto* context=static_cast<MarkerCaptureContext*>(opaque);
            return context->device->read_texture_marker(context->token,true);
        };
        manualCapture.observe(auxiliary,auxiliaryNative,{type,base,minimum,vertices,first,primitives},material,
            markedProbeRead?&markedProbe:nullptr,mode==LensMode::Off?"mode_off":frameComposited?"one_region_already_composited":searchTimedOut?"initial_search_timed_out":"not_evaluated",markerSnapshot,&markerContext,near_view_check(nearViewActive),&performance.frame().sceneReceipt);
        if(markedProbeRead&&gameSceneBegun&&!resetPending&&mode==LensMode::Force){
            replacing=true;
            manualCapture.aperture_sample(auxiliary,markedProbe,maximumExtentPercent,false,bf2oe_model::observe,uintptr_t(this),&modelPass.geometry);
            replacing=false;
        }
        if(manualCapture.restore_failed()){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("F7_capture_restore_failed",E_FAIL);}
    }
    std::optional<DrawBinding> binding;
    masked_zoom::Replay prepared;bool composedThisDraw=false;
    const auto compositeAttemptsBefore=wrapperDiag.lastComposite.attempts;
    if(mode!=LensMode::Off&&!replacing&&gameSceneBegun&&materialMatched&&
       type==D3DPT_TRIANGLELIST&&primitives&&vertices&&configuredEffects){
        try{composedThisDraw=try_lens({type,base,minimum,vertices,first,primitives},configuredPreserveLensDetails?nullptr:&prepared,material,materialMatched?&token:nullptr,!hasMaterialScope,&binding)==S_OK;}
        catch(...){replacing=false;mode=LensMode::Off;captureDisabled=true;clear_effect();gate("effect_exception_original_draw_attempted",E_FAIL);clear_gpu();}
    }
    // Only a compact, unclaimed transparent segment of the displayed weapon
    // may guide the current aperture. Never use its rectangle as the lens.
    if(mode!=LensMode::Off&&!replacing&&hadAds&&!frameComposited&&
       gameSceneBegun&&materialMatched&&material.alpha==1&&currentTextureMarker.status!=bf2oe_texture_marker::Status::Marked&&
       (bf2oe_material::eligible(material)||bf2oe_material::probe_unknown_technique(material))&&
       type==D3DPT_TRIANGLELIST&&vertices>=4&&primitives>=2&&
       ((vertices<=bf2oe_model::vertexLimit&&primitives<=bf2oe_model::faceLimit)||
        (modelPass.flatHint.model.instance&&modelPass.flatHint.ordinal==performance.frame().sceneReceipt.indexedDraws&&
         bf2oe_model::catalog.possibleDense(vertices,primitives)))&&
       modelPass.ready()&&modelPass.accepts({type,base,minimum,vertices,first,primitives})&&!textureMarkers.defer(false,frameSerial)&&
       !resetPending&&!extentResetPending&&!captureDisabled&&!(reticleClip.valid&&reticleClip.frame==frameSerial)){
        if(binding&&r6bridge::ConsumedCurrent(token)){
            const auto& current=binding->owner;
            auto& live=binding->live;
            // Foreign attachments cannot act as untyped transparency hints.
            const auto& guide=modelPass.flatHint;
            const bool identified=guide.ordinal==performance.frame().sceneReceipt.indexedDraws&&
                guide.model.instance==live.instance&&guide.model.mesh==live.mesh&&guide.model.lod==live.lod;
            const bool local=!live.link.depth||identified;
            const auto branch=local?ads_reticle_sight(current):0;
            if(local&&(branch!=bf2oe_hud_gui::GeometryOnly||identified)&&
               bf2oe_hud_gui::geometry_optic(branch,current_mcx_optic(current))&&
               (!modelPass.hintCount||(modelPass.displayed.instance==live.instance&&
               modelPass.displayed.mesh==live.mesh&&modelPass.displayed.lod==live.lod&&
               modelPass.displayed.link.same(live.link)&&
               modelPass.displayed.revision==bf2oe_sight::Revision(live.mesh)))){
                auto& plan=performance.frame().sceneReceipt;
                if(!plan.candidateOrdinal)plan.candidateOrdinal=plan.indexedDraws;
                replacing=true;
                const auto hint=modelPass.witness(auxiliary,{type,base,minimum,vertices,first,primitives},current,branch);
                replacing=false;
                if(!hint.restored){
                    captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
                    gate("aperture_witness_restore_failed",hint.hr);
                }else if(hint.submitted){
                    live.revision=bf2oe_sight::Revision(live.mesh);
                    modelPass.displayed=live;
                    modelPass.publish_plane(live,current,branch,plan.indexedDraws,frameSerial);
                    manualCapture.model_stage("transparent_support_only");
                    // A configured HUD index does not guarantee a HUD draw.
                    // Finish on the proved last optical layer, before the
                    // game's overlay color, and publish HUD clipping separately.
                    if(identified&&guide.required&&modelPass.guides.count>=guide.required&&
                       std::fabs(modelPass.guides.point[modelPass.guides.count-1][3])==float(modelPass.hintCount)){
                        composedThisDraw=complete_aperture(current,branch,false);
                    }else if(modelPass.clear.bound.color!=modelPass.clear.back||
                       !reticleScopeInstalled||!ads_reticle_active()){
                        bf2oe_model::Selection shape{};
                        const bool known=bf2oe_model::catalog.get(live.mesh,live.revision,live.lod,shape);
                        // Distinct glasses can arrive in reverse order. Wait
                        // within this interval only while a peer slot is due.
                        const bool more=known&&shape.guideCount>modelPass.guides.count&&
                            std::any_of(shape.guides,shape.guides+shape.guideCount,
                                [](const bf2oe_model::Anchor& pane){return pane.filled;});
                        if(!more&&(!known||(!shape.curved&&(!shape.anchor.filled||shape.anchor.base==UINT(base)))))
                            composedThisDraw=complete_aperture(current,branch,false);
                    }
                }
            }
        }
    }
    const auto compositeAttempt=!replacing&&wrapperDiag.lastComposite.attempts!=compositeAttemptsBefore?
        wrapperDiag.lastComposite.attempts:0u;
    const auto compositeInterval=frameSerial;
    unsigned motionSubset=0,motionSlots=0;
    bf2oe_motion_schedule::DrawSample motionSample;
    const bool motionDraw=!replacing&&gameSceneBegun&&!resetPending&&motionSchedule.drawCandidate(materialMatched)&&
        r6bridge::ScheduleHandDraw(token,motionSchedule.actor(),motionSchedule.mesh(),motionSchedule.palette(),motionSubset,motionSlots)&&
        motionSchedule.beforeDraw(auxiliary,effect_scalar,motionSubset,motionSlots,
                                  {type,base,minimum,vertices,first,primitives},motionSample);
    // Exactly one unchanged native lens draw through the original proxy chain:
    // keep its depth replay/addon events and all unselected lens components.
    wrapperTiming.stop(); // Inclusive prefix; excludes mutex wait and native DIP.
    ++totals.nativeDraws;const HRESULT hr=[&](){if(composedThisDraw){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::SelectedNativeDraw);return real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);}return real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);}();
    if(FAILED(hr)&&modelPass.binding.sight)modelPass.invalidate_hint();
    // Opaque tube: the native draw must first populate depth. Do not replay
    // the draw or wait for a transparent material that this LOD does not have.
    if(mode!=LensMode::Off&&hr==S_OK&&!replacing&&hadAds&&!frameComposited&&
       gameSceneBegun&&materialMatched&&material.alpha==0&&frameSerial==compositeInterval&&
       bf2oe_model::catalog.possibleTube(vertices,primitives)&&modelPass.ready()&&!textureMarkers.defer(false,frameSerial)){
        try{draw_model_optic({type,base,minimum,vertices,first,primitives},token,material,true);}
        catch(...){replacing=false;captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("opaque_frame_exception",E_FAIL);}
    }
    if(motionDraw&&frameSerial==compositeInterval)motionSchedule.nativeDraw(motionSample,hr);
    // Also retain failure returns, but do not overwrite a newer attempt if the
    // original/addon chain reenters this wrapper or ends the Present interval.
    wrapperDiag.lastComposite.native_returned(compositeAttempt,compositeInterval,uint32_t(hr));
    if(resetTrace.waiting&&composedThisDraw&&hr==S_OK&&frameSerial==compositeInterval&&
       wrapperDiag.lastComposite.nativeReturned&&wrapperDiag.lastComposite.attempts==compositeAttempt){
        const auto& receipt=performance.frame().sceneReceipt;
        if(receipt.recovery(resetTrace)&&receipt.scene.matches(receipt.composite)){
            scene_event("lens_first_primary_submit",resetTrace.attempt,hr,{receipt.composite,receipt.back});
            resetTrace.waiting=false;
        }
    }
    if(recordedWorldHeat&&FAILED(hr))worldHeat.discard_frame();
    if(FAILED(hr)&&composedThisDraw){thermalPostReplay.clear();clear_probe();clear_effect();gate("native_lens_draw_failed_after_composite",hr);}
    if(SUCCEEDED(hr)&&composedThisDraw&&!configuredPreserveLensDetails&&frameSerial==compositeInterval){
        // Paint ONLY this selected component from the same pre-native scene and
        // same uploaded mask. Never snapshot the already magnified/native lens.
        const auto& replay=thermalPostReplay.owner?thermalPostReplay:prepared;
        try{replacing=true;const auto hidden=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::DetailRedraw);return masked_zoom::redraw(auxiliary,zoom,replay);}();replacing=false;
            if(!hidden.restored){mode=LensMode::Off;captureDisabled=true;clear_effect();clear_gpu();gate("detail_repaint_restore_failed",hidden.hr);}
            else if(!hidden.drawn||FAILED(hidden.hr))gate("detail_repaint_failed_native_draw_retained",FAILED(hidden.hr)?hidden.hr:E_FAIL);
            else {++detailRedraws;if(detailRedraws<=3)report_mode("only_selected_native_color_hidden_native_depth_retained");}
        }catch(...){replacing=false;mode=LensMode::Off;captureDisabled=true;clear_effect();clear_gpu();gate("detail_repaint_exception_native_draw_retained",E_FAIL);}
    }
    zoom.replayReady=false;
    return hr;
}
bool Device::complete_aperture(const bf2oe_fov_probe::Sample& owner,unsigned sight,bool hud){
    auto* support=modelPass.support(owner,sight);
    if(modelPass.binding.sight&&(!support||!bf2oe_model::still_displayed(modelPass.displayed,owner))){
        manualCapture.model_stage("support_owner_changed");return false;
    }
    if(!hud&&!support)return false;
    const auto& b=modelPass.clear.bound;
    const auto& pending=modelPass.pending;
    bool seeded=pending.owner.matches(owner,sight)&&bf2oe_model::still_displayed(pending.model,owner);
    if(pending.owner.sight&&!seeded)return false;
    if(!pending.cap.ready&&suppress_screen_hole(*this,owner,sight))return false;
    bf2oe_model::Observation late{};
    if(hud&&!seeded&&!support){
        // Missing overlay: reacquire the current tube at the last safe stage.
        bf2oe_model::observe(late,owner,uintptr_t(this),b.vp.Width,b.vp.Height);
        seeded=late.selection.anchor.role==bf2oe_model::Role::Tube&&late.seed();
    }
    const auto& guides=modelPass.guides;
    const bool guided=!seeded&&support&&guides.count;
    const bool compete=guided&&modelPass.panes.eligible&&
        (sight==bf2oe_hud_gui::GeometryOnly||bf2oe_hud_gui::primary_optic(sight,current_mcx_optic(owner)));
    UINT x=seeded?(pending.owner.sight?pending.x:UINT(late.pixel.x)):b.vp.Width/2;
    UINT y=seeded?(pending.owner.sight?pending.y:UINT(late.pixel.y)):b.vp.Height/2;
    const bool useHints=guided&&(!compete||modelPass.panes.preferOpening);
    if(useHints){
        // Anchor the exact scan at the closest current guide. GPU ranking
        // still compares all supported channels against the actual depth.
        float best=1.e30f;
        for(UINT k=0;k<guides.count;++k){
            const auto& q=guides.point[k];
            const float dx=q[0]-.5f*b.vp.Width,dy=q[1]-.5f*b.vp.Height;
            const float score=dx*dx+dy*dy+(q[3]<0?q[2]*q[2]:0);
            if(score<best){best=score;x=UINT(q[0]);y=UINT(q[1]);}
        }
    }
    const bf2oe_aperture::Input in{reinterpret_cast<IDirect3DSurface9*>(b.color),
        reinterpret_cast<IDirect3DSurface9*>(b.depth),b.vp,x,y,
        maximumExtentPercent,seeded,!seeded,compete&&!modelPass.panes.preferOpening?nullptr:support,
        useHints?&guides:nullptr};
    replacing=true;
    const bool capped=seeded&&pending.cap.ready;
    auto mask=capped?pending.cap:modelPass.opening(auxiliary,in);
    if(compete){
        mask=modelPass.resolve_planes(auxiliary,mask,liveCapture,maximumExtentPercent);
        if(!mask.competition)performance.frame().sceneReceipt.lens.reject("pane_resolve_unavailable");
    }
    if(capped)modelPass.attempted=true;
    replacing=false;
    if(guided&&mask.ready){
        auto& receipt=performance.frame().sceneReceipt;
        receipt.projectionGuides=guides.count;receipt.predictedGuides=0;
        receipt.originX=x;receipt.originY=y;
        for(UINT k=0;k<guides.count;++k)receipt.predictedGuides+=guides.point[k][3]<0;
    }
    const auto* path=mask.competition?(modelPass.panes.preferOpening?"window_depth_resolve":"pane_depth_resolve"):capped?"model_frame_cap":guided?"projected_overlay_hint":seeded?"tube_at_hud":!hud?"alpha_supported_aperture":support?"hud_supported_aperture":"hud_closed_aperture";
    coverage::DrawArgs beforeAlpha{};
    const auto clipSource=pending.owner.sight?pending.model:bf2oe_model::Displayed{late.instance,late.mesh,late.lod,late.revision};
    const bool composed=consume_aperture(mask,b,owner,sight,path,nullptr,hud?nullptr:&beforeAlpha,false,
                                        mask.competition?&modelPass.displayed:seeded?&clipSource:nullptr);
    if(!composed)return false;
    manualCapture.model_stage(mask.competition?"pane_depth_resolved":capped?"frame_cap_submitted":!hud?"alpha_supported_aperture_submitted":
        support?"hud_supported_aperture_submitted":"hud_aperture_submitted");
    return true;
}
HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type,UINT first,UINT primitives){
    if(reticleScopeInstalled&&bf2oe_hud_reticle::current()){
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&type==D3DPT_TRIANGLELIST){
            bf2oe_fov_probe::Sample owner{};
            auto& hud=performance.frame().diagnostic;
            ++hud.hudScoped;
            if(mode==LensMode::Force&&manualCapture.active()&&!resetPending){
                bf2oe_fov_probe::Sample current{};
                if(fov_query(current)){
                    const auto sight=ads_reticle_sight(current);
                    const auto active=ads_reticle_active();
                    replacing=true;
                    manualCapture.aperture_reticle(auxiliary,current,maximumExtentPercent,sight,active,
                        bf2oe_hud_reticle::current_index(),bf2oe_model::observe,uintptr_t(this),&modelPass.geometry,
                        bf2oe_model::still_displayed(modelPass.displayed,current)?modelPass.support(current,sight):nullptr);
                    replacing=false;
                    if(manualCapture.restore_failed()){
                        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
                        gate("F7_aperture_restore_failed",E_FAIL);
                        return real->DrawPrimitive(type,first,primitives);
                    }
                }
            }
            if(!reticleClip.valid||reticleClip.frame!=frameSerial){
                // Last opportunity for a glassless optic. The active ADS reticle
                // identifies the branch, while this frame's depth owns the shape.
                if(mode!=LensMode::Off&&!frameComposited&&!resetPending&&!extentResetPending&&!captureDisabled&&
                   modelPass.ready()&&bf2oe_hud_reticle::current_index()&&
                   ads_reticle_active()==bf2oe_hud_reticle::current_index()&&
                   fov_query(owner)&&owner.ads&&owner.level){
                    const auto sight=ads_reticle_sight(owner);
                    if(bf2oe_hud_gui::geometry_optic(sight,current_mcx_optic(owner))){
                        complete_aperture(owner,sight,true);
                    }
                }
                if(!reticleClip.valid||reticleClip.frame!=frameSerial){
                    ++hud.hudNoMask;
                    return real->DrawPrimitive(type,first,primitives);
                }
            }
            if(!fov_query(owner)||!owner.ads||owner.level!=reticleClip.level||
               owner.player!=reticleClip.key[0]||owner.actor!=reticleClip.key[1]||
               owner.weapon!=reticleClip.key[2]||owner.zoom!=reticleClip.key[3]||
               ads_reticle_sight(owner)!=reticleClip.sight||
               (clipModel.instance&&!bf2oe_model::still_displayed(clipModel,owner))){
                ++hud.hudOwnerMismatch;reticleClip.invalidate();
                return real->DrawPrimitive(type,first,primitives);
            }
            if(ads_reticle_active()!=bf2oe_hud_reticle::current_index()){
                ++hud.hudIndexMismatch;
                return real->DrawPrimitive(type,first,primitives);
            }
            replacing=true;
            bool submitted=false;
            const HRESULT hr=reticleClip.draw(auxiliary,[&](){return real->DrawPrimitive(type,first,primitives);},&submitted);
            if(FAILED(hr))++hud.hudFailed;
            else if(submitted)++hud.hudSubmitted;
            else ++hud.hudBypass;
            replacing=false;
            return hr;
        }
    }
    const uintptr_t flame=thermal_available()&&!configuredThermalEnemyOnly?
        r6bridge::WorldFlameTexture(unsigned(type),first,primitives):0;
    if(!flame)return real->DrawPrimitive(type,first,primitives);
    std::lock_guard<std::recursive_mutex> lock(mutex);
    auto& receipt=performance.frame().sceneReceipt;
    if(receipt.clears)++receipt.postFire;else ++receipt.preFire;
    auto rejectFire=[&](const char* reason){if(!receipt.fireGate)receipt.fireGate=reason;};
    if(mode==LensMode::Off||!gameSceneBegun||replacing||!world_heat_device()||world_heat_boundary()||
       !worldHeat.pending()||!world_heat_requested()||worldMaskEffect!=bf2oe_lens_effect::Thermal){
        if(world_heat_boundary())++receipt.rejectedAfterBoundary;
        rejectFire(world_heat_boundary()?"boundary_seen":"heat_ineligible");
        return real->DrawPrimitive(type,first,primitives);
    }
    coverage::Ref<IDirect3DPixelShader9> shader;
    coverage::Ref<IDirect3DBaseTexture9> texture;
    bf2oe_shader_sampler::Resolution sampler{};
    if(SUCCEEDED(auxiliary->GetPixelShader(shader.out()))&&shader.p){
        try{sampler=staticFacts.marker_pixel_shader(shader.p,frameSerial,GetTickCount()).diffuseSampler;}
        catch(const std::bad_alloc&){}
    }
    const bool current=sampler.reason==bf2oe_shader_sampler::Reason::Resolved&&sampler.slot<16&&
        SUCCEEDED(auxiliary->GetTexture(sampler.slot,texture.out()))&&reinterpret_cast<uintptr_t>(texture.p)==flame;
    if(!current)rejectFire("diffuse_binding");
    if(!current&&++gates["world_flame_diffuse_binding_rejected"]==1)
        report_mode("world_flame_diffuse_binding_rejected");
    const auto worldFrame=frameSerial;
    const HRESULT hr=real->DrawPrimitive(type,first,primitives);
    if(FAILED(hr)&&worldFrame==frameSerial)rejectFire("native_draw_failed");
    if(!current||FAILED(hr)||worldFrame!=frameSerial||mode==LensMode::Off||worldBoundarySeen)return hr;
    coverage::Ref<IDirect3DBaseTexture9> after;
    coverage::Ref<IDirect3DPixelShader9> afterShader;
    if(FAILED(auxiliary->GetTexture(sampler.slot,after.out()))||after.p!=texture.p||
       FAILED(auxiliary->GetPixelShader(afterShader.out()))||afterShader.p!=shader.p){rejectFire("binding_changed");return hr;}
    replacing=true;
    const auto result=worldHeat.paint_fire(auxiliary,type,first,primitives);
    if(result.hr==S_OK&&result.restored)++receipt.painted;else rejectFire(result.stage);
    replacing=false;
    ++gates[result.stage];
    if(!result.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(result.stage,result.hr);}
    else if(result.hr==S_OK&&++gates["world_flame_heat_drawn"]==1)report_mode("world_flame_heat_drawn");
    return hr;
}
HRESULT Device::wrapSwap(HRESULT hr,IDirect3DSwapChain9* realSwap,IDirect3DSwapChain9** output){
    if(FAILED(hr)){*output=realSwap;return hr;}if(!realSwap){*output=nullptr;return hr;}
    try{std::lock_guard<std::recursive_mutex> lock(mutex);auto old=swaps.find(realSwap);if(old!=swaps.end()){old->second->AddRef();realSwap->Release();*output=old->second;return hr;}
        auto* wrapped=new Swap(realSwap,this);try{swaps.emplace(realSwap,wrapped);}catch(...){wrapped->real=nullptr;delete wrapped;throw;}*output=wrapped;
    }catch(...){*output=realSwap;report("swap_wrapper_failed_original_swap_retained",E_OUTOFMEMORY);}return hr;
}
HRESULT Device::GetSwapChain(UINT index,IDirect3DSwapChain9** output){if(!output)return D3DERR_INVALIDCALL;IDirect3DSwapChain9* realSwap=nullptr;const HRESULT hr=real->GetSwapChain(index,&realSwap);return wrapSwap(hr,realSwap,output);}
HRESULT Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* parameters,IDirect3DSwapChain9** output){if(!output)return D3DERR_INVALIDCALL;IDirect3DSwapChain9* realSwap=nullptr;const HRESULT hr=real->CreateAdditionalSwapChain(parameters,&realSwap);return wrapSwap(hr,realSwap,output);}
Swap::Swap(IDirect3DSwapChain9* value,Device* device):real(value),owner(device){real->QueryInterface(__uuidof(IDirect3DSwapChain9Ex),reinterpret_cast<void**>(&ext));owner->AddRef();++totals.liveSwaps;}
Swap::~Swap(){{std::lock_guard<std::recursive_mutex> lock(owner->mutex);auto found=owner->swaps.find(real);if(found!=owner->swaps.end()&&found->second==this)owner->swaps.erase(found);}if(ext)ext->Release();if(real)real->Release();owner->Release();--totals.liveSwaps;}
HRESULT Swap::QueryInterface(REFIID id,void** output){if(!output)return E_POINTER;*output=nullptr;if(id==IID_IUnknown||id==__uuidof(IDirect3DSwapChain9)||(ext&&id==__uuidof(IDirect3DSwapChain9Ex))){*output=this;AddRef();return S_OK;}if(id==__uuidof(IDirect3DSwapChain9Ex))return E_NOINTERFACE;return real->QueryInterface(id,output);}
ULONG Swap::AddRef(){return ++refs;}ULONG Swap::Release(){Device* device=owner;device->AddRef();ULONG count;{std::lock_guard<std::recursive_mutex> lock(device->mutex);count=--refs;if(!count)delete this;}device->Release();return count;}
HRESULT Swap::GetDevice(IDirect3DDevice9** output){if(!output)return D3DERR_INVALIDCALL;*output=owner;owner->AddRef();return S_OK;}
HRESULT Swap::Present(const RECT* source,const RECT* destination,HWND window,const RGNDATA* region,DWORD flags){
    PresentScope present(*owner,real);
    present.before();
    return present.after(real->Present(source,destination,window,region,flags));
}

static IDirect3D9* WINAPI create9(UINT version){Create9 original;{std::lock_guard<std::mutex> lock(installMutex);original=originalCreate9;}if(!original)return nullptr;IDirect3D9* real=original(version);if(!real)return nullptr;try{return new Factory(real);}catch(...){report("factory_wrapper_failed_original_factory_retained",E_OUTOFMEMORY);return real;}}
static HRESULT WINAPI create9ex(UINT version,IDirect3D9Ex** output){if(!output)return E_POINTER;Create9Ex original;{std::lock_guard<std::mutex> lock(installMutex);original=originalCreate9Ex;}if(!original){*output=nullptr;return D3DERR_NOTAVAILABLE;}IDirect3D9Ex* real=nullptr;const HRESULT hr=original(version,&real);*output=real;if(SUCCEEDED(hr)&&real){try{*output=new Factory(real);}catch(...){report("factory_ex_wrapper_failed_original_factory_retained",E_OUTOFMEMORY);}}return hr;}
static void** import_slot(HMODULE module,const char* symbol){
    if(!module)return nullptr;auto* base=reinterpret_cast<BYTE*>(module);const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>0x1000)return nullptr;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)return nullptr;
    const DWORD size=nt->OptionalHeader.SizeOfImage;auto valid=[&](DWORD rva,size_t bytes){return rva<size&&bytes<=size-rva;};const auto directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!valid(directory.VirtualAddress,directory.Size)||directory.Size<sizeof(IMAGE_IMPORT_DESCRIPTOR))return nullptr;
    auto* descriptors=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+directory.VirtualAddress);const size_t maximum=directory.Size/sizeof(IMAGE_IMPORT_DESCRIPTOR);
    for(size_t i=0;i<maximum&&descriptors[i].Name;++i){const auto& desc=descriptors[i];if(!valid(desc.Name,10)||_stricmp(reinterpret_cast<const char*>(base+desc.Name),"d3d9.dll"))continue;if(!desc.OriginalFirstThunk)return nullptr;
        for(DWORD offset=0;valid(desc.OriginalFirstThunk+offset,sizeof(IMAGE_THUNK_DATA32))&&valid(desc.FirstThunk+offset,sizeof(IMAGE_THUNK_DATA32));offset+=sizeof(IMAGE_THUNK_DATA32)){
            const auto* name=reinterpret_cast<const IMAGE_THUNK_DATA32*>(base+desc.OriginalFirstThunk+offset);if(!name->u1.AddressOfData)break;if(IMAGE_SNAP_BY_ORDINAL32(name->u1.Ordinal))continue;if(!valid(name->u1.AddressOfData,sizeof(WORD)+strlen(symbol)+1))return nullptr;
            const auto* entry=reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base+name->u1.AddressOfData);if(!strcmp(reinterpret_cast<const char*>(entry->Name),symbol))return reinterpret_cast<void**>(base+desc.FirstThunk+offset);
        }
    }return nullptr;
}
static bool patch_slot(void** slot,void* replacement,void*& original){
    if(*slot==replacement)return true;DWORD protection=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protection)){installationError=GetLastError();return false;}
    original=*slot;InterlockedExchangePointer(slot,replacement);published=true;DWORD ignored=0;if(!VirtualProtect(slot,sizeof(void*),protection,&ignored)){installationError=GetLastError();return false;}return true;
}
extern "C" BOOL __cdecl BF2OELensMVPInitialize(HMODULE rendererModule,HMODULE main,const bf2oe_lens_mvp::Settings* settings){
    try {
        constexpr DWORD regionSettingsSize=offsetof(bf2oe_lens_mvp::Settings,effectFlags);
        constexpr DWORD legacySettingsSize=offsetof(bf2oe_lens_mvp::Settings,regionScalePercent);
        constexpr DWORD effectsSettingsSize=offsetof(bf2oe_lens_mvp::Settings,readSwimScene);
        constexpr DWORD swimSettingsSize=offsetof(bf2oe_lens_mvp::Settings,debugHotkeysEnabled);
        if(!settings||(settings->size!=legacySettingsSize&&settings->size!=regionSettingsSize&&
           settings->size!=effectsSettingsSize&&settings->size!=swimSettingsSize&&settings->size!=sizeof(*settings))||settings->enabled>1||
           !std::isfinite(settings->ratio)||settings->ratio<1.1f||settings->ratio>4.f||
           !std::isfinite(settings->minimumMagnification)||settings->minimumMagnification<1.f||settings->minimumMagnification>8.f||
           settings->preserveLensDetails>1||settings->profileAK!=1||!main||!settings->adsActive||!settings->readFov||!settings->effectControl){SetLastError(ERROR_INVALID_PARAMETER);return FALSE;}
        const std::int32_t regionScalePercent=settings->size>=regionSettingsSize?settings->regionScalePercent:0;
        const bool hasEffects=settings->size>=effectsSettingsSize;
        const DWORD effects=hasEffects?settings->effectFlags:
            (settings->enabled?bf2oe_lens_effect::Magnification:0u);
        const auto swimRead=settings->size>=swimSettingsSize?settings->readSwimScene:nullptr;
        const DWORD debugHotkeys=settings->size==sizeof(*settings)?settings->debugHotkeysEnabled:0;
        if(regionScalePercent < -50 || regionScalePercent > 50 || (effects&~bf2oe_lens_effect::ComponentFlags) ||
           debugHotkeys>1 || (settings->enabled!=(effects!=0||swimRead||debugHotkeys))){SetLastError(ERROR_INVALID_PARAMETER);return FALSE;}
        if(!valid_ads_callback(settings->adsActive,main)||!valid_ads_callback(reinterpret_cast<bf2oe_lens_mvp::AdsActive>(settings->readFov),main)||!valid_ads_callback(reinterpret_cast<bf2oe_lens_mvp::AdsActive>(settings->effectControl),main)){SetLastError(ERROR_INVALID_ADDRESS);return FALSE;}
        if(swimRead&&!valid_ads_callback(reinterpret_cast<bf2oe_lens_mvp::AdsActive>(swimRead),main)){
            SetLastError(ERROR_INVALID_ADDRESS);return FALSE;
        }
        if(!settings->enabled){SetLastError(ERROR_SUCCESS);return TRUE;}if(!rendererModule){SetLastError(ERROR_MOD_NOT_FOUND);return FALSE;}
        std::lock_guard<std::mutex> lock(installMutex);mainModule=main;
        if(attachedRenderer){if(rendererModule!=attachedRenderer){SetLastError(ERROR_ALREADY_EXISTS);return FALSE;}SetLastError(installationComplete?ERROR_SUCCESS:installationError);return installationComplete;}
        void** baseSlot=import_slot(rendererModule,"Direct3DCreate9");void** exSlot=import_slot(rendererModule,"Direct3DCreate9Ex");
        if(!baseSlot){installationError=ERROR_PROC_NOT_FOUND;report("renderer_Direct3DCreate9_import_not_found",HRESULT_FROM_WIN32(installationError));SetLastError(installationError);return FALSE;}
        if(!*baseSlot||(exSlot&&!*exSlot)){SetLastError(ERROR_INVALID_ADDRESS);return FALSE;}
        attachedRenderer=rendererModule;configuredRatio=settings->ratio;configuredMinimum=settings->minimumMagnification;configuredPreserveLensDetails=settings->preserveLensDetails;configuredRegionScalePercent=regionScalePercent;configuredEffects=effects;configuredWeaponEffects=hasEffects;configuredDebugHotkeys=debugHotkeys!=0;
        adsActiveCallback.store(settings->adsActive);fovReadCallback.store(settings->readFov);effectControlCallback.store(settings->effectControl);installationError=ERROR_SUCCESS;
        if(thermal_available()){
            configuredThermalStyle=bf2oe_lens_thermal::decode(effect_scalar(bf2oe_lens_thermal::Request));
            configuredThermalEnemyOnly=effect_scalar(bf2oe_lens_effect::ThermalEnemyOnlyRequest)==1u;
        }
        if(effects||debugHotkeys){
            DWORD materialError=ERROR_SUCCESS;const auto materialInstall=bf2oe_material_install::install(rendererModule,world_mask_available(),materialError);
            if(materialInstall==bf2oe_material_install::Result::PatchFailure){installationError=materialError;report("R6_material_bridge_install_failed_original_call_restore_attempted",HRESULT_FROM_WIN32(materialError));SetLastError(materialError);return FALSE;}
            report(materialInstall==bf2oe_material_install::Result::RecoveredFailure?
                "material_bridge_failed_original_call_restored_d3d9_fallback":
                materialInstall==bf2oe_material_install::Result::UnknownRenderer?
                "material_scope_unknown_renderer_d3d9_fallback":"renderer_draw_scope_installed_original_wrapper_retained");
            if(world_mask_available()){
                const bool heatAvailable=r6bridge::WorldThermalSupported();
                report(heatAvailable?"world_soldier_heat_binding_verified":"world_soldier_heat_binding_unavailable");
                if(heatAvailable){
                    report(r6bridge::WorldWornKitSupported()?"world_worn_kit_binding_verified":"world_worn_kit_binding_unavailable");
                    report(r6bridge::WorldVehicleSupported()?"world_vehicle_heat_binding_verified":"world_vehicle_heat_binding_unavailable");
                    report(r6bridge::WorldFlameSupported()?"world_flame_heat_binding_verified":"world_flame_heat_binding_unavailable");
                }
            }
        }
        bool okay=patch_slot(baseSlot,reinterpret_cast<void*>(&create9),reinterpret_cast<void*&>(originalCreate9));if(okay&&exSlot)okay=patch_slot(exSlot,reinterpret_cast<void*>(&create9ex),reinterpret_cast<void*&>(originalCreate9Ex));
        if(okay&&(effects&bf2oe_lens_effect::ComponentFlags)){
            reticleScopeInstalled=bf2oe_hud_reticle::install(GetModuleHandleW(nullptr),rendererModule,&ads_reticle_active);
            report(reticleScopeInstalled?"ads_reticle_scope_installed":"ads_reticle_scope_unavailable");
        }
        using namespace bf2oe_shaderredux_stage;
        // N-01: the verified pre-HUD seam also carries the full-screen thermal
        // fallback, so thermal capability requests it even without a swim reader.
        const bool fullScreenThermal=(effects&bf2oe_lens_effect::Thermal)!=0;
        const unsigned requested=((swimRead||fullScreenThermal)?BeforeHud:0u)|
            (((effects&bf2oe_lens_effect::ComponentFlags)||debugHotkeys)&&
             !r6bridge::WorldDepthClearSupported()?WorldPair:0u);
        const unsigned accepted=okay&&requested?install(reinterpret_cast<const void*>(originalCreate9),
            reinterpret_cast<const void*>(originalCreate9Ex),requested,&shaderredux_swim_stage):0u;
        if((accepted&WorldPair)==WorldPair){
            shaderReduxWorldRegistered.store(true);
            report("shaderredux_world_stages_registered");
        }
        // Prefer ShaderRedux V1 BeforeHud; otherwise patch the native RendDX9
        // HUD-pre site. swimSceneCallback and the stock swim report stay gated on
        // swimRead, while the thermal fallback only needs the pre-HUD callback.
        if(okay&&(swimRead||fullScreenThermal)){
            const bool shaderReduxStage=(accepted&BeforeHud)!=0;
            const bool preHudInstalled=shaderReduxStage||bf2oe_swim_boundary::install(rendererModule);
            if(swimRead&&preHudInstalled)swimSceneCallback.store(swimRead);
            shaderReduxSwimRegistered.store(shaderReduxStage);
            preHudPostprocessRegistered.store(preHudInstalled);
            if(swimRead)report(shaderReduxStage?"swim_postprocess_shaderredux_prehud_registered":
                preHudInstalled?"swim_postprocess_prehud_installed":"swim_postprocess_prehud_unavailable");
            if(fullScreenThermal)report(preHudInstalled?(shaderReduxStage?
                "lens_fullscreen_shaderredux_prehud_registered":"lens_fullscreen_prehud_installed"):
                "lens_fullscreen_prehud_unavailable",preHudInstalled?S_OK:E_FAIL);
        }else if(fullScreenThermal){
            report("lens_fullscreen_prehud_unavailable",E_FAIL);
        }
        installationComplete=okay;report(okay?"renderer_imports_attached":"renderer_import_install_incomplete_module_must_remain_loaded",okay?S_OK:HRESULT_FROM_WIN32(installationError));SetLastError(okay?ERROR_SUCCESS:installationError);return okay;
    }catch(...){report("initialize_exception_module_must_remain_loaded",E_FAIL);SetLastError(ERROR_GEN_FAILURE);return FALSE;}
}
extern "C" DWORD __cdecl BF2OELensMVPSwimEntryInitialize(HMODULE renderer,bf2oe_swim_entry::Read read) {
    std::lock_guard<std::mutex> lock(installMutex);
    if(!installationComplete||renderer!=attachedRenderer||!swimSceneCallback.load()||!read||
       !valid_ads_callback(reinterpret_cast<bf2oe_lens_mvp::AdsActive>(read),mainModule)){
        report("swim_entry_hook_requires_active_renderer_and_reader");
        return 0;
    }
    if(!bf2oe_swim_entry_boundary::install(renderer)){
        report("swim_entry_geometry_hook_unavailable");
        return 0;
    }
    swimEntryCallback.store(read);
    report("swim_entry_geometry_hook_installed");
    return reinterpret_cast<DWORD>(bf2oe_swim_entry_boundary::imageBase+bf2oe_swim_entry_boundary::BundledMeshTable);
}
BOOL WINAPI DllMain(HMODULE module,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH)selfModule=module;return TRUE;}
