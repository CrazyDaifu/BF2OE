#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#include "texture_marker_priority.hpp"
#include "lens_mvp.hpp"
#include "lens_core.hpp"
#include "coverage.hpp"
#include "visible_coverage.hpp"
#include "live_mask_capture.hpp"
#include "live_mask_bounds.hpp"
#include "gpu_seed_runs.hpp"
#include "gpu_initial_proof.hpp"
#include "seed_run_model.hpp"
#include "ads_identity_lock.hpp"
#include "proven_identity_registry.hpp"
#include "static_draw_facts.hpp"
#include "fov_diagnostic_protocol.hpp"
#include "occlusion_region.hpp"
#include "shader_depth_policy.hpp"
#include "probe_budget.hpp"
#include "masked_zoom.hpp"
#include "ads_reticle_clip.hpp"
#include "hud_reticle_scope.hpp"
#include "region_scale.hpp"
#include "candidate_schedule.hpp"
#include "mcx_lens_selection.hpp"
#include "mcx_near_pane.hpp"
#include "current_bounds_readback.hpp"
#include "display_settings_protocol.hpp"
#include "lens_effect_policy.hpp"
#include "world_thermal_mask.hpp"
#include "underwater_postprocess.hpp"
#include "swim_postprocess_boundary.hpp"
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
static std::atomic<bf2oe_swim_entry::Read> swimEntryCallback{nullptr};
static std::atomic<bool> swimEntryDrawReported{false},swimEntryRejectReported{false};
static thread_local Device* primarySceneDevice=nullptr;
static float configuredRatio=1.5f,configuredMinimum=1.6f;
static DWORD configuredPreserveLensDetails=1;
static DWORD configuredEffects=bf2oe_lens_effect::Magnification;
static bool configuredWeaponEffects=false;
static bf2oe_lens_thermal::Style configuredThermalStyle;
static bool configuredThermalEnemyOnly=false;
static bool reticleScopeInstalled=false;
static bool thermal_available(){return (configuredEffects&bf2oe_lens_effect::Thermal)!=0;}
static bool world_mask_available(){return (configuredEffects&bf2oe_lens_effect::PostProcessing)!=0;}
static std::atomic<unsigned> configuredMaskRefreshFrames{2};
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
        char line[640];const int count=_snprintf_s(line,sizeof(line),_TRUNCATE,"PID=%lu stage=%s hr=0x%08lx role=N28_D63_MARKER_RECOVERY_DIAGNOSTICS ratio=%.6g threshold=%.6g preserve_lens_details=%lu region_scale_percent=%ld threshold_policy=target_strict_gt candidates=%llu selected=%llu replacements=%llu ads_skipped=%llu ads_errors=%llu\n",GetCurrentProcessId(),stage,static_cast<unsigned long>(hr),configuredRatio,configuredMinimum,configuredPreserveLensDetails,static_cast<long>(configuredRegionScalePercent),candidates,selected,replaced,adsSkipped,adsErrors);
        DWORD written=0;bool okay=false;
        if(count<=0)error=ERROR_INSUFFICIENT_BUFFER;
        else if(!WriteFile(file,line,static_cast<DWORD>(count),&written,nullptr))error=GetLastError();
        else {okay=written==static_cast<DWORD>(count);error=okay?ERROR_SUCCESS:ERROR_WRITE_FAULT;}
        CloseHandle(file);if(!okay)report_failure("log_file_write",error);
    }catch(...){OutputDebugStringA("BF2OE Lens MVP diagnostic write failed");}
}
#include "lens_selection.hpp"
#include "mcx_world_scene.hpp"
#include "material_candidate.hpp"
#include "auxiliary_device.hpp"
#include "manual_capture.hpp"
#include "performance_capture.hpp"
#include "motion_schedule_capture.hpp"
#include "mark_overlay.hpp"
#include "delegates.hpp"

static bool valid_ads_callback(bf2oe_lens_mvp::AdsActive callback,HMODULE main){
    if(!callback)return false;MEMORY_BASIC_INFORMATION info={};
    if(VirtualQuery(reinterpret_cast<LPCVOID>(callback),&info,sizeof(info))!=sizeof(info)||info.State!=MEM_COMMIT||info.Type!=MEM_IMAGE||info.AllocationBase!=main||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const DWORD access=info.Protect&0xff;return access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
}
#include "sight_render_binding.hpp"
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
    return (configuredEffects&bf2oe_lens_effect::AdsReticleClip)?effect_scalar(bf2oe_lens_effect::AdsHudReferenceRequest):0;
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
template<size_t N> static bool weapon_glass_name(const bf2oe_texture_marker::Result& texture,const char (&prefix)[N],const char* file){
    const unsigned count=bf2oe_texture_marker::canonical_length(texture);
    const unsigned leaf=unsigned(std::strlen(file)),path=sizeof(prefix)-1;
    if(count!=leaf&&count!=path+leaf)return false;
    for(unsigned i=0;i<count;++i){
        auto c=bf2oe_texture_marker::lower(static_cast<unsigned char>(texture.name[i]));
        const char want=count==leaf?file[i]:i<path?prefix[i]:file[i-path];
        if((c=='\\'?'/':c)!=want)return false;
    }
    return true;
}
static bool mk47_glass_name(const bf2oe_texture_marker::Result& value,const char* file){
    return weapon_glass_name(value,"objects/weapons/handheld/usrif_mk47/textures/",file);
}
static bool scar_scope_glass(const bf2oe_texture_marker::Result& value){
    return weapon_glass_name(value,"objects/weapons/handheld/vc_bf4_scarh/textures/","scopeglass");
}
static bool xm4_scope_glass(const bf2oe_texture_marker::Result& value){
    return weapon_glass_name(value,"objects/weapons/handheld/bocw_xm4/textures/","i_attach_t9_optic_holo_glass_c");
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

static bool alpha_candidate(IDirect3DDevice9* device,MaskDrawRecord& record,const char*& reason,
        const r6bridge::MaterialSnapshot& material,bf2oe_static_facts::Context& staticFacts,const bf2oe_proven_identity::Registry* hints=nullptr,
        bf2oe_perf::Diagnostic* diagnostic=nullptr,NearViewCheck live=nullptr){
    reason="reject_alpha_state";DWORD point=0;
    if(FAILED(device->GetRenderState(D3DRS_ALPHABLENDENABLE,&record.blend))||
       FAILED(device->GetRenderState(D3DRS_ALPHATESTENABLE,&record.alphaTest))||
       FAILED(device->GetRenderState(D3DRS_ZWRITEENABLE,&record.zwrite))||
       FAILED(device->GetRenderState(D3DRS_POINTSPRITEENABLE,&point))||
       !record.blend||record.zwrite||point)return false;
    reason="reject_supported_vertex_family";lens::Ref<IDirect3DVertexShader9> vs;
    if(FAILED(device->GetVertexShader(vs.out()))||!vs.p)return false;
    record.vertexShader=reinterpret_cast<uintptr_t>(vs.p);
    const auto shaderFacts=staticFacts.shader(vs.p);if(!shaderFacts.known)return false;
    record.legacyK1=shaderFacts.legacyK1;
    if(!record.legacyK1&&!bf2oe_material::eligible(material)&&!bf2oe_material::probe_unknown_technique(material)){
        // Only shortlist after the blend and projection-program checks.
        if(!hints||!shaderFacts.position78||
           (!bf2oe_candidate_schedule::aperture_counts(record.draw.vertices,record.draw.primitives)&&
            !std::any_of(hints->slots.begin(),hints->slots.end(),
                [&](const auto& slot){return slot.used&&bf2oe_candidate_schedule::paired_counts(
                    record.draw.vertices,record.draw.primitives,slot.key);}))){
            reason=bf2oe_material::rejects(material)?"reject_material_double_alpha":"reject_material_unproven";
            return false;
        }
    }
    if(!record.legacyK1){
        // c80/c81 may simply be left over from an earlier draw. Require an
        // actual final-position dependency on the same current 1P projection.
        reason="reject_current_1P_position_program_unknown";
        if(!shaderFacts.position78)return false;
    }
    lens::Ref<IDirect3DPixelShader9> ps;
    if(SUCCEEDED(device->GetPixelShader(ps.out())))record.pixelShader=reinterpret_cast<uintptr_t>(ps.p);
    reason="reject_packed_declaration";lens::Ref<IDirect3DVertexDeclaration9> declaration;
    if(FAILED(device->GetVertexDeclaration(declaration.out()))||!declaration.p)return false;
    const auto declarationFacts=staticFacts.declaration(declaration.p);
    if(!declarationFacts.known||!declarationFacts.packed24)return false;
    reason="reject_supported_1P_projection";
    if(FAILED(device->GetVertexShaderConstantF(78,record.projection,4)))return false;
    const float* projection=record.projection+8;
    if(!first_person_rows(projection,projection+4,live)){
        if(diagnostic&&!diagnostic->rejectedDraw[2]){
            const auto& a=record.draw;
            diagnostic->rejectedDraw={uint32_t(a.base),a.minimum,a.vertices,a.first,a.primitives};
            std::memcpy(diagnostic->rejectedRows.data(),projection,sizeof diagnostic->rejectedRows);
        }
        return false;
    }
    reason="reject_stream";lens::Ref<IDirect3DVertexBuffer9> stream;lens::Ref<IDirect3DIndexBuffer9> index;UINT frequency=0;
    if(FAILED(device->GetStreamSource(0,stream.out(),&record.offset,&record.stride))||!stream.p||record.stride!=24||
       FAILED(device->GetStreamSourceFreq(0,&frequency))||frequency!=1||
       FAILED(stream.p->GetDesc(&record.vb))||FAILED(device->GetIndices(index.out()))||!index.p||FAILED(index.p->GetDesc(&record.ib)))return false;
    record.vertexBuffer=reinterpret_cast<uintptr_t>(stream.p);record.indexBuffer=reinterpret_cast<uintptr_t>(index.p);
    reason="reject_viewport";
    if(FAILED(device->GetViewport(&record.viewport))||!record.viewport.Width||!record.viewport.Height||
       FAILED(device->GetRenderState(D3DRS_CULLMODE,&record.cull)))return false;
    if(hints&&!record.legacyK1){
        // Reuse this draw's shader reference and immutable parser cache.
        // Never manufacture a material token or interpret a missing name as a marker.
        const auto facts=staticFacts.pixel_shader(ps.p);
        if(!facts.known){reason="reject_material_unproven";return false;}
        record.independentDepth=facts.clipDepth;
        record.sampledTexture0=facts.diffuseSampler.supports_aperture();
    }
    reason=record.legacyK1?"candidate_legacy_K1_1P":"candidate_current_double_alpha_packed_1P";return true;
}

static bool same_material(const r6bridge::MaterialSnapshot& a,const r6bridge::MaterialSnapshot& b){
    return a.classification==b.classification&&a.reason==b.reason&&a.format==b.format&&a.alpha==b.alpha&&
        a.techniqueLength==b.techniqueLength&&a.techniqueLength<sizeof(a.technique)&&!memcmp(a.technique,b.technique,a.techniqueLength);
}
static bool locked_draw_record(IDirect3DDevice9* d,MaskDrawRecord& r,bf2oe_ads_lock::State& lock,IDirect3DVertexDeclaration9* expectedDeclaration,bool newRoute,const r6bridge::MaterialSnapshot& material,const r6bridge::MaterialSnapshot& acceptedMaterial,NearViewCheck live){
    if(!lock.active)return false;
    const auto& k=lock.key;
    if(uint32_t(r.draw.type)!=k[8]||uint32_t(r.draw.base)!=k[9]||r.draw.minimum!=k[10]||r.draw.vertices!=k[11]||r.draw.first!=k[12]||r.draw.primitives!=k[13])return false;
    lens::Ref<IDirect3DVertexShader9> vs;lens::Ref<IDirect3DPixelShader9> ps;
    lens::Ref<IDirect3DVertexBuffer9> vb;lens::Ref<IDirect3DIndexBuffer9> ib;UINT stride=0;
    if(FAILED(d->GetVertexShader(vs.out()))||FAILED(d->GetPixelShader(ps.out()))||
       FAILED(d->GetStreamSource(0,vb.out(),&r.offset,&stride))||FAILED(d->GetIndices(ib.out())))return false;
    r.vertexShader=uintptr_t(vs.p);r.pixelShader=uintptr_t(ps.p);r.vertexBuffer=uintptr_t(vb.p);r.indexBuffer=uintptr_t(ib.p);
    if(r.vertexBuffer!=k[4]||r.indexBuffer!=k[5]||r.offset!=k[36])return false; // unrelated geometry is not lock invalidation
    if(r.vertexShader!=k[6]||r.pixelShader!=k[7]||stride!=24){return false;}
    if(FAILED(d->GetViewport(&r.viewport))||FAILED(d->GetRenderState(D3DRS_CULLMODE,&r.cull))||
       FAILED(d->GetRenderState(D3DRS_ALPHABLENDENABLE,&r.blend))||FAILED(d->GetRenderState(D3DRS_ALPHATESTENABLE,&r.alphaTest)))return false;
    lens::Ref<IDirect3DVertexDeclaration9> declaration;UINT frequency=0;DWORD point=0;
    if(FAILED(d->GetVertexDeclaration(declaration.out()))||declaration.p!=expectedDeclaration||
       FAILED(d->GetStreamSourceFreq(0,&frequency))||frequency!=1||FAILED(d->GetRenderState(D3DRS_ZWRITEENABLE,&r.zwrite))||
       FAILED(d->GetRenderState(D3DRS_POINTSPRITEENABLE,&point))||r.zwrite||point){return false;}
    if(newRoute&&!same_material(material,acceptedMaterial))return false;
    // A matching mesh can be drawn under another view, including on K1.
    float projection[8];
    if(FAILED(d->GetVertexShaderConstantF(80,projection,2))||
       !first_person_rows(projection,projection+4,live))return false;
    r.legacyK1=!newRoute;return true;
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
Device::Device(IDirect3DDevice9* value,Factory* factory):real(value),owner(factory){
    real->QueryInterface(__uuidof(IDirect3DDevice9Ex),reinterpret_cast<void**>(&ext));
    bf2oe_auxiliary::Route route=bf2oe_auxiliary::Route::Passthrough;
    auxiliary=bf2oe_auxiliary::acquire(real,route);
    auxiliaryNative=route!=bf2oe_auxiliary::Route::Passthrough;
    owner->AddRef();++totals.devices;++totals.liveDevices;
    const char* stage=route==bf2oe_auxiliary::Route::SystemDevice?"auxiliary_windows_d3d9_native_device":
        route==bf2oe_auxiliary::Route::UnwrappedProxy?"N4_auxiliary_unwrapped_native_draw_retains_proxy":
        "N4_auxiliary_normal_D3D9_no_supported_unwrap";
    report(stage);
    if(auxiliaryNative)summary.glass.prepareShader(auxiliary);
    effect_scalar(28,1);
    report("device_created_Normal_auto_F9_toggle_F8_Force_no_image_diagnostics");
}
void Device::clear_effect(){if(mode!=LensMode::Normal)effect_scalar(28,unsigned(mode));effect_query(0);effectArmed=false;effectPlayer=effectActor=effectWeapon=pairedZoom=pairedLevel=0;}
bool Device::current_tail(float* ratio){
    if(mode!=LensMode::Normal||!effectArmed||!fov_query(probe)||probe.ads||probe.level||
       !probe.player||!probe.actor||!probe.weapon||!probe.zoom||probe.player!=effectPlayer||
       probe.actor!=effectActor||probe.weapon!=effectWeapon||!effect_query(2,&probe))return false;
    float value=0;if(!effect_ratio(probe,value))return false;if(ratio)*ratio=value;probeRead=true;return true;
}
void Device::clear_active_lock(bool keepReference){
    if(!keepReference)seedRuns.committedKey={};
    if(!keepReference)xm4SortHistory={};
    mcxCoverageCadence.clear();adsClipOnly=false;adsPending=false;adsPendingRows=false;adsPendingSince=0;adsLockNew=false;adsOriginalClipDepth=true;adsProofRequiresMarker=false;adsMaterial={};adsDeclaration.reset();adsLock.clear();for(auto* p:adsObjects)p->Release();adsObjects.clear();currentLiveMask=false;}
void Device::clear_proven_identities(){
    seedRuns.sortHints={};provenIdentities.clear();
    for(auto& entry:provenDraws){for(auto* object:entry.objects)object->Release();entry.objects.clear();entry.material={};entry.newRoute=false;entry.proofRequiresMarker=false;entry.originalClipDepth=true;}
}
void Device::clear_historical_hints(){
    for(auto& bounds:historicalK1Footprint)bounds={};
    for(auto& size:centeredK1)size={};
    waitingHints={};waitingDrawFrame=0;summary.glass.forget();
    historicalHints.clear();historicalOpportunity=false;
    for(auto& entry:historicalDraws){for(auto* object:entry.objects)object->Release();entry.objects.clear();entry.material={};entry.newRoute=false;entry.proofRequiresMarker=false;}
}
void Device::remember_historical_hint(const std::array<uint32_t,37>& key,bool newRoute,const r6bridge::MaterialSnapshot& material,bool proofRequiresMarker){
    // Pin a confirmed current aperture. History cannot authorize rendering.
    const int existing=historicalHints.find(key);
    if(existing>=0&&historicalDraws[existing].level==probe.level&&historicalDraws[existing].newRoute==newRoute&&historicalDraws[existing].proofRequiresMarker==proofRequiresMarker&&same_material(historicalDraws[existing].material,material)){
        historicalHints.commit(unsigned(existing),key);return;
    }
    std::vector<IUnknown*> pins;
    for(unsigned i:{4u,5u,6u,7u,20u,21u,35u})if(key[i])pins.push_back(reinterpret_cast<IUnknown*>(uintptr_t(key[i])));
    for(auto* object:pins)object->AddRef();
    const unsigned index=historicalHints.slot_for(key);auto& entry=historicalDraws[index];
    historicalK1Footprint[index]={};centeredK1[index]={};
    for(auto* object:entry.objects)object->Release();
    entry.objects.swap(pins);entry.level=probe.level;entry.material=material;entry.newRoute=newRoute;entry.proofRequiresMarker=proofRequiresMarker;
    historicalHints.commit(index,key);
}
bool Device::historical_hint_matches(const std::array<uint32_t,37>& key,bool newRoute,const r6bridge::MaterialSnapshot& material){
    // RT, viewport and scissor are part of the exact lookup below. Another
    // draw domain in this frame cannot retire this owner's pinned identity.
    const int index=historicalHints.find(key);if(index<0)return false;
    const auto& entry=historicalDraws[index];
    if(entry.level!=probe.level||entry.newRoute!=newRoute||(entry.proofRequiresMarker&&currentTextureMarker.status!=bf2oe_texture_marker::Status::Marked)||(newRoute&&!same_material(entry.material,material))){
        historicalHints.erase(unsigned(index));historicalK1Footprint[index]={};centeredK1[index]={};
        for(auto* object:entry.objects)object->Release();
        historicalDraws[index].objects.clear();return false;
    }
    return true;
}
// An authenticated exit tail may still use this interval's camera ticket.
// Retire live tracking and screen-space data, leaving only pinned search hints.
void Device::release_lens_view(){
    zoomReturn.clear();clear_active_lock();clear_proven_identities();
    for(auto& bounds:historicalK1Footprint)bounds={};
    cacheValid=false;cachedMask.clear();reticleClip.invalidate();waitingDrawFrame=0;
    legacyPreferred=false;legacyMisses=0;frameLegacySelected=false;
}
void Device::clear_ads_lock(){zoomReturn.clear();clear_active_lock();clear_proven_identities();clear_historical_hints();}
void Device::check_proven_owner(const std::array<uint32_t,4>& ownerKey){
    for(const auto& slot:historicalHints.slots)if(slot.used){
        for(unsigned i=0;i<4;++i)if(slot.key[i]!=ownerKey[i]){clear_historical_hints();break;}
    }
    for(const auto& slot:provenIdentities.slots)if(slot.used){
        for(unsigned i=0;i<4;++i)if(slot.key[i]!=ownerKey[i]){clear_ads_lock();return;}
    }
}
void Device::remember_proven_identity(bool legacyRows,unsigned hudSight){
    if(!adsLock.active||adsObjects.empty())return;
    for(unsigned i=0;i<4;++i)if(provenIdentities.slots[i].used){
        const auto& key=provenIdentities.slots[i].key;bool sameFamily=true;
        for(unsigned j=0;j<37;++j)if(j!=9&&j!=12&&key[j]!=adsLock.key[j])sameFamily=false;
        if(!sameFamily||provenDraws[i].level!=probe.level||provenDraws[i].newRoute!=adsLockNew||provenDraws[i].proofRequiresMarker!=adsProofRequiresMarker||
           (adsLockNew&&!same_material(provenDraws[i].material,adsMaterial))){clear_proven_identities();break;}
    }
    const int existing=provenIdentities.find(adsLock.key);
    if(existing>=0){
        if(provenDraws[existing].hudSight)provenDraws[existing].hudSight=hudSight;
        provenIdentities.commit(unsigned(existing),adsLock.key);return;
    }
    // Allocate before changing the registry or acquiring COM references.
    std::vector<IUnknown*> pins=adsObjects;
    for(auto* object:pins)object->AddRef();
    const unsigned index=provenIdentities.slot_for(adsLock.key);
    auto& entry=provenDraws[index];
    for(auto* object:entry.objects)object->Release();
    entry.objects.swap(pins);entry.level=probe.level;entry.hudSight=hudSight;entry.newRoute=adsLockNew;entry.legacyRows=legacyRows;
    entry.originalClipDepth=adsOriginalClipDepth;entry.material=adsMaterial;entry.proofRequiresMarker=adsProofRequiresMarker;
    provenIdentities.commit(index,adsLock.key);
}
bool Device::restore_proven_identity(const std::array<uint32_t,37>& key,bool newRoute,const r6bridge::MaterialSnapshot& material,unsigned sight){
    if(liveFollowBlocked)return false;
    // Only restore an exact current key. Keep pins for unrelated pass domains.
    const int index=provenIdentities.find(key);if(index<0)return false;
    const auto& entry=provenDraws[index];
    // Independently certified alpha-sort ranges may alternate before zoom.
    // A HUD-only identity cannot displace a real zoom lock or cross sights.
    if(entry.hudSight&&(entry.hudSight!=sight||(adsLock.active&&!adsClipOnly)))return false;
    if(entry.level!=probe.level||entry.newRoute!=newRoute||(entry.proofRequiresMarker&&currentTextureMarker.status!=bf2oe_texture_marker::Status::Marked)||(newRoute&&!same_material(material,entry.material)))return false;
    hold_ads_lock(key,newRoute,newRoute?&entry.material:nullptr,entry.originalClipDepth,entry.proofRequiresMarker);
    if(!adsLock.active){clear_proven_identities();liveFollowBlocked=true;return false;}
    adsClipOnly=entry.hudSight!=0;
    return true;
}
void Device::hold_ads_lock(const std::array<uint32_t,37>& key,bool newRoute,const r6bridge::MaterialSnapshot* material,bool originalClipDepth,bool proofRequiresMarker){
    clear_active_lock(seedRuns.committedKey==key&&provenIdentities.find(key)>=0);
    // Pin resource identities for this bounded ADS episode, preventing address reuse.
    for(unsigned i:{4u,5u,6u,7u,20u,21u,35u})if(key[i]){auto* p=reinterpret_cast<IUnknown*>(uintptr_t(key[i]));adsObjects.push_back(p);p->AddRef();}
    if(FAILED(auxiliary->GetVertexDeclaration(adsDeclaration.out()))||!adsDeclaration.p){clear_active_lock();return;}
    adsLock.acquire(key);adsLockNew=newRoute;adsOriginalClipDepth=originalClipDepth;adsProofRequiresMarker=newRoute&&proofRequiresMarker;if(material)adsMaterial=*material;
}
void Device::clear_probe(bool preserveHistory){zoomReturn.clear();waitingDrawFrame=0;idleDrawProbeCleared=false;scarPaneOwner={};scarPaneSight=0;mk47PaneOwner={};mcxQueryFrame=~uint64_t(0);for(auto& bounds:historicalK1Footprint)bounds={};reticleClip.invalidate();mcxOpticSelection.clear();if(!preserveHistory){textureMarkers.clear();selectedMarked=false;}seedProofReason="not_evaluated";replacementValidationUsed=false;liveFollowBlocked=false;initialGpuBlocked=false;if(preserveHistory){clear_active_lock();clear_proven_identities();}else clear_ads_lock();cachedMask.clear();cachedRadial={};cacheValid=false;legacyFailures.clear();probe=bf2oe_fov_probe::Sample{};probeRead=false;mask.begin_frame();zoom.replayReady=false;newProbeBudget.clear();legacyPreferred=false;legacyMisses=0;frameLegacySelected=false;}
void Device::clear_gpu(){mcxWorld.reset();mcxNearPane.reset();reticleClip.reset();thermalPostReplay.clear();thermalPostColor.clear();thermalPostColorReady=false;worldHeat.reset();sceneColor.reset();worldBoundarySeen=nearViewActive=worldHeatAdsKnown=worldHeatAds=false;worldMaskEffect=worldEnemyTeam=0;worldEnemyDrawn=false;mcxCurrentBounds.reset();markerRecovery.clear();textureMarkers.clear();selectedMarked=false;effect_scalar(28,0);staticFacts.reset_all();initialProof.reset_all();rawObservation.reset_all();seedRuns.reset_all();liveBounds.reset_all();liveCapture.reset_all();markerOverlay.reset_all();cachedMask.reset_all();summary.reset_all();mask.reset_all();observation.reset_all();retainedObservation.reset_all();zoom.reset_all();clear_probe();}
bf2oe_mcx_optic::State Device::current_mcx_optic(const bf2oe_fov_probe::Sample& sample){
    const std::array<uint32_t,4> ownerKey{sample.player,sample.actor,sample.weapon,sample.zoom};
    if(mcxQueryFrame!=frameSerial||mcxQueryOwner!=ownerKey){
        mcxQueryState=mcx_optic_query(sample);mcxQueryOwner=ownerKey;mcxQueryFrame=frameSerial;
    }
    return mcxQueryState;
}
bf2oe_texture_marker::Result Device::read_texture_marker(const r6bridge::Token* token,bool manual,bool verifyOptic){
    auto& diag=performance.frame().diagnostic;
    if(!token||!r6bridge::ConsumedCurrent(*token))return {};
    if(manual)++diag.manualMarkerReads;else ++diag.markerNameReads;auto result=r6bridge::ReadTextureMarker(*token,0);
    if(result.reason==bf2oe_texture_marker::Reason::BindingUnknown||
       (verifyOptic&&result.status==bf2oe_texture_marker::Status::Unmarked&&
        (bf2oe_texture_marker::scope_glass(result)||bf2oe_mcx_lens::glass_name(result)||scar_scope_glass(result)||xm4_scope_glass(result)))){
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
void Device::gate(const char* reason,HRESULT hr){if(currentTextureMarker.status==bf2oe_texture_marker::Status::Marked){auto& d=performance.frame().diagnostic;++d.markerRejected;d.markerReason=reason?reason:"unknown_gate";}manualCapture.note_reason(reason);++gates[reason?reason:"unknown_gate"];if(FAILED(hr))lastError=hr;if(rejectReports++<8)report(reason?reason:"unknown_gate",hr);}
void Device::report_mode(const char* stage,HRESULT hr){char line[256];_snprintf_s(line,sizeof(line),_TRUNCATE,"mode=%s detail_redraws=%llu cpu_display_divisor=%u spatial_percent=%u radial_valid=%u radii_px=%.3f,%.3f %s",mode==LensMode::Normal?"Normal":mode==LensMode::Force?"Force":"Off",detailRedraws,displayDivisor,spatialTransitionPercent,cachedRadial.valid?1u:0u,cachedRadial.radiusX,cachedRadial.radiusY,stage);report(line,hr,candidates,selected,replacements,adsSkipped,adsErrors);}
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
    r6bridge::InvalidateAll();
    if(next!=LensMode::Off&&captureDisabled){report_mode("mode_request_disabled_after_GPU_restore_failure",E_FAIL);return;}
    // Resources survive ADS/mode transitions; only borrowed contents and arm
    // are invalidated. Every later candidate clears/renders/reads a fresh mask.
    clear_effect();clear_probe();report_gates();mode=next;effect_scalar(28,extentResetPending?0u:unsigned(mode));
    hadAds=searchStarted=searchTimedOut=acceptedEver=false;
    frameEligible=frameComposited=false;replacementValidationUsed=false;started=0;gates.clear();
    candidates=selected=replacements=adsSkipped=adsErrors=detailRedraws=0;reports=rejectReports=adsSkipReports=adsErrorReports=0;lastError=S_OK;
    report_mode("mode_changed_F9_Normal_F8_Force_GPU_retained_no_image_diagnostics_world_already_drawn_not_rewound");
}
void Device::tick(){
    if(!configuredEffects)return;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!extentResetPending)effect_scalar(28,captureDisabled||resetPending?0u:unsigned(mode));
    const bool down=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
    const bool forceDown=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if(pid==GetCurrentProcessId()){
        if(down&&!keyDown){set_mode(mode==LensMode::Normal?LensMode::Off:LensMode::Normal);bf2oe_notice::mode_changed(9,unsigned(mode),captureDisabled);}
        // F8 wins if both rising edges occur in the same poll.
        if(forceDown&&!forceKeyDown){set_mode(mode==LensMode::Force?LensMode::Off:LensMode::Force);bf2oe_notice::mode_changed(8,unsigned(mode),captureDisabled);}
    }
    const bool allowMark=mode==LensMode::Force&&!captureDisabled;
    manualCapture.key((GetAsyncKeyState(VK_F7)&0x8000)!=0,pid==GetCurrentProcessId(),allowMark);manualCapture.begin_frame();
    performance.key((GetAsyncKeyState(VK_F6)&0x8000)!=0,pid==GetCurrentProcessId(),true); // CPU-only F6 also permits Off/Normal AB.
    auto callback=effectControlCallback.load();if(callback){try{bool failed=false;const int frames=effect_query_seh(callback,7,0,0,0,&failed);if(!failed&&frames>=1&&frames<=30)configuredMaskRefreshFrames=unsigned(frames);}catch(...){report_mode("mask_refresh_callback_failed",E_FAIL);}}
    bf2oe_lens_display::Parameters display;
    if(callback){try{bool failed=false;const int raw=effect_query_seh(callback,8,0,0,0,&failed);
        if(!failed)bf2oe_lens_display::decode(unsigned(raw),display);
    }catch(...){report_mode("display_settings_callback_failed_defaults",E_FAIL);}}
    unsigned extentPercent=bf2oe_component_extent::DefaultPercent;
    if(callback){try{bool failed=false;const int raw=effect_query_seh(callback,32,0,0,0,&failed);
        if(!failed)extentPercent=bf2oe_component_extent::sanitize(unsigned(raw));
    }catch(...){report_mode("maximum_extent_callback_failed_default",E_FAIL);}}
    if(displayDivisor!=display.divisor||spatialTransitionPercent!=display.percent||maximumExtentPercent!=extentPercent){
        if(maximumExtentPercent!=extentPercent){
            textureMarkers.clear();selectedMarked=false;extentResetPending=true;extentResetAcknowledged=false;clear_effect();
        }
        maximumExtentPercent=extentPercent;
        displayDivisor=display.divisor;spatialTransitionPercent=display.percent;
        clear_ads_lock();cacheValid=false;cachedMask.reset_default();zoom.reset_default();cachedRadial={};
        report_mode("display_settings_changed_mask_and_replay_invalidated");
    }
    // A busy native lock is not a reset acknowledgment. Retry even at the same cap.
    if(extentResetPending){
        if(!extentResetAcknowledged)extentResetAcknowledged=effect_scalar(28,0)==1u;
        if(extentResetAcknowledged&&effect_scalar(28,captureDisabled||resetPending?0u:unsigned(mode))==1u){
            extentResetPending=false;extentResetAcknowledged=false;
        }
    }
    keyDown=down;forceKeyDown=forceDown;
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
    mcxWorld.begin_frame(worldBoundarySeen);worldHeat.begin_frame();sceneColor.reset();
    worldBoundarySeen=nearViewActive=worldHeatAdsKnown=worldHeatAds=false;
    worldMaskEffect=worldEnemyTeam=0;worldEnemyDrawn=false;
    manualCapture.end_frame();textureMarkers.finish(frameSerial);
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

    if(mode!=LensMode::Off){
        bool failed=false;const bool ads=ads_query(failed);
        const bool tail=!failed&&!ads&&current_tail();
        if(!ads&&!tail){clear_effect();if(hadAds){clear_probe(!failed);hadAds=searchStarted=searchTimedOut=acceptedEver=false;report_mode("ADS_exit_original_FOV_and_draw_GPU_retained");}}
        else if(adsPending&&DWORD(GetTickCount()-adsPendingSince)>=3000u){
            clear_effect();clear_probe();searchTimedOut=true;
            report_mode("pending_region_camera_timeout_until_ADS_exit");
        }
        else if(!frameEligible){
            // Keep only the arm for a short gap after a real paired composite.
            // Request 3 still expires the applied camera ticket on every Present.
            bool keepArm=adsPending&&effectArmed;
            if(!keepArm&&ads&&!failed&&mode==LensMode::Normal&&effectArmed&&pairedZoom&&
               frameSerial-pairedFrame<=3u&&DWORD(GetTickCount()-pairedTick)<=120u){
                bf2oe_fov_probe::Sample current{};
                keepArm=fov_query(current)&&current.ads&&current.player==effectPlayer&&
                    current.actor==effectActor&&current.weapon==effectWeapon&&
                    current.zoom==pairedZoom&&current.level==pairedLevel&&effect_mode()==1;
            }
            if(!keepArm)clear_effect();
            if(searchStarted&&!acceptedEver&&!searchTimedOut&&DWORD(GetTickCount()-started)>=3000u){
                searchTimedOut=true;clear_effect();clear_probe();report_gates();report_mode("initial_ADS_region_timeout_mode_remains_on_GPU_retained");
            }
        }
    }
    // This is only a bounded applied-ticket epoch, not a proven world-frame ID.
    if(mode==LensMode::Normal)effect_query(3);else clear_effect();
    if(legacyPreferred&&!frameLegacySelected){if(++legacyMisses>=2)legacyPreferred=false;}
    else if(frameLegacySelected)legacyMisses=0;
    frameLegacySelected=false;newProbeBudget.next_frame();
    if(!frameEligible){cacheValid=false;cachedMask.clear();}
    auto& diag=performance.frame().diagnostic;
    diag.configuredLensRatio=configuredRatio;diag.configuredMinimumMagnification=configuredMinimum;
    diag.sampled=(frameSerial%64u)==0;diag.searchTimedOut=searchTimedOut;diag.hadAds=hadAds;diag.acceptedEver=acceptedEver;
    diag.maximumExtentPercent=maximumExtentPercent;diag.divisor=displayDivisor;diag.spatialPercent=spatialTransitionPercent;diag.refreshFrames=configuredMaskRefreshFrames.load();
    diag.radialValid=cachedRadial.valid;diag.radialReason=cachedRadial.reason;
    for(const auto& slot:provenIdentities.slots)if(slot.used)++diag.provenIdentityCount;
    for(const auto& slot:historicalHints.slots)if(slot.used)++diag.historicalHintCount;
    diag.adsIdentityLocked=adsLock.active;diag.seedIdentityLocked=adsLock.active&&adsLockNew;diag.pendingIdentity=adsLock.active&&adsPending;diag.pendingRows=diag.pendingIdentity&&adsPendingRows;diag.seedProofReason=seedProofReason;diag.liveFollowBlocked=liveFollowBlocked;diag.currentMaskFrame=currentLiveMask?currentLiveFrame:0;
    diag.currentMaskReady=currentLiveMask;if(!diag.actualMaskDivisor)diag.actualMaskDivisor=currentLiveMask?1u:(cacheValid?cachedMask.displayDivisor:0u);
    // A not-yet-composited selection must not monopolize eight missing frames.
    // Finish the whole frame first: an exact later draw still preserves pending.
    if(adsPending&&adsLock.active&&!adsLock.seen){clear_active_lock();cacheValid=false;cachedMask.clear();++diag.pendingMissingReleased;}
    if(legacyFailures.entryUsed&&legacyFailures.entryFrame==frameSerial&&diag.alphaCandidatePassed>1)
        legacyFailures.competing=true;
    if(diag.alphaCandidatePassed>1)newProbeBudget.cold.competing=true;
    adsLock.end_frame();
    if(!adsLock.active)zoomReturn.clear();
    if(!adsLock.active&&!adsObjects.empty()){
        // Release scheduling priority. A still-pinned successful draw may return
        // after its reload animation and resume from its last visible bounds.
        clear_active_lock(provenIdentities.find(seedRuns.committedKey)>=0);
    }
    if(mode==LensMode::Normal&&performance.check_thermal_gap()){
        bf2oe_fov_probe::Sample current{};
        if(fov_query(current)&&current.ads&&current.level&&(weapon_effects(&current)&bf2oe_lens_effect::Thermal))
            performance.thermal_gap({current.player,current.actor,current.weapon,current.zoom});
    }
    performance.end_frame(unsigned(mode));currentLiveMask=false;
    ++frameSerial;
    frameEligible=frameComposited=false;replacementValidationUsed=false;
}
void Device::draw_marker(IDirect3DSurface9* backbuffer){
    std::lock_guard<std::recursive_mutex> lock(mutex);const auto view=bf2oe_notice::snapshot();const auto modeView=bf2oe_notice::mode_snapshot();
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
        if(glassWarmupPending&&auxiliaryNative&&mode==LensMode::Normal&&
           (configuredEffects&bf2oe_lens_effect::Magnification)){
            glassWarmupPending=false;
            if(!summary.width&&!gpu_summary::warm_glass(auxiliary,summary)){
                captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
                gate("glass_warmup_restore_failed");
            }
        }
        if(swimSceneCallback.load())primarySceneDevice=this;
    }
    return hr;
}
HRESULT Device::EndScene() {
    if(primarySceneDevice==this){
        bf2oe_swim_entry_boundary::finish();
        primarySceneDevice=nullptr;
    }
    const HRESULT hr=real->EndScene();
    if(SUCCEEDED(hr))gameSceneBegun=false;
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
    if(!active||!swimSceneCallback.load())return;
    auto* data=static_cast<const BYTE*>(renderer);
    if(!data||data[NearViewFlag]!=1||
       *reinterpret_cast<IDirect3DDevice9* const*>(data+DeviceSlot)!=
           static_cast<IDirect3DDevice9*>(active))return;
    try{active->draw_swim_postprocess();}
    catch(...){report("swim_postprocess_dispatch_failed",E_FAIL);}
}

// The same device can be presented through Device or Swap. Count the
// outermost main chain return; auxiliary swap chains cannot qualify a draw.
struct MotionPresentScope {
    static thread_local unsigned depth;
    Device& device;
    bool pending=false;
    MotionPresentScope(Device& d,IDirect3DSwapChain9* swap):device(d){
        if(depth++!=0)return;
        bool down=(GetAsyncKeyState(VK_F10)&0x8000)&&(GetAsyncKeyState(VK_CONTROL)&0x8000);
        if(!d.motionSchedule.needsPresent(down))return;
        std::lock_guard<std::recursive_mutex> lock(d.mutex);
        if(swap){
            coverage::Ref<IDirect3DSwapChain9> primary;
            if(FAILED(d.real->GetSwapChain(0,primary.out()))||primary.p!=swap){
                if(d.motionSchedule.active())d.motionSchedule.discardScope();
                return;
            }
        }
        pending=d.motionSchedule.before(effect_scalar);
        if(down){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);down=pid==GetCurrentProcessId();}
        d.motionSchedule.key(down,effect_scalar);
    }
    ~MotionPresentScope(){--depth;}
    void after(HRESULT hr){
        if(!pending)return;
        std::lock_guard<std::recursive_mutex> lock(device.mutex);
        device.motionSchedule.after(hr,effect_scalar);
    }
};
thread_local unsigned MotionPresentScope::depth=0;

HRESULT Device::Present(const RECT* source,const RECT* destination,HWND window,const RGNDATA* region){
    MotionPresentScope motion(*this,nullptr);
    finish_frame();tick();coverage::Ref<IDirect3DSurface9> back;
    if(SUCCEEDED(real->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,back.out())))draw_marker(back.p);
    const auto began=bf2oe_perf::clock();const HRESULT hr=real->Present(source,destination,window,region);performance.present_return(bf2oe_perf::clock()-began);motion.after(hr);return hr;
}
HRESULT Device::PresentEx(const RECT* source,const RECT* destination,HWND window,const RGNDATA* region,DWORD flags){
    if(!ext)return D3DERR_NOTAVAILABLE;
    MotionPresentScope motion(*this,nullptr);
    finish_frame();tick();coverage::Ref<IDirect3DSurface9> back;
    if(SUCCEEDED(real->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,back.out())))draw_marker(back.p);
    const auto began=bf2oe_perf::clock();const HRESULT hr=ext->PresentEx(source,destination,window,region,flags);performance.present_return(bf2oe_perf::clock()-began);motion.after(hr);return hr;
}
void Device::begin_reset(const char* stage) {
    motionSchedule.stop(effect_scalar,"device_reset");
    if(primarySceneDevice==this)primarySceneDevice=nullptr;
    underwater.reset();
    swimDrawReported=swimDropsReported=swimDrawErrorReported=false;
    if(!resetPending){resetResumeMode=captureDisabled?LensMode::Off:mode;resetPending=true;}
    performance.cancel("device_reset");manualCapture.cancel("device_reset");r6bridge::InvalidateAll();
    mode=LensMode::Off;clear_effect();clear_gpu();hadAds=searchStarted=acceptedEver=false;
    ++totals.resets;report(stage);
}

void Device::finish_reset(HRESULT hr,const char* stage) {
    if(FAILED(hr))return;
    gameSceneBegun=false;
    mode=captureDisabled?LensMode::Off:resetResumeMode;
    resetPending=false;
    if(auxiliaryNative)summary.glass.prepareShader(auxiliary);
    effect_scalar(28,unsigned(mode));
    report_mode(stage);
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* parameters){
    std::lock_guard<std::recursive_mutex> lock(mutex);
    begin_reset("Reset_inactive_private_resources_released");
    const HRESULT hr=real->Reset(parameters);
    finish_reset(hr,"Reset_success_user_mode_restored_fresh_resources");
    return hr;
}
HRESULT Device::ResetEx(D3DPRESENT_PARAMETERS* parameters,D3DDISPLAYMODEEX* displayMode){
    if(!ext)return D3DERR_NOTAVAILABLE;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    begin_reset("ResetEx_inactive_private_resources_released");
    const HRESULT hr=ext->ResetEx(parameters,displayMode);
    finish_reset(hr,"ResetEx_success_user_mode_restored_fresh_resources");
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
    ++gates[saved?(boundary?"mcx_world_before_weapon_depth":"mcx_world_before_opaque_1P"):"mcx_world_snapshot_failed"];
}
HRESULT Device::Clear(DWORD count,const D3DRECT* rects,DWORD flags,D3DCOLOR color,float depth,DWORD stencil){
    if(!(flags&(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER)))
        return real->Clear(count,rects,flags,color,depth,stencil);
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(flags&D3DCLEAR_ZBUFFER)nearViewActive=false;
    if(!r6bridge::InWorldDepthClear()||count||rects||flags!=D3DCLEAR_ZBUFFER||depth!=1.f){
        if(!replacing&&(flags&D3DCLEAR_TARGET)){
            if(sceneColor.p){
                coverage::Ref<IDirect3DSurface9> bound;
                if(FAILED(auxiliary->GetRenderTarget(0,bound.out()))||bound.p==sceneColor.p)sceneColor.reset();
            }
            mcxWorld.invalidate_bound(auxiliary);
        }
        if(worldHeatAds&&!replacing){
            if(flags&D3DCLEAR_TARGET)worldHeat.other_color_clear(auxiliary);
            if(flags&D3DCLEAR_ZBUFFER)worldHeat.other_depth_clear(auxiliary);
        }
        return real->Clear(count,rects,flags,color,depth,stencil);
    }
    if(worldBoundarySeen){sceneColor.reset();mcxWorld.invalidate_bound(auxiliary);worldHeat.discard_frame();}
    else if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&auxiliaryNative&&r6bridge::WorldThermalSupported()&&
            worldHeat.pending()&&world_heat_requested()&&
            (worldMaskEffect==bf2oe_lens_effect::Thermal||worldEnemyDrawn)){
        replacing=true;
        const auto result=worldHeat.before_world_clear(auxiliary);
        performance.frame().diagnostic.thermal.maskReady=result.ready&&result.restored;
        replacing=false;
        ++gates[result.stage];
        if(!result.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("world_heat_restore_failed",result.hr);}
        else if(gates[result.stage]==1)report_mode(result.stage,result.hr);
    }
    const bool firstWorldBoundary=!worldBoundarySeen;
    worldBoundarySeen=true;
    const HRESULT hr=real->Clear(count,rects,flags,color,depth,stencil);
    if(motionSchedule.active()&&gameSceneBegun&&!replacing&&auxiliaryNative)
        motionSchedule.boundary(auxiliary,hr,effect_scalar);
    if(FAILED(hr)){
        // RendDX9 can keep drawing after this clear fails. Discard the staged
        // world evidence and keep collection closed for the rest of this frame.
        sceneColor.reset();
        mcxWorld.done=true;
        mcxWorld.valid=mcxWorld.capturedAtBoundary=false;
        worldHeat.discard_frame();
        performance.frame().diagnostic.thermal.maskReady=false;
    }else if(firstWorldBoundary){
        nearViewActive=gameSceneBegun&&!replacing&&auxiliaryNative;
        // Record the live main-view target even without thermal. This is only
        // a surface/viewport receipt, with no copied pixels or GPU work.
        if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&auxiliaryNative&&adsLock.active){
            if(FAILED(auxiliary->GetViewport(&sceneViewport))||
               FAILED(auxiliary->GetRenderTarget(0,sceneColor.out())))sceneColor.reset();
        }
        observe_mcx_world(true);
    }
    return hr;
}
static std::array<uint32_t,37> mask_key(IDirect3DDevice9* d,const MaskDrawRecord& r,
        IDirect3DSurface9* target,IDirect3DSurface9* depth,const bf2oe_fov_probe::Sample& p){
    D3DSURFACE_DESC desc{};DWORD scissorEnabled=0;RECT clip{};lens::Ref<IDirect3DBaseTexture9> texture;
    if(!target||FAILED(target->GetDesc(&desc))||FAILED(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissorEnabled))||
       (scissorEnabled&&FAILED(d->GetScissorRect(&clip)))||FAILED(d->GetTexture(0,texture.out())))return {};
    uint32_t minz=0,maxz=0;memcpy(&minz,&r.viewport.MinZ,4);memcpy(&maxz,&r.viewport.MaxZ,4);
    return {p.player,p.actor,p.weapon,p.zoom,uint32_t(r.vertexBuffer),uint32_t(r.indexBuffer),uint32_t(r.vertexShader),uint32_t(r.pixelShader),
        uint32_t(r.draw.type),uint32_t(r.draw.base),r.draw.minimum,r.draw.vertices,r.draw.first,r.draw.primitives,
        r.viewport.X,r.viewport.Y,r.viewport.Width,r.viewport.Height,minz,maxz,uint32_t(target),uint32_t(depth),
        desc.Width,desc.Height,uint32_t(desc.Format),uint32_t(desc.MultiSampleType),desc.MultiSampleQuality,
        r.cull,r.blend,r.alphaTest,scissorEnabled,uint32_t(clip.left),uint32_t(clip.top),uint32_t(clip.right),uint32_t(clip.bottom),uint32_t(texture.p),r.offset};
}
HRESULT Device::try_lens(const coverage::DrawArgs& draw,masked_zoom::Replay* prepared,const r6bridge::MaterialSnapshot& material,const r6bridge::Token* materialToken,bool noMaterialScope){
    if(extentResetPending){gate("maximum_extent_native_reset_pending");return S_FALSE;}
    auto& diag=performance.frame().diagnostic;diag.sampled=(frameSerial%64u)==0;
    bf2oe_perf::DiagnosticTimer headTiming(diag,2);
    if(mode==LensMode::Force){bf2oe_perf::DiagnosticTimer timing(diag,0);clear_effect();}
    if(frameComposited||(reticleClip.valid&&reticleClip.alone&&reticleClip.frame==frameSerial)){
        if(materialToken&&(bf2oe_material::eligible(material)||bf2oe_material::probe_unknown_technique(material))&&textureMarkers.allow_read(frameSerial)){
            currentTextureMarker=read_texture_marker(materialToken);
            if(currentTextureMarker.status==bf2oe_texture_marker::Status::Marked&&(!selectedMarked||selectedMarkedKey!=(frameComposited?performance.frame().selectedKey:reticleClip.key))){
                bf2oe_fov_probe::Sample currentOwner{};MaskDrawRecord lateRecord;lateRecord.draw=draw;const char* lateReason=nullptr;
                if(alpha_candidate(auxiliary,lateRecord,lateReason,material,staticFacts,nullptr,nullptr,near_view_check(nearViewActive))){
                    if(fov_query(currentOwner)&&currentOwner.ads&&textureMarkers.current_owner({currentOwner.player,currentOwner.actor,currentOwner.weapon,currentOwner.zoom}))
                        textureMarkers.late(currentTextureMarker,frameSerial);
                    else textureMarkers.clear();
                }else {++diag.markerRejected;diag.markerReason=lateReason?lateReason:"late_marker_geometry_unproven";}
            }
        }
        if(frameComposited){++diag.compositedReturns;++gates["one_region_already_composited"];}
        else ++gates["reticle_aperture_already_selected"];
        return S_FALSE;
    }
    ++candidates;++performance.frame().count[bf2oe_perf::Candidates];bool callbackFailed=false;
    const bool ads=[&](){bf2oe_perf::DiagnosticTimer timing(diag,1);return ads_query(callbackFailed);}();bool exitingTail=false;
    if(callbackFailed){textureMarkers.clear();selectedMarked=false;++diag.adsErrors;}else if(ads)++diag.adsTrue;else ++diag.adsFalse;
    if(!ads){
        exitingTail=!callbackFailed&&current_tail();
    }
    if(!ads&&!exitingTail){
        ++adsSkipped;if(callbackFailed){++adsErrors;gate("ADS_callback_failed",E_FAIL);}else ++gates["ADS_inactive"];
        ++diag.nonAdsReturns;
        if(!callbackFailed&&materialToken&&r6bridge::ConsumedCurrent(*materialToken)&&
           (bf2oe_material::eligible(material)||bf2oe_material::probe_unknown_technique(material))&&
           staticFacts.allow_prewarm(frameSerial,GetTickCount())){
            lens::Ref<IDirect3DVertexShader9> vs;lens::Ref<IDirect3DVertexDeclaration9> declaration;
            bf2oe_static_facts::ShaderFacts shaderFacts{};
            bf2oe_static_facts::DeclarationFacts declarationFacts{};
            if(SUCCEEDED(auxiliary->GetVertexShader(vs.out()))&&vs.p)shaderFacts=staticFacts.shader(vs.p);
            if(SUCCEEDED(auxiliary->GetVertexDeclaration(declaration.out()))&&declaration.p)declarationFacts=staticFacts.declaration(declaration.p);
            if(shaderFacts.known&&shaderFacts.position78&&declarationFacts.known&&declarationFacts.packed24){
            currentTextureMarker=read_texture_marker(materialToken);
            bf2oe_fov_probe::Sample heldOwner{};
            if(fov_query(heldOwner)&&textureMarkers.current_owner({heldOwner.player,heldOwner.actor,heldOwner.weapon,heldOwner.zoom})){
                if(currentTextureMarker.status==bf2oe_texture_marker::Status::Marked){textureMarkers.remember(currentTextureMarker,true);++diag.markerHipSeen;}
            }else textureMarkers.clear();
                lens::Ref<IDirect3DPixelShader9> ps;
                if(SUCCEEDED(auxiliary->GetPixelShader(ps.out()))&&ps.p)staticFacts.pixel_shader(ps.p);
            }
        }
        {bf2oe_perf::DiagnosticTimer timing(diag,0);clear_effect();}
        // Native camera invalidation above is still causal for every draw.
        // Local ADS state needs one reset while successful HIP reads continue.
        if(mode!=LensMode::Normal||callbackFailed||!idleDrawProbeCleared){
            bf2oe_perf::DiagnosticTimer timing(diag,3);clear_probe(!callbackFailed);
            idleDrawProbeCleared=mode==LensMode::Normal&&!callbackFailed;
        }
        hadAds=searchStarted=searchTimedOut=acceptedEver=false;
        return S_FALSE;
    }
    idleDrawProbeCleared=false;
    if(!hadAds){markerRecovery.clear();textureMarkers.begin_ads(frameSerial);historicalFirstFrame=frameSerial;historicalOpportunity=true;++diag.searchStarts;hadAds=true;started=GetTickCount();newProbeBudget.start_ads(started);searchStarted=true;searchTimedOut=acceptedEver=false;}
    if(materialToken&&(bf2oe_material::eligible(material)||bf2oe_material::probe_unknown_technique(material))&&textureMarkers.allow_read(frameSerial))
        currentTextureMarker=read_texture_marker(materialToken);
    bool markedCandidate=currentTextureMarker.status==bf2oe_texture_marker::Status::Marked;
    bool timeoutRecovery=searchTimedOut;
    uint32_t recoveryNow=timeoutRecovery?GetTickCount():0;
    const bool mcxShapeHint=bf2oe_mcx_lens::shape(unsigned(draw.type),draw.vertices,draw.primitives)!=bf2oe_mcx_lens::Unrecognized;
    const bool mk47GlassShape=draw.type==D3DPT_TRIANGLELIST&&draw.vertices==25&&draw.primitives==32;
    const bool mk47SideShape=draw.type==D3DPT_TRIANGLELIST&&draw.vertices==33&&draw.primitives==32;
    const bool scopedMaterial=materialToken&&bf2oe_material::eligible(material);
    if(timeoutRecovery&&!markedCandidate&&!(adsPending&&adsProofRequiresMarker)&&!mcxShapeHint&&!mk47GlassShape){
        // Only a current scoped weapon may reach its role-specific binding
        // after the ordinary timeout. Its material can have any topology.
        bf2oe_fov_probe::Sample sightProbe{};
        if(!scopedMaterial||exitingTail||!fov_query(sightProbe)||!sightProbe.ads||
           (current_mcx_optic(sightProbe)==bf2oe_mcx_optic::Unknown&&
            !weapon_sight_query(bf2oe_lens_effect::ScarMainSightRequest,sightProbe))){
            ++diag.timeoutReturns;++gates["initial_search_timed_out"];return S_FALSE;
        }
    }
    headTiming.stop(); // Excludes alpha selection, readback and native draw.
    MaskDrawRecord record;record.draw=draw;const char* reason=nullptr;
    const bool unscoped=noMaterialScope&&auxiliaryNative&&!materialToken&&!exitingTail&&
        !timeoutRecovery&&material.classification==r6bridge::MaterialClass::Unknown;
    const auto liveProjection=near_view_check(nearViewActive);
    const bool locked=locked_draw_record(auxiliary,record,adsLock,adsDeclaration.p,adsLockNew,material,adsMaterial,liveProjection);
    const bool passed=locked||alpha_candidate(auxiliary,record,reason,material,staticFacts,
        unscoped?&historicalHints:nullptr,&diag,liveProjection);
    // Compare only existing DIP arguments. A matching range can belong to another
    // object and cannot substitute for current buffers, material or camera proof.
    if(mode==LensMode::Normal&&!exitingTail&&!acceptedEver){
        bool tested=false,matched=false,exact=false;
        for(const auto& slot:historicalHints.slots)if(slot.used){
            tested=true;
            const auto& k=slot.key;
            if(k[11]!=draw.vertices||k[13]!=draw.primitives||k[9]!=uint32_t(draw.base)||
               k[10]!=draw.minimum||k[8]!=uint32_t(draw.type))continue;
            matched=true;
            if(k[12]==draw.first){exact=true;break;}
        }
        if(tested)++diag.priorRangeChecks;
        if(matched){
            if(!exact)++diag.priorRangeAlternateFirst;
            if(passed)++diag.priorRangePasses;
            else ++diag.priorRangeRejects[bf2oe_perf::early_gate_index(reason)];
        }
    }
    if(!passed){++diag.earlyGateCounts[bf2oe_perf::early_gate_index(reason)];gate(reason);return S_FALSE;}
    ++diag.alphaCandidatePassed;
    bf2oe_perf::CandidateTrace trace(mode==LensMode::Normal?&performance.frame():nullptr);
    auto& candidate=trace.row;
    candidate.ordinal=candidates;candidate.k1=record.legacyK1;candidate.marked=markedCandidate;
    candidate.vb=record.vertexBuffer;candidate.ib=record.indexBuffer;
    candidate.vs=record.vertexShader;candidate.ps=record.pixelShader;candidate.offset=record.offset;
    candidate.base=draw.base;candidate.minimum=draw.minimum;candidate.vertices=draw.vertices;
    candidate.first=draw.first;candidate.primitives=draw.primitives;
    auto gate=[&](const char* name,HRESULT hr=S_OK){candidate.outcome=name;this->gate(name,hr);};
    // Unknown material uses D3D9 evidence only. A rejected or expired
    // material scope cannot downgrade to this path.
    const bool geometryOnly=!record.legacyK1&&unscoped;
    if(!record.legacyK1&&!geometryOnly&&(!materialToken||!r6bridge::ConsumedCurrent(*materialToken))){
        ++diag.earlyGateCounts[bf2oe_perf::EarlyMaterialToken];gate("material_scope_expired_before_candidate");return S_FALSE;
    }
    if(!record.legacyK1&&!auxiliaryNative){
        ++diag.earlyGateCounts[bf2oe_perf::EarlyNativeDepth];gate("new_route_native_depth_domain_unproven");return S_FALSE;
    }
    const bool ownerRead=exitingTail||fov_query(probe);
    // The native trace read is nonblocking. A busy snapshot forbids this draw
    // but does not contradict a previously established lens identity.
    if(!ownerRead&&(acceptedEver||(adsLock.active&&!adsPending)||cacheValid)){
        ++diag.earlyGateCounts[bf2oe_perf::EarlyFovOwner];gate("current_local_FOV_snapshot_unavailable");return S_FALSE;
    }
    if(!exitingTail&&(!ownerRead||!probe.ads||!probe.player||!probe.actor||!probe.weapon||!probe.zoom||!probe.level)){
        ++diag.earlyGateCounts[bf2oe_perf::EarlyFovOwner];textureMarkers.clear();selectedMarked=false;clear_ads_lock();clear_effect();gate("current_local_FOV_owner_unavailable");return S_FALSE;
    }
    probeRead=true;candidate.weapon=probe.weapon;
    if(effectArmed&&(effectPlayer!=probe.player||effectActor!=probe.actor||effectWeapon!=probe.weapon))clear_effect();
    const unsigned effects=weapon_effects(&probe);
    const bool wantsZoom=(effects&bf2oe_lens_effect::Magnification)!=0;
    const bool wantsThermal=(effects&bf2oe_lens_effect::Thermal)&&!exitingTail&&
        r6bridge::WorldThermalSupported();
    const bool wantsHighlight=(effects&bf2oe_lens_effect::EnemyHighlight)&&!exitingTail&&
        r6bridge::WorldThermalSupported();
    const bool wantsPost=wantsThermal||wantsHighlight;
    if(wantsThermal)diag.thermal.requested=true;
    // The HUD may still be hidden or showing a different branch here.
    // Capture for the current sight; authorize the actually drawn GUI later.
    const unsigned clipSight=!exitingTail&&reticleScopeInstalled?ads_reticle_sight(probe):0;
    const bool clipRequested=clipSight!=0;
    if(!wantsZoom&&!wantsPost&&!clipRequested){candidate.outcome="weapon_effect_disabled";return S_FALSE;}
    const std::array<uint32_t,4> currentOwner{probe.player,probe.actor,probe.weapon,probe.zoom};
    const auto opticState=exitingTail?bf2oe_mcx_optic::Unknown:current_mcx_optic(probe);
    diag.mcxOpticState=unsigned(opticState);
    if(!exitingTail&&opticState==bf2oe_mcx_optic::Unknown&&mcxOpticSelection.owner==currentOwner&&
       mcxOpticSelection.state!=bf2oe_mcx_optic::Unknown){
        gate("mcx_wait_current_optic_state");return S_FALSE;
    }
    auto restartOpticSearch=[&](){
        const auto observed=probe;const auto selection=mcxOpticSelection;
        clear_effect();clear_probe();frameEligible=false;probe=observed;probeRead=true;mcxOpticSelection=selection;
        mcxQueryOwner=currentOwner;mcxQueryState=opticState;mcxQueryFrame=frameSerial;
        started=GetTickCount();searchStarted=true;searchTimedOut=acceptedEver=false;
        newProbeBudget.start_ads(started);
    };
    if(!exitingTail&&mcxOpticSelection.observe(currentOwner,opticState)){
        restartOpticSearch();++diag.mcxSelectionRetirements;
        ++gates["mcx_optic_selection_retired"];
    }
    const int scarSight=!exitingTail&&opticState==bf2oe_mcx_optic::Unknown&&(scopedMaterial||scarPaneOwner==currentOwner)?
        weapon_sight_query(bf2oe_lens_effect::ScarMainSightRequest,probe):0;
    if((opticState!=bf2oe_mcx_optic::Unknown||scarSight)&&scopedMaterial&&!currentTextureMarker.bindingShaderId){
        currentTextureMarker=read_texture_marker(materialToken,false,true);
        markedCandidate=currentTextureMarker.status==bf2oe_texture_marker::Status::Marked;candidate.marked=markedCandidate;
    }
    const auto roleHint=bf2oe_texture_marker::optic_role_hint(currentTextureMarker);
    const auto authoredRole=markedCandidate&&bf2oe_texture_marker::current_binding(currentTextureMarker)?
        roleHint:bf2oe_texture_marker::OpticRole::None;
    const auto mcxRole=opticState==bf2oe_mcx_optic::Unknown?bf2oe_mcx_lens::Unrecognized:
        bf2oe_mcx_lens::role(unsigned(draw.type),draw.vertices,draw.primitives,currentTextureMarker,authoredRole);
    const bool scopedMcx=mcxRole!=bf2oe_mcx_lens::Unrecognized;
    const bool nearPaneSelected=opticState==bf2oe_mcx_optic::Combined&&mcxRole==bf2oe_mcx_lens::Magnifier;
    const bool legacyNearPane=nearPaneSelected&&authoredRole==bf2oe_texture_marker::OpticRole::None;
    const bool mcxMainPaneSelected=opticState==bf2oe_mcx_optic::Base&&authoredRole==bf2oe_texture_marker::OpticRole::Main;
    bool mk47PaneSelected=false;
    if(opticState==bf2oe_mcx_optic::Unknown&&!exitingTail&&(mk47GlassShape||mk47SideShape)){
        // Switching sights can keep the same owner and zoom for this frame.
        const int sight=weapon_sight_query(bf2oe_lens_effect::Mk47MainSightRequest,probe);
        if(sight==2&&mk47PaneOwner==currentOwner){
            restartOpticSearch();++gates["mk47_main_glass_retired_on_side"];
        }
        if(sight||mk47PaneOwner==currentOwner){
            // The rotating discovery budget may already have been spent on
            // earlier draws. This verified weapon/shape checks THIS binding.
            if(!currentTextureMarker.bindingShaderId&&currentTextureMarker.status!=bf2oe_texture_marker::Status::Unmarked)
                currentTextureMarker=read_texture_marker(materialToken);
            markedCandidate=currentTextureMarker.status==bf2oe_texture_marker::Status::Marked;
            candidate.marked=markedCandidate;
            if(mk47SideShape&&sight==1&&currentTextureMarker.status==bf2oe_texture_marker::Status::Unmarked&&
               currentTextureMarker.reason==bf2oe_texture_marker::Reason::None&&mk47_glass_name(currentTextureMarker,"lense2_c")){
                gate("mk47_side_glass_native_in_main_ADS");return S_FALSE;
            }
            if(mk47GlassShape){
                const bool namedGlass=mk47_glass_name(currentTextureMarker,"1p87_bf2oelens");
                const bool boundGlass=namedGlass&&markedCandidate&&currentTextureMarker.nativeTextureId&&
                    currentTextureMarker.nativeTextureId==currentTextureMarker.bindingTextureId&&currentTextureMarker.bindingShaderId;
                mk47PaneSelected=sight==1&&boundGlass&&auxiliaryNative&&bf2oe_material::eligible(material);
                if(!mk47PaneSelected&&(mk47PaneOwner==currentOwner||(sight&&namedGlass&&(sight==2||!boundGlass)))){
                    gate("mk47_main_glass_not_currently_qualified");return S_FALSE;
                }
                if(mk47PaneSelected)mk47PaneOwner=currentOwner;
            }
        }
    }
    // The selected sight owns the region. Material order and tessellation do
    // not identify the SCAR's two panes.
    bool scarPaneSelected=false;
    if(scarSight){
        if(scarPaneOwner==currentOwner&&scarPaneSight!=scarSight){
            restartOpticSearch();++gates["scar_scope_sight_changed"];
        }
        scarPaneOwner=currentOwner;scarPaneSight=scarSight;
        const bool mainGlass=scar_scope_glass(currentTextureMarker)||roleHint==bf2oe_texture_marker::OpticRole::Main;
        if(scarSight==1){
            scarPaneSelected=mainGlass&&auxiliaryNative&&scopedMaterial&&bf2oe_texture_marker::current_binding(currentTextureMarker);
            if(!scarPaneSelected){gate(mainGlass?"scar_scope_binding_unverified":"scar_wait_for_scope_glass");return S_FALSE;}
        }else if(mainGlass){gate("scar_main_glass_native_on_side");return S_FALSE;}
    }else if(!exitingTail&&scarPaneOwner==currentOwner){
        gate("scar_scope_owner_unavailable");return S_FALSE;
    }
    const bool wholeMainGlass=mk47PaneSelected||scarPaneSelected||mcxMainPaneSelected;
    const bool physicalPane=nearPaneSelected||wholeMainGlass;
    diag.mcxLensRole=unsigned(mcxRole);
    if(opticState!=bf2oe_mcx_optic::Unknown){
        diag.mcxDrawVertices=draw.vertices;diag.mcxDrawPrimitives=draw.primitives;
        if(scopedMcx){++diag.mcxRoleMatches;diag.mcxSelectionReason="role_matched_requires_current_proof";}
        else if(bf2oe_mcx_lens::asset(currentTextureMarker)){
            ++diag.mcxUnknownShapes;diag.mcxUnknownVertices=draw.vertices;diag.mcxUnknownPrimitives=draw.primitives;
            diag.mcxSelectionReason="verified_mcx_asset_shape_unknown";
            ++gates["mcx_asset_shape_unknown"];
        }else diag.mcxSelectionReason="verified_mcx_wait_for_bound_glass";
    }
    if(bf2oe_mcx_lens::defer(opticState,mcxRole)){
        ++diag.mcxRoleDeferrals;diag.mcxSelectionReason="role_deferred_native_draw_only";gate("mcx_other_optic_native_draw_only");return S_FALSE;
    }
    timeoutRecovery=searchTimedOut&&!physicalPane;recoveryNow=timeoutRecovery?GetTickCount():0;
    if(timeoutRecovery&&!markedCandidate&&!(adsPending&&adsProofRequiresMarker)){++diag.timeoutReturns;gate("initial_search_timed_out");return S_FALSE;}
    check_proven_owner(currentOwner);
    markerRecovery.current_owner(currentOwner);
    if(timeoutRecovery&&!markerRecovery.available(currentTextureMarker,recoveryNow)&&!(adsPending&&adsProofRequiresMarker)){++diag.timeoutReturns;diag.markerRecoveryReason=markerRecovery.reason(currentTextureMarker,recoveryNow);gate("marked_timeout_recovery_already_used");return S_FALSE;}
    const bool markerOwner=textureMarkers.current_owner(currentOwner);
    if(adsLock.active){for(unsigned i=0;i<4;++i)if(adsLock.key[i]!=currentOwner[i]){clear_ads_lock();break;}}
    bool applyZoom=wantsZoom;
    if(applyZoom&&!record.legacyK1&&mode==LensMode::Normal&&!exitingTail){
        applyZoom=effect_query(9,&probe);diag.normalAdmission=applyZoom?"current_camera_admitted":"current_camera_rejected";
        candidate.camera=diag.normalAdmission;
        if(!applyZoom&&!wantsPost&&!clipRequested){gate("new_Normal_current_camera_admission_rejected");return S_FALSE;}
    }
    const std::array<uint32_t,4> freshOwner{probe.player,probe.actor,probe.weapon,probe.zoom};
    if(legacyPreferred&&freshOwner!=legacyOwner)legacyPreferred=false;
    bf2oe_probe_budget::Key probeKey{};
    if(!record.legacyK1){
        probeKey={uint32_t(record.vertexBuffer),uint32_t(record.indexBuffer),uint32_t(record.vertexShader),
            uint32_t(record.pixelShader),probe.player,probe.actor,probe.weapon,probe.zoom,uint32_t(draw.base),
            draw.minimum,draw.vertices,draw.first,draw.primitives,record.viewport.Width,record.viewport.Height};
    }
    coverage::Ref<IDirect3DSurface9> target,depth;
    HRESULT hr=auxiliary->GetRenderTarget(0,target.out());
    if(SUCCEEDED(hr)&&!target.p)hr=E_UNEXPECTED;
    if(SUCCEEDED(hr)){HRESULT got=auxiliary->GetDepthStencilSurface(depth.out());if(got!=D3DERR_NOTFOUND)hr=got;}
    if(FAILED(hr)){clear_ads_lock();clear_effect();gate("source_domain_query_failed",hr);return hr;}
    if(exitingTail)release_lens_view();
    IDirect3DTexture9* worldScene=nearPaneSelected?mcxWorld.get(frameSerial,freshOwner,target.p,depth.p,record.viewport):nullptr;
    const bool missingNearScene=nearPaneSelected&&!worldScene;
    if(missingNearScene){
        applyZoom=false;
        if(!wantsPost&&!clipRequested){gate("mcx_near_wait_current_world_color");return S_FALSE;}
    }
    // Clip-only and shared post effects need the unscaled aperture.
    const int proofScale=applyZoom&&!wantsPost?configuredRegionScalePercent:0;
    const auto freshMaskKey=mask_key(auxiliary,record,target.p,depth.p,probe);
    if(!freshMaskKey[0]){cacheValid=false;cachedMask.clear();clear_ads_lock();clear_effect();gate("mask_cache_domain_query_failed");return S_FALSE;}
    candidate.colorTarget=freshMaskKey[20];candidate.depthTarget=freshMaskKey[21];
    bool pairedGeometry=false;
    if(geometryOnly){
        if(!record.blend||physicalPane||opticState!=bf2oe_mcx_optic::Unknown||
           clipSight==bf2oe_hud_gui::GenericSide){gate("independent_unsupported_domain");return S_FALSE;}
        // An exact, pinned follow already checked the immutable programs.
        // Never spend another certificate or scan historical keys on that path.
        if(!(locked&&adsLock.active&&adsLock.key==freshMaskKey&&adsLockNew)){
            for(unsigned i=0;i<historicalHints.slots.size();++i){
                const auto& slot=historicalHints.slots[i];
                if(slot.used&&!historicalDraws[i].newRoute&&historicalDraws[i].level==probe.level&&
                   bf2oe_candidate_schedule::paired_lod(slot.key,freshMaskKey)){pairedGeometry=true;break;}
            }
            if(!pairedGeometry&&(!record.sampledTexture0||!bf2oe_candidate_schedule::standalone_draw(freshMaskKey))){
                gate("independent_draw_unproven");return S_FALSE;
            }
        }
        if(pairedGeometry)++diag.pairedLodCandidates;
        else ++diag.independentCandidates;
    }
    if(adsLock.active){for(unsigned i=0;i<4;++i)if(adsLock.key[i]!=freshMaskKey[i]){clear_ads_lock();break;}}
    // HUD tracking is provisional. Never reserve the zoom slot against a
    // different admitted draw, or carry it across levels and sight changes.
    if(adsClipOnly&&(!clipRequested||reticleClip.level!=probe.level||reticleClip.sight!=clipSight||
       (freshMaskKey!=adsLock.key&&(applyZoom||wantsPost))))clear_active_lock();
    // A native post effect can move the same view to another color surface.
    // This receipt identifies the live scene; it grants a new proof only.
    const bool currentScene=!physicalPane&&!exitingTail&&auxiliaryNative&&
        adsLock.active&&!adsPending&&record.legacyK1!=adsLockNew&&
        (!adsLockNew||same_material(material,adsMaterial))&&
        target.p==sceneColor.p&&record.viewport.X==sceneViewport.X&&record.viewport.Y==sceneViewport.Y&&
        record.viewport.Width==sceneViewport.Width&&record.viewport.Height==sceneViewport.Height;
    const bool matchingSceneSwitch=currentScene&&
        bf2oe_ads_lock::color_target_reproof_matches(freshMaskKey,adsLock.key);
    int provenMarkerIndex=provenIdentities.find(freshMaskKey);
    if(provenMarkerIndex>=0&&provenDraws[provenMarkerIndex].level!=probe.level){
        release_lens_view();
        provenMarkerIndex=-1;
    }
    const bool requiresCurrentMarker=(clipRequested&&reticleClip.valid&&reticleClip.key==freshMaskKey&&reticleClip.markerRequired)||
        (adsLock.active&&(adsLock.key==freshMaskKey||matchingSceneSwitch)&&adsProofRequiresMarker)||
        (cacheValid&&cacheKey==freshMaskKey&&cacheProofRequiresMarker)||
        (provenMarkerIndex>=0&&provenDraws[provenMarkerIndex].proofRequiresMarker);
    if(requiresCurrentMarker){
        // Exact reuse permission is separate from bounded discovery priority.
        // Always reread this current scoped Texture1 and actual sampler binding.
        currentTextureMarker=read_texture_marker(materialToken);
        markedCandidate=currentTextureMarker.status==bf2oe_texture_marker::Status::Marked;candidate.marked=markedCandidate;
        ++diag.markerProofRevalidations;
        if(!markedCandidate){
            if(reticleClip.key==freshMaskKey)reticleClip.invalidate();
            if(adsLock.active&&adsLock.key==freshMaskKey)clear_active_lock();
            if(cacheValid&&cacheKey==freshMaskKey){cacheValid=false;cachedMask.clear();}
            if(provenMarkerIndex>=0)clear_proven_identities();
            gate("marked_proof_current_binding_lost");return S_FALSE;
        }
    }
    candidate.marked=markedCandidate;
    if(markedCandidate&&markerOwner){if(textureMarkers.find(currentTextureMarker)>=0)++diag.markerHintReused;textureMarkers.remember(currentTextureMarker,false);}
    if(!physicalPane&&markerOwner&&textureMarkers.defer(markedCandidate,frameSerial)&&!exitingTail){++diag.markerDeferred;gate("texture_marker_one_frame_priority");return S_FALSE;}
    const bool ordinaryLens=mode==LensMode::Normal&&!record.legacyK1&&!physicalPane&&
        !markedCandidate&&!scopedMcx&&!scarSight&&!exitingTail&&!timeoutRecovery&&
        applyZoom&&!wantsPost&&opticState==bf2oe_mcx_optic::Unknown;
    const bool returnToMain=(ordinaryLens||geometryOnly)&&adsLock.active&&!adsLockNew&&!adsPending&&!adsLock.seen&&
        !adsProofRequiresMarker&&!liveFollowBlocked&&clipSight!=bf2oe_hud_gui::GenericSide&&
        (geometryOnly?bf2oe_candidate_schedule::paired_lod(adsLock.key,freshMaskKey):
            zoomReturn.allows(adsLock.key,freshMaskKey,probe.level,probe.nativeCurrent,probe.nativeTarget));
    if(!physicalPane&&!record.legacyK1&&legacyPreferred&&!markedCandidate&&!returnToMain){candidate.outcome="new_route_legacy_preferred";++gates[candidate.outcome];return S_FALSE;}
    const bool recoveryPendingExact=timeoutRecovery&&adsPending&&adsLock.active&&adsLock.key==freshMaskKey&&adsProofRequiresMarker&&markedCandidate;
    if(timeoutRecovery&&!recoveryPendingExact&&!markerRecovery.available(currentTextureMarker,recoveryNow)){++diag.timeoutReturns;diag.markerRecoveryReason=markerRecovery.reason(currentTextureMarker,recoveryNow);gate("marked_timeout_recovery_already_used");return S_FALSE;}
    auto readXm4Sort=[&](bool retry=false){
        bf2oe_xm4_sort::History out;
        if((!wantsPost&&!retry)||physicalPane||exitingTail||!materialToken||
           draw.type!=D3DPT_TRIANGLELIST||draw.vertices!=bf2oe_xm4_sort::Vertices||
           draw.primitives!=bf2oe_xm4_sort::Primitives||record.ib.Format!=D3DFMT_INDEX16||
           material.alpha!=1||material.techniqueLength!=11||std::memcmp(material.technique,"AlphaEnvMap",11))return out;
        const auto binding=read_texture_marker(materialToken,false,true);
        if(!xm4_scope_glass(binding)||!bf2oe_texture_marker::current_binding(binding)||
           !effect_query(bf2oe_lens_effect::Xm4SortScopeRequest,&probe))return out;
        out.scope=r6bridge::ReadXm4SortScope(*materialToken,record.indexBuffer,draw.first,record.ib.Size/2);
        if(out.scope.geometry){out.texture=binding.bindingTextureId;out.key=freshMaskKey;}
        return out;
    };
    bf2oe_region::Bounds xm4AlternateFootprint{};
    bool xm4Alternate=false;
    if(adsLock.active&&!adsPending&&record.legacyK1!=adsLockNew&&
       (!adsLockNew||same_material(material,adsMaterial))&&xm4SortHistory.key==adsLock.key&&
       bf2oe_ads_lock::only_first_index_differs(freshMaskKey,adsLock.key)){
        const auto current=readXm4Sort();
        xm4Alternate=xm4SortHistory.matches(freshMaskKey,current.scope,current.texture);
        if(xm4Alternate)xm4AlternateFootprint=xm4SortHistory.footprint;
    }
    // Both ranges must already be independently proven. Only carry the
    // last interval's search bounds; recheck shape on the current pixels.
    bool adjacentSort=false;
    if(ordinaryLens&&provenMarkerIndex>=0&&adsLock.active&&adsLockNew&&!adsPending&&
       !adsProofRequiresMarker&&seedRuns.committedKey==adsLock.key&&
       bf2oe_ads_lock::legacy_sort_candidate(adsLock.key,freshMaskKey)&&same_material(adsMaterial,material)){
        const auto& prior=seedRuns.sortHints[seedRuns.committedSlot];
        const int active=provenIdentities.find(adsLock.key);
        adjacentSort=prior.key==adsLock.key&&prior.frame+1==frameSerial&&active>=0&&
            provenDraws[active].level==probe.level&&provenDraws[provenMarkerIndex].level==probe.level;
    }
    // A previously known sort range must not retire the current search hint.
    if(!returnToMain&&!exitingTail&&!xm4Alternate&&(!adsLock.active||adsLock.key!=freshMaskKey)){
        if(restore_proven_identity(freshMaskKey,!record.legacyK1,material,clipSight)){++gates["proven_identity_current_draw_restored"];++diag.provenIdentityRestores;}
        else adjacentSort=false;
    }
    const bool historicalMatch=!exitingTail&&historical_hint_matches(freshMaskKey,!record.legacyK1,material);
    if(historicalMatch)++diag.historicalHintMatches;
    // Reserve only this first ADS frame for a previously successful current key.
    // No extra credits, cooldown bypass, lock restore or old pixels are granted.
    bool haveHistorical=false;
    for(unsigned i=0;i<4;++i)if(historicalHints.slots[i].used&&historicalDraws[i].level==probe.level&&historicalDraws[i].newRoute&&(!historicalDraws[i].proofRequiresMarker||markedCandidate)&&same_material(historicalDraws[i].material,material)){
        bool sameFamily=true;for(unsigned j=0;j<37;++j)if(j!=9&&j!=12&&historicalHints.slots[i].key[j]!=freshMaskKey[j])sameFamily=false;
        if(sameFamily)haveHistorical=true;
    }
    if(!physicalPane&&!markedCandidate&&!record.legacyK1&&historicalOpportunity&&frameSerial==historicalFirstFrame&&haveHistorical&&
       !historicalMatch&&!exitingTail&&(newProbeBudget.frame%4u)!=3u){
        ++diag.historicalHintDeferrals;candidate.outcome="historical_hint_first_frame_reserve";++gates[candidate.outcome];return S_FALSE;
    }
    if(historicalMatch||frameSerial!=historicalFirstFrame)historicalOpportunity=false;
    bool follow=(record.legacyK1!=adsLockNew)&&(!adsLockNew||same_material(material,adsMaterial))&&adsLock.match(freshMaskKey);
    // All eight native alpha-sort index ranges contain the same two panes.
    // The verified eye face always uses its private canonical index fan and
    // current VB. Keep the lock cadence when only the native first index moved.
    if(!follow&&physicalPane&&adsLock.active&&!adsPending&&record.legacyK1!=adsLockNew&&
       (!adsLockNew||same_material(material,adsMaterial))&&
       bf2oe_ads_lock::only_first_index_differs(freshMaskKey,adsLock.key)){
        follow=true;adsLock.seen=true;adsLock.missing=0;
        ++gates[scarPaneSelected?"scar_main_glass_alpha_sort_continuity":mk47PaneSelected?"mk47_main_glass_alpha_sort_continuity":"mcx_eye_face_alpha_sort_continuity"];
    }
    bool seedFollow=follow&&adsLockNew&&!physicalPane;
    if(seedFollow&&adsPending&&mode==LensMode::Normal){
        if(applyZoom&&!wantsPost&&effect_mode()==1&&!(clipRequested&&adsPendingRows)){
            if(!effect_query(1,&probe)){clear_ads_lock();clear_effect();gate("pending_region_FOV_arm_rejected");return S_FALSE;}
            effectArmed=true;effectPlayer=probe.player;effectActor=probe.actor;effectWeapon=probe.weapon;
            float readyRatio=1.f;
            if(!effect_query(2,&probe)||!effect_ratio(probe,readyRatio)){
                diag.finalFov="pending_actual_camera";gate("pending_region_wait_actual_camera_no_readback");return S_FALSE;
            }
        }
        if(!adsPendingRows){
            // Recognition-only pending identities never authorize whole-mask GPU follow.
            clear_active_lock();follow=false;seedFollow=false;
            newProbeBudget.accepted(probeKey); // Retire only this negative reason; current frame/global budgets still apply.
            ++gates["pending_region_ticket_ready_full_current_reproof"];
        }
    }
    if(!adsLock.active&&!adsObjects.empty())clear_active_lock();
    const bool rangeReplacement=(record.legacyK1!=adsLockNew)&&adsLock.active&&!follow&&
        (!adsLockNew||same_material(material,adsMaterial))&&
        bf2oe_ads_lock::only_draw_range_differs(freshMaskKey,adsLock.key);
    const bool colorTargetReplacement=!follow&&adsLock.active&&matchingSceneSwitch;
    const bool markerReplacement=markedCandidate&&!follow&&
        ((adsLock.active&&(!selectedMarked||selectedMarkedKey!=adsLock.key))||
         (!adsLock.active&&cacheValid&&cacheOwner==freshOwner&&freshMaskKey!=cacheKey&&(!selectedMarked||selectedMarkedKey!=cacheKey)));
    const auto layerNow=ordinaryLens&&!follow?GetTickCount():0u;
    const bool layerRetry=ordinaryLens&&!follow&&adsLock.active&&adsLockNew&&!adsPending&&!adsProofRequiresMarker&&
        !liveFollowBlocked&&newProbeBudget.layerWindow(layerNow,historicalMatch)&&newProbeBudget.layers.due(freshMaskKey,adsLock.key,layerNow)&&
        same_material(material,adsMaterial);
    // Never import the other sight's footprint, camera permission or mask.
    const bool sceneLodReplacement=currentScene&&!follow&&!adsClipOnly&&!timeoutRecovery&&!scopedMcx&&!scarSight&&!markedCandidate&&
        !adsProofRequiresMarker&&opticState==bf2oe_mcx_optic::Unknown&&
        adsLock.may_reprove_lod(freshMaskKey,probe.level,probe.nativeTarget);
    const bool replacementCandidate=returnToMain||rangeReplacement||markerReplacement||colorTargetReplacement||layerRetry||sceneLodReplacement;
    if(!physicalPane&&adsLock.active&&!adsClipOnly&&!follow&&!replacementCandidate){candidate.outcome="waiting_for_locked_candidate";++performance.frame().count[bf2oe_perf::SelectedCandidateDeferred];return S_FALSE;}
    bool sameDomain=true;
    for(unsigned i=14;i<=26;++i)if(freshMaskKey[i]!=cacheKey[i])sameDomain=false;
    for(unsigned i=30;i<=34;++i)if(freshMaskKey[i]!=cacheKey[i])sameDomain=false;
    if(cacheValid&&(!sameDomain||cacheOwner!=freshOwner)){cacheValid=false;cachedMask.clear();}
    // Once a draw has supplied a current valid region, wait for that draw this
    // frame before probing unrelated candidates. A missing selected draw clears
    // the preference at finish_frame, so discovery resumes on the next frame.
    // Both K1 and scoped materials can change transparent sort ranges.
    // Admit its current full validation without a deliberately empty frame.
    // Keep the old cache until successful validation; key inequality prevents reuse.
    const bool newIndexVariant=cacheValid&&(record.legacyK1?
        bf2oe_ads_lock::legacy_sort_candidate(freshMaskKey,cacheKey):
        bf2oe_ads_lock::only_first_index_differs(freshMaskKey,cacheKey));
    if(newIndexVariant&&!follow)++gates["new_index_variant_current_validation"];
    if(!physicalPane&&!follow&&cacheValid&&sameDomain&&cacheOwner==freshOwner&&freshMaskKey!=cacheKey&&!newIndexVariant&&!replacementCandidate){
        candidate.outcome="other_candidate_deferred_for_selected_draw";++gates[candidate.outcome];
        ++performance.frame().count[bf2oe_perf::SelectedCandidateDeferred];return S_FALSE;
    }
    const int historyK1=record.legacyK1&&historicalMatch?historicalHints.find(freshMaskKey):
        record.legacyK1&&colorTargetReplacement?historicalHints.find(adsLock.key):-1;
    const bool mainK1=record.legacyK1&&mode==LensMode::Normal&&wantsZoom&&!exitingTail&&
        !timeoutRecovery&&!physicalPane&&!scopedMcx&&!scarSight&&!markedCandidate&&
        opticState==bf2oe_mcx_optic::Unknown&&clipSight==bf2oe_hud_gui::NativeAim;
    const auto k1Footprint=xm4Alternate?xm4AlternateFootprint:historyK1>=0?historicalK1Footprint[historyK1]:bf2oe_region::Bounds{};
    const auto k1Search=record.legacyK1?bf2oe_region::tracking_window(k1Footprint,
        {record.viewport.X,record.viewport.Y,record.viewport.X+record.viewport.Width,
         record.viewport.Y+record.viewport.Height}):bf2oe_region::Bounds{};
    const auto* searchWindow=!sceneLodReplacement&&k1Search.x0<k1Search.x1?&k1Search:nullptr;
    // A delayed zoom LOD can expose glass before the native FOV changes.
    // Prior mesh data narrows the search; only the current proof supplies pixels.
    bool waitingMesh=false,coldGlass=false;
    const WaitingGlassHint* waitingHint=nullptr;
    if(record.legacyK1&&mode==LensMode::Normal&&applyZoom&&!wantsPost&&!exitingTail&&
       !markedCandidate&&!physicalPane&&!scopedMcx&&!scarSight&&!timeoutRecovery&&!searchWindow&&
       opticState==bf2oe_mcx_optic::Unknown&&!adsLock.active&&!cacheValid&&!replacementCandidate&&
       probe.nativeCurrent==probe.nativeDefault&&probe.nativeTarget==probe.nativeDefault&&
       DWORD(GetTickCount()-started)<1000u){
        bool sharedMesh=false;
        for(unsigned i=0;i<4;++i){
            const auto& slot=historicalHints.slots[i];
            if(slot.used&&historicalDraws[i].level==probe.level&&historicalDraws[i].newRoute&&!historicalDraws[i].proofRequiresMarker&&
               bf2oe_candidate_schedule::same_zoom_domain(freshMaskKey,slot.key)){
                sharedMesh=true;
                if(bf2oe_candidate_schedule::glass_topology(freshMaskKey,slot.key)){waitingMesh=true;break;}
            }
        }
        coldGlass=!sharedMesh&&materialToken&&auxiliaryNative&&draw.type==D3DPT_TRIANGLELIST&&
            !historicalMatch&&freshMaskKey[20]&&freshMaskKey[21];
        if(waitingMesh){
            for(const auto& hint:waitingHints)
                if(hint.key==freshMaskKey&&hint.size.level==probe.level){waitingHint=&hint;break;}
        }else if(sharedMesh&&!clipRequested&&effect_query(bf2oe_lens_effect::WaitingGlassRequest,&probe)){
            gate("waiting_glass_unrelated_mesh_detail");return S_FALSE;
        }
    }
    const bool recoverGlass=waitingHint&&waitingDrawFrame&&frameSerial-waitingDrawFrame<=3;
    // During a target change the new pane may still be moving into view.
    // Retain the per-frame proof limit and bound early retries to two frames.
    const bool switchingView=sceneLodReplacement&&adsLock.missing<=2;
    if(!physicalPane&&record.legacyK1&&legacyFailures.cooling(freshMaskKey,frameSerial,(searchWindow||recoverGlass||switchingView)?1u:3u)){
        candidate.outcome="legacy_failed_candidate_short_backoff";++gates[candidate.outcome];
        ++performance.frame().count[bf2oe_perf::RetrySkipped];return S_FALSE;
    }
    const auto beginReplacement=[&](){
        replacementValidationUsed=true;
        ++gates[returnToMain?"zoom_return_current_validation":layerRetry?"earlier_layer_current_validation":
            sceneLodReplacement?"lens_scene_lod_validation":
            colorTargetReplacement?"lens_color_target_current_validation":"legacy_range_replacement_current_validation"];
    };
    if(replacementCandidate&&!physicalPane){
        // The new-route budget also records later main layers for fair
        // scheduling next frame, even when its one probe was already spent.
        if(replacementValidationUsed&&!(returnToMain&&newProbeBudget.frameUsed)){
            candidate.outcome="legacy_replacement_frame_budget";++gates[candidate.outcome];return S_FALSE;
        }
        if(record.legacyK1)beginReplacement();
    }
    const bool lease=cacheValid&&bool(cachedMask)&&frameSerial>=cacheFrame&&
        frameSerial-cacheFrame<configuredMaskRefreshFrames;
    const bool reuseMask=!clipRequested&&!scopedMcx&&!wholeMainGlass&&!follow&&!replacementCandidate&&lease&&freshMaskKey==cacheKey;
    const bool proofRequiresMarker=mk47PaneSelected||
        (physicalPane&&authoredRole!=bf2oe_texture_marker::OpticRole::None)||
        (!record.legacyK1&&(follow?adsProofRequiresMarker:reuseMask?cacheProofRequiresMarker:
            markedCandidate||(colorTargetReplacement&&adsProofRequiresMarker)));
    const auto boundaryPolicy=proofRequiresMarker?bf2oe_region::BoundaryPolicy::MarkedVisibleComponent:bf2oe_region::BoundaryPolicy::AutomaticClosedRim;
    diag.proofRequiresMarker=proofRequiresMarker;
    bf2oe_texture_marker::Recovery::Attempt recoveryAttempt;
    bf2oe_ps_id::Prepared retainedProgram;
    bool gapDraw=false;
    bool originalClipDepth=seedFollow?adsOriginalClipDepth:true;
    if(physicalPane){
        originalClipDepth=staticFacts.current_uses_clip_depth(auxiliary);
        if(!originalClipDepth){
            const auto prepared=bf2oe_ps_id::prepare(auxiliary,retainedObservation,retainedProgram);
            if(!prepared.eligible){gate(prepared.stage,prepared.hr);return S_FALSE;}
        }
    }else if(!reuseMask&&!record.legacyK1){
        if(!seedFollow){
        const bool strictRangeVariant=rangeReplacement||(cacheValid&&sameDomain&&cacheOwner==freshOwner&&newIndexVariant);
        const bool currentRecognized=!exitingTail&&!timeoutRecovery&&((markedCandidate&&markerOwner)||historicalMatch);
        if(returnToMain&&!geometryOnly&&!zoomReturn.offered){
            // A previous main view can leave a stale cooldown in the same
            // ADS episode. Preserve the one-proof limit across the switch.
            newProbeBudget.restart_view(GetTickCount());
            zoomReturn.offered=true;
        }
        // Non-row-convex masks need a fresh selection for the HUD, not
        // the zoom cache. Recheck the exact previous draw without cooldown.
        const bool hudRecheck=clipRequested&&reticleClip.valid&&reticleClip.cpuAlpha&&
            reticleClip.frame+1==frameSerial&&reticleClip.key==freshMaskKey&&
            reticleClip.sight==clipSight&&reticleClip.level==probe.level;
        const auto decision=newProbeBudget.begin(probeKey,GetTickCount(),strictRangeVariant,currentRecognized,xm4Alternate,colorTargetReplacement,
            ordinaryLens,layerRetry,hudRecheck,sceneLodReplacement,switchingView);
        const auto& budgetDiag=newProbeBudget.last;
        if(ordinaryLens&&!acceptedEver&&!historicalMatch)newProbeBudget.cold.observe(freshMaskKey,probe.level);
        diag.probeDecision=bf2oe_probe_budget::decision_name(budgetDiag.decision);
        candidate.probe=returnToMain&&decision==bf2oe_probe_budget::Decision::Probe?"zoom_return_probe":
            budgetDiag.poseRetry?"pose_retry":diag.probeDecision;
        diag.probeFailure=bf2oe_probe_budget::failure_name(budgetDiag.failure);
        diag.probeAgeMs=budgetDiag.ageMs;diag.probeEntryRemaining=budgetDiag.entryRemaining;
        diag.probeSeedRemaining=budgetDiag.seedRemaining;diag.probeVariantRemaining=budgetDiag.variantRemaining;
        diag.probeKeyHash=budgetDiag.keyHash;diag.probeBase=probeKey[8];diag.probeFirst=probeKey[11];
        diag.poseSeedRecoveryQualified=currentRecognized;
        diag.poseSeedRecoveryRemaining=budgetDiag.recoveryRemaining;
        if(budgetDiag.seedRecovery){++diag.poseSeedRecoveryAttempts;++gates["pose_seed_empty_bounded_recovery"];}
        // The cooldown may overlap the first frame that actually covers
        // center. Render a conditional proof for one isolated known draw;
        // a different candidate, owner, target or sorted range stays on CPU.
        const bool coldRetry=ordinaryLens&&!acceptedEver&&!historicalMatch&&
            newProbeBudget.cold.ready()&&(geometryOnly||(materialToken&&r6bridge::ConsumedCurrent(*materialToken)));
        if(decision!=bf2oe_probe_budget::Decision::Probe&&(historicalMatch||coldRetry)&&
           (ordinaryLens||(mode==LensMode::Force&&applyZoom&&!wantsPost&&!exitingTail&&!markedCandidate&&
              !scopedMcx&&!scarSight&&opticState==bf2oe_mcx_optic::Unknown))&&
           !adsLock.active&&!cacheValid&&!replacementCandidate&&!timeoutRecovery&&!initialGpuBlocked&&!liveFollowBlocked&&
           diag.alphaCandidatePassed==1&&(!clipRequested||clipSight==bf2oe_hud_gui::NativeAim)&&
           newProbeBudget.gpuGap(decision,GetTickCount(),historicalMatch)&&
           (mode==LensMode::Force||(effect_mode()==1&&effect_query(2,&probe)))){
            // Count separately confirmed sort ranges of this exact draw
            // as one family. A different lens, material or level still vetoes.
            bool isolated=!newProbeBudget.cold.competing;
            for(unsigned i=0;i<historicalHints.slots.size();++i){
                const auto& prior=historicalHints.slots[i];
                if(!prior.used||prior.key==freshMaskKey)continue;
                const auto& item=historicalDraws[i];
                if(!historicalMatch||!item.newRoute||item.proofRequiresMarker||item.level!=probe.level||
                   !same_material(item.material,material)||!bf2oe_ads_lock::legacy_sort_candidate(prior.key,freshMaskKey)){
                    isolated=false;break;
                }
            }
            if(isolated){
                // First candidate only. Leave the scheduled proof slot free
                // for a different draw that first appears later this frame.
                gapDraw=true;
                candidate.probe=coldRetry?"cold_seed_gpu":"seed_cooldown_gpu";
                diag.probeDecision=candidate.probe;
            }
        }
        if(decision!=bf2oe_probe_budget::Decision::Probe&&!gapDraw){
            ++performance.frame().count[bf2oe_perf::RetrySkipped];
            if(decision==bf2oe_probe_budget::Decision::FrameBudget)++diag.frameProbeBudget;else ++diag.retryCooldown;
            candidate.outcome=candidate.probe;++gates[candidate.outcome];
            return S_FALSE;
        }
        // A draw still in cooldown did not perform a proof. Leave the
        // replacement opportunity available until a probe actually begins.
        if(replacementCandidate)beginReplacement();
        originalClipDepth=geometryOnly&&!locked?record.independentDepth:staticFacts.current_uses_clip_depth(auxiliary);
        }
        if(!originalClipDepth){
            const auto preparedPS=bf2oe_ps_id::prepare(auxiliary,retainedObservation,retainedProgram);
            if(!preparedPS.eligible){gate(preparedPS.stage,preparedPS.hr);if(seedFollow){clear_ads_lock();liveFollowBlocked=true;cacheValid=false;cachedMask.clear();}return S_FALSE;}
            ++gates["new_route_original_PS_depth_retained"];
        }
        if(!seedFollow){
        // Spend the recovery credit only when this current proof will actually
        // run, after normal scheduling and supported original-PS preparation.
        if(timeoutRecovery&&!recoveryPendingExact){
            if(!markerRecovery.consume(currentTextureMarker,recoveryNow,&recoveryAttempt)){gate("marked_timeout_recovery_already_used");return S_FALSE;}
            ++diag.markerTimeoutRecoveries;
            if(recoveryAttempt.ordinal==2){++diag.markerSeedRetries;diag.markerRecoveryReason="initial_seed_empty_retry_attempt";}
            else diag.markerRecoveryReason="initial_timeout_attempt";
        }
        ++gates["new_route_gpu_probe"];
        ++performance.frame().count[bf2oe_perf::NewProbe];}
    }
    if(timeoutRecovery&&record.legacyK1&&!follow&&!reuseMask){
        if(!markerRecovery.consume_initial(currentTextureMarker,recoveryNow)){gate("marked_timeout_recovery_already_used");return S_FALSE;}
        ++diag.markerTimeoutRecoveries;
    }
    coverage::Image image,rawGeometry;
    bool xm4SortReproved=false;
    bool currentRowsCertified=false;gpu_initial_proof::Result initialResult;
    gpu_summary::Result fast;
    bool waitingGlass=false,gpuRetry=false;
    bf2oe_region::Result region;bool liveCaptured=false,seedProofEligible=false;live_mask_bounds::Result liveBox;gpu_seed_runs::Result seedResult;
    if(follow)candidate.probe="follow";
    else if(reuseMask)candidate.probe="cached";
    else if(record.legacyK1)candidate.probe="legacy_probe";
    // Only the exact prior successful K1 draw may supply a secondary seed.
    bool trackLegacy=record.legacyK1&&!exitingTail&&(((xm4Alternate||colorTargetReplacement)&&searchWindow)||
        (cacheValid&&freshMaskKey==cacheKey&&cachedOriginalExtent.x0<cachedOriginalExtent.x1&&cachedOriginalExtent.y0<cachedOriginalExtent.y1));
    const auto previousLegacy=xm4Alternate||colorTargetReplacement?k1Footprint:cachedOriginalExtent;
    const bf2oe_region::AimPoint previousSeed{
        int((previousLegacy.x0+previousLegacy.x1)/2),
        int((previousLegacy.y0+previousLegacy.y1)/2)};
    bool liveAperture=follow||physicalPane;
    // Rebuild the aperture from this draw on both the proof frame and
    // subsequent frames. Never transfer screen coordinates across sort keys.
    auto buildLegacyAperture=[&](bool rows,bool following){
        bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveBoundsReduction);
        if(rows){
            seedResult=gpu_seed_runs::evaluate(auxiliary,seedRuns,liveCapture.texture.p,image.width,image.height,
                record.viewport.X+record.viewport.Width/2,record.viewport.Y+record.viewport.Height/2,
                following,following&&seedRuns.restore_sort(freshMaskKey,frameSerial),maximumExtentPercent,false,false,true);
        }else liveBox=live_mask_bounds::evaluate(auxiliary,liveBounds,liveCapture.texture.p,image.width,image.height);
        const bool restored=rows?seedResult.restored:liveBox.restored;
        if(!restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();}
        if(!restored||!(rows?seedResult.eligible:liveBox.eligible)){
            gate(rows?seedResult.stage:liveBox.stage,rows?seedResult.hr:liveBox.hr);return false;
        }
        if(rows){
            seedFollow=true;++diag.seedRowBuilds;
            if(following){++diag.seedFollowSubmissions;candidate.probe="legacy_row_follow";}
        }else ++diag.liveBoundsBuilds;
        return true;
    };
    IDirect3DTexture9* panePixels=nullptr;
    if(physicalPane){
        // Marked roles are independent glass materials. Only the shipped
        // two-pane MCX draw uses a private index fan for its eye-side pane.
        replacing=true;
        const auto captured=[&](){
            bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::VisibleRaster);
            auto observePane=[&](const coverage::DrawArgs& paneDraw){
                return visible_coverage::capture(auxiliary,observation,paneDraw,
                    {auxiliaryNative,originalClipDepth,retainedProgram?&retainedProgram:nullptr},true);
            };
            return legacyNearPane?mcxNearPane.observe(auxiliary,draw,observePane):observePane(draw);
        }();
        replacing=false;
        if(!captured.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(captured.stage,captured.hr);return captured.hr;}
        if(!captured.captured||FAILED(captured.hr)){gate(captured.stage,captured.hr);return S_FALSE;}
        panePixels=mcxNearPane.sampling_texture(auxiliary,observation);
        if(!panePixels){gate(scarPaneSelected?"scar_glass_sampling_unavailable":mk47PaneSelected?"mk47_glass_sampling_unavailable":"mcx_near_pane_sampling_unavailable");return S_FALSE;}
        image.width=observation.width;image.height=observation.height;
        liveBox=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveBoundsReduction);
            return live_mask_bounds::evaluate(auxiliary,liveBounds,panePixels,image.width,image.height);}();
        if(!liveBox.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(liveBox.stage,liveBox.hr);return liveBox.hr;}
        if(!liveBox.eligible){gate(liveBox.stage,liveBox.hr);return S_FALSE;}
        liveCaptured=true;candidate.probe=scarPaneSelected?"scar_main_glass_current":mk47PaneSelected?"mk47_main_glass_current":"mcx_eye_face_current";
    }else if(seedFollow){
        ++diag.seedFollowSubmissions;
        replacing=true;
        const auto captured=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::VisibleRaster);
            return visible_coverage::capture(auxiliary,observation,draw,{true,originalClipDepth,retainedProgram?&retainedProgram:nullptr},true);}();
        replacing=false;
        if(!captured.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(captured.stage,captured.hr);return captured.hr;}
        if(FAILED(captured.hr)||!captured.captured||!observation.texture.p){
            gate(captured.stage,captured.hr);
            // A draw can temporarily lack a usable native depth state. A
            // rejected observation produces no pixels, but does not erase a
            // previously confirmed identity unless the device operation failed.
            if(FAILED(captured.hr)||adsPending||provenIdentities.find(freshMaskKey)<0){
                clear_ads_lock();liveFollowBlocked=true;
            }
            cacheValid=false;cachedMask.clear();return S_FALSE;
        }
        ++diag.seedVisibleCaptures;image.width=observation.width;image.height=observation.height;
        seedResult=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveBoundsReduction);
            return gpu_seed_runs::evaluate(auxiliary,seedRuns,observation.texture.p,image.width,image.height,
                record.viewport.X+record.viewport.Width/2,record.viewport.Y+record.viewport.Height/2,
                !adsPending,!adsPending&&(adjacentSort||seedRuns.committedKey==freshMaskKey||
                    (ordinaryLens&&seedRuns.restore_sort(freshMaskKey,frameSerial))),maximumExtentPercent,
                wantsPost&&provenIdentities.find(freshMaskKey)>=0,adjacentSort,ordinaryLens);}();
        if(adjacentSort)candidate.probe="current_sort_anchor";
        if(!seedResult.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(seedResult.stage,seedResult.hr);return seedResult.hr;}
        if(!seedResult.eligible){gate(seedResult.stage,seedResult.hr);clear_ads_lock();liveFollowBlocked=true;cacheValid=false;cachedMask.clear();return S_FALSE;}
        // Recognition and a fresh camera ticket can arrive on different draws.
        // Re-associate only an already accepted identity with its GPU reference.
        if(!adsPending&&provenIdentities.find(freshMaskKey)>=0)seedRuns.commit(freshMaskKey);
        ++diag.seedRowBuilds;liveCaptured=true;
    }else if(follow){
        ++performance.frame().diagnostic.liveMaskDraws;
        replacing=true;const auto captured=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveMaskRaster);return live_mask_capture::capture(auxiliary,liveCapture,draw,auxiliaryNative,target.p,depth.p);}();replacing=false;
        if(!captured.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(captured.stage,captured.hr);return captured.hr;}
        if(FAILED(captured.hr)||!captured.captured){
            gate(captured.stage,captured.hr);
            // A draw can temporarily lack a usable native depth state. A
            // rejected observation produces no pixels, but does not erase a
            // previously confirmed identity unless the device operation failed.
            if(FAILED(captured.hr)||adsPending||provenIdentities.find(freshMaskKey)<0){
                clear_ads_lock();liveFollowBlocked=true;
            }
            cacheValid=false;cachedMask.clear();return S_FALSE;
        }
        liveCaptured=true;image.width=liveCapture.width;image.height=liveCapture.height;
        if(!buildLegacyAperture(provenMarkerIndex>=0&&provenDraws[provenMarkerIndex].legacyRows,true)){
            if(mode!=LensMode::Off){clear_ads_lock();liveFollowBlocked=true;cacheValid=false;cachedMask.clear();}
            return S_FALSE;
        }
    }else if(reuseMask){image.width=cachedMask.width;image.height=cachedMask.height;++gates["mask_cache_reused"];++performance.frame().count[bf2oe_perf::CacheReuse];}
    else if(record.legacyK1){
        // Before capturing geometry, reject only non-glass details that
        // cannot supply zoom or a HUD aperture during a verified HIP wait.
        bool directGlass=false;
        if((waitingMesh||coldGlass)&&!trackLegacy&&materialToken&&auxiliaryNative&&
           (!clipRequested||clipSight==bf2oe_hud_gui::NativeAim)&&r6bridge::ConsumedCurrent(*materialToken)){
            const auto glass=read_texture_marker(materialToken,false,true);
            const bool bound=bf2oe_texture_marker::current_binding(glass)&&glass.bindingShaderId==record.pixelShader;
            if(bound&&bf2oe_texture_marker::scope_glass(glass))
                directGlass=effect_query(coldGlass?bf2oe_lens_effect::FirstGlassRequest:bf2oe_lens_effect::WaitingGlassRequest,&probe);
            else if(coldGlass&&!clipRequested&&glass.status==bf2oe_texture_marker::Status::Unmarked&&
                    !bf2oe_texture_marker::scope_glass(glass)&&effect_query(bf2oe_lens_effect::FirstGlassRequest,&probe)){
                gate("first_glass_unrelated_mesh_detail");return S_FALSE;
            }
        }
        ++gates["legacy_gpu_probe"];
        ++performance.frame().count[bf2oe_perf::LegacyProbe];
        // Keep the existing K1 path intact. New material rules and observation
        // requirements cannot reject a candidate which this path accepted.
        mask.begin_frame();replacing=true;
        const auto captured=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LegacyRaster);
            if(auxiliaryNative){const auto live=live_mask_capture::capture(auxiliary,liveCapture,draw,true,target.p,depth.p);
                if(!live.restored||live.captured||colorTargetReplacement||sceneLodReplacement){liveCaptured=live.captured;return live;}}
            return coverage::capture(auxiliary,mask,draw,1);}();replacing=false;
        if(!captured.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("coverage_restore_failed",captured.hr);return captured.hr;}
        if(FAILED(captured.hr)||!captured.captured){clear_effect();gate(captured.stage,FAILED(captured.hr)?captured.hr:E_FAIL);return FAILED(captured.hr)?captured.hr:E_FAIL;}
        if(xm4Alternate&&!liveCaptured){xm4Alternate=false;searchWindow=nullptr;trackLegacy=false;}
        ++performance.frame().count[bf2oe_perf::SummaryAttempts];
        const gpu_summary::ApertureSize* prior=mainK1&&historicalMatch&&historyK1>=0&&liveCaptured&&
            !replacementCandidate&&!adsLock.active&&!cacheValid&&!trackLegacy&&!searchWindow&&
            centeredK1[historyK1].level==probe.level&&same_material(historicalDraws[historyK1].material,material)
            ?&centeredK1[historyK1]:nullptr;
        // An off-axis draw must not claim a sight with competing historical
        // apertures. A different transparent sort range is not a new sight.
        if(prior)for(const auto& slot:historicalHints.slots){
            if(slot.used&&slot.key!=freshMaskKey&&
               !bf2oe_ads_lock::only_first_index_differs(slot.key,freshMaskKey)){
                prior=nullptr;break;
            }
        }
        if(!prior&&liveCaptured&&!trackLegacy&&waitingHint)prior=&waitingHint->size;
        // One same-key retry can draw conditionally on an already applied
        // camera ticket. A changed index or a competing candidate needs the
        // normal synchronous result. No history, lock or FOV learning here.
        if(!directGlass&&!waitingMesh&&!coldGlass&&liveCaptured&&!prior&&!trackLegacy&&!searchWindow&&
           legacyFailures.provisional(freshMaskKey,frameSerial)&&mode==LensMode::Normal&&applyZoom&&
           !acceptedEver&&!adsLock.active&&!cacheValid&&!replacementCandidate&&!markedCandidate&&
           !exitingTail&&!timeoutRecovery&&!physicalPane&&!scopedMcx&&!scarSight&&!wantsHighlight&&
           opticState==bf2oe_mcx_optic::Unknown&&(!clipRequested||clipSight==bf2oe_hud_gui::NativeAim)&&
           diag.alphaCandidatePassed==1&&materialToken&&r6bridge::ConsumedCurrent(*materialToken)&&
           probe.nativeCurrent==probe.nativeTarget&&effect_mode()==1&&effect_query(2,&probe)){
            gpuRetry=readXm4Sort(true).scope.geometry!=0;
            if(!gpuRetry&&!wantsThermal){
                const auto binding=read_texture_marker(materialToken,false,true);
                gpuRetry=bf2oe_texture_marker::scope_glass(binding)&&bf2oe_texture_marker::current_binding(binding)&&
                    binding.bindingShaderId==record.pixelShader;
            }
        }
        const bool direct=(directGlass||gpuRetry)&&liveCaptured&&!prior;
        const bool trySplit=liveCaptured&&!direct&&!prior&&!trackLegacy&&!liveFollowBlocked&&
            mode==LensMode::Normal&&applyZoom&&!wantsPost&&!markedCandidate&&!physicalPane&&
            !exitingTail&&!timeoutRecovery&&!scopedMcx&&!scarSight&&opticState==bf2oe_mcx_optic::Unknown;
        diag.summaryLive+=liveCaptured;diag.summaryPrior+=prior!=nullptr;
        diag.summaryTracking+=trackLegacy;diag.summaryWindow+=searchWindow!=nullptr;diag.summaryDirect+=direct;
        {bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Summary);
            fast=gpu_summary::evaluate(auxiliary,summary,liveCaptured?liveCapture.texture.p:mask.texture.p,
                record.viewport,false,maximumExtentPercent,trackLegacy?&previousSeed:nullptr,searchWindow,prior,
                direct?&freshMaskKey:nullptr,probe.level,waitingMesh,false,gpuRetry,trySplit);
            const auto end=bf2oe_perf::clock();
            if(fast.readStart>=timing.start&&fast.readEnd>=fast.readStart&&fast.copyEnd>=fast.readEnd&&end>=fast.copyEnd){
                diag.summarySubmitTicks+=fast.readStart-timing.start;
                diag.summaryReadTicks+=fast.readEnd-fast.readStart;
                diag.summaryCopyTicks+=fast.copyEnd-fast.readEnd;
                diag.summaryCpuTicks+=end-fast.copyEnd;
            }else if(!fast.rowReadback)diag.summarySubmitTicks+=end-timing.start;
        }
        if(direct&&!fast.glassBounds)++diag.summaryGpuFallback;
        gpuRetry=gpuRetry&&fast.glassBounds;
        if(fast.rowReadback){++diag.summaryRowReadbacks;++gates["gpu_readback_calls"];}
        if(!fast.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("gpu_summary_restore_failed",fast.hr);return FAILED(fast.hr)?fast.hr:E_FAIL;}
        candidate.region=fast.stage;
        if(fast.glassBounds){
            waitingGlass=!gpuRetry;liveAperture=true;liveBox.texture=fast.glassBounds;
            if(gpuRetry){candidate.probe="k1_gpu_retry";++diag.k1GpuRetries;}
            ++diag.gpuGlassDecisions;
            ++diag.liveBoundsBuilds;
        }
        if(coldGlass&&fast.eligible&&!fast.reacquired&&liveCaptured&&!trackLegacy){
            // No pinned zoom mesh yet. Require the current scoped diffuse
            // texture, a centered compact region and a fresh authored target.
            const auto glass=read_texture_marker(materialToken,false,true);
            if(bf2oe_texture_marker::scope_glass(glass)&&bf2oe_texture_marker::current_binding(glass)&&
               glass.bindingShaderId==record.pixelShader&&r6bridge::ConsumedCurrent(*materialToken)){
                waitingGlass=effect_query(bf2oe_lens_effect::FirstGlassRequest,&probe);
            }
        }
        if(waitingMesh&&fast.eligible&&liveCaptured&&!trackLegacy){
            waitingGlass=effect_query(bf2oe_lens_effect::WaitingGlassRequest,&probe);
            if(fast.reacquired&&!waitingGlass){gate("waiting_glass_not_admitted");return S_FALSE;}
        }
        if(fast.reacquired||fast.glassBounds||waitingGlass){
            // K1 summary measures raw geometry. Only the current native-depth
            // replay can supply pixels for a provisional off-axis aperture.
            originalClipDepth=staticFacts.current_uses_clip_depth(auxiliary);
            if(!originalClipDepth){
                const auto ps=bf2oe_ps_id::prepare(auxiliary,retainedObservation,retainedProgram);
                if(!ps.eligible){gate(ps.stage,ps.hr);return S_FALSE;}
            }
            replacing=true;
            const auto visible=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::VisibleRaster);
                return visible_coverage::capture(auxiliary,observation,draw,
                    {true,originalClipDepth,retainedProgram?&retainedProgram:nullptr},true);}();
            replacing=false;
            if(!visible.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(visible.stage,visible.hr);return visible.hr;}
            if(!visible.captured||FAILED(visible.hr)||!observation.texture.p||
               observation.width!=fast.view.width||observation.height!=fast.view.height){
                gate(visible.stage,visible.hr);return S_FALSE;
            }
        }
        if(fast.provenTooWide){
            legacyFailures.rejected(freshMaskKey,frameSerial);
            ++diag.extentRejected;++performance.frame().count[bf2oe_perf::LegacyRejected];
            gate(fast.stage);return S_FALSE;
        }
        if(fast.splitRows||fast.wholeRuns){
            image.width=liveCapture.width;image.height=liveCapture.height;
            if(buildLegacyAperture(fast.splitRows,false)){
                region=fast.region;liveAperture=true;
            }else{
                if(mode==LensMode::Off)return S_FALSE;
                fast.splitRows=fast.wholeRuns=false;
            }
        }
        if(fast.glassBounds){image.width=fast.view.width;image.height=fast.view.height;}
        else if(fast.splitRows||fast.wholeRuns){candidate.region=fast.splitRows?"legacy_split_gpu":"legacy_whole_gpu";}
        else if(fast.eligible){image.width=fast.view.width;image.height=fast.view.height;region=fast.region;++gates["mask_summary_selected"];}
        else if(fast.provenSeedEmpty){
            const bool entering=mode==LensMode::Normal&&!acceptedEver&&!exitingTail&&
                !timeoutRecovery&&!searchWindow&&!physicalPane&&!replacementCandidate;
            legacyFailures.rejected(freshMaskKey,frameSerial,entering);++performance.frame().count[bf2oe_perf::LegacyRejected];
            ++gates["legacy_proven_empty_skipped_full_readback"];gate("seed_empty");return S_FALSE;
        }
        else if(sceneLodReplacement){
            legacyFailures.rejected(freshMaskKey,frameSerial);
            gate("scene_lod_no_compact_proof");return S_FALSE;
        }
        else if(fast.fallbackCrop.x0<fast.fallbackCrop.x1&&[&](){
            bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LegacyCropReadback);
            return gpu_summary::read_crop(auxiliary,summary,liveCaptured?liveCapture.texture.p:mask.texture.p,
                                          fast.fallbackCrop,image);
        }()){
            ++performance.frame().count[bf2oe_perf::LegacyCropReads];++gates["legacy_tracked_crop_readback"];
        }else {
            ++gates["gpu_full_readback_calls"];
            ++performance.frame().count[bf2oe_perf::FullReads];
            const auto read=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::FullReadback);return liveCaptured?live_mask_capture::readback(auxiliary,liveCapture,image):coverage::readback(auxiliary,mask,image);}();
            if(FAILED(read.hr)||!read.captured){clear_effect();gate(read.stage,FAILED(read.hr)?read.hr:E_FAIL);return FAILED(read.hr)?read.hr:E_FAIL;}
        }
    }else{
        // Keep both observations of this CURRENT draw alive. A failed GPU proof
        // can read these snapshots through the unchanged CPU selector/rim path.
        bool visibleCaptured=false,rawCaptured=false;
        auto captureObservation=[&](bool visibility)->HRESULT{
            auto& context=visibility?observation:rawObservation;
            replacing=true;
            const auto captured=[&](){bf2oe_perf::Timer timing(performance.frame(),visibility?bf2oe_perf::VisibleRaster:bf2oe_perf::RawRaster);
                return visible_coverage::capture(auxiliary,context,draw,
                    {true,originalClipDepth,retainedProgram?&retainedProgram:nullptr},visibility);}();
            replacing=false;
            if(!captured.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("visible_restore_failed",captured.hr);return captured.hr;}
            if(FAILED(captured.hr)||!captured.captured){gate(captured.stage,captured.hr);return FAILED(captured.hr)?captured.hr:S_FALSE;}
            if(visibility)visibleCaptured=true;else rawCaptured=true;
            return S_OK;
        };
        auto observe=[&](bool visibility,coverage::Image& output)->HRESULT{
            if(!(visibility?visibleCaptured:rawCaptured)){
                const HRESULT captured=captureObservation(visibility);if(captured!=S_OK)return captured;
            }
            auto& context=visibility?observation:rawObservation;
            ++gates["gpu_readback_calls"];
            ++performance.frame().count[bf2oe_perf::NewReads];
            const auto read=[&](){bf2oe_perf::Timer timing(performance.frame(),visibility?bf2oe_perf::VisibleReadback:bf2oe_perf::RawReadback);return visible_coverage::readback(auxiliary,context,output);}();
            if(FAILED(read.hr)||!read.captured){gate(read.stage,read.hr);return FAILED(read.hr)?read.hr:S_FALSE;}
            if(!bf2oe_region::normalize_observation(output.argb)){newProbeBudget.rejected(probeKey,bf2oe_probe_budget::Failure::Permanent);diag.probeFailure=bf2oe_probe_budget::failure_name(newProbeBudget.last.failure);gate("visible_observation_encoding");return S_FALSE;}
            return S_OK;
        };
        hr=captureObservation(true);if(hr!=S_OK)return hr;
        image.width=observation.width;image.height=observation.height;
        const bool supportedInitial=!initialGpuBlocked&&!liveFollowBlocked&&
            observation.samples==D3DMULTISAMPLE_NONE&&observation.texture.p&&
            gpu_initial_proof::supported(image.width,image.height,displayDivisor,proofScale);
        diag.actualInitialGpuSupported=supportedInitial;
        diag.initialGpuReason=initialGpuBlocked?"initial_GPU_API_disabled_this_ADS":!supportedInitial?"initial_GPU_domain_CPU_fallback":"initial_GPU_pending";
        if(supportedInitial){
            ++diag.initialGpuAttempts;
            seedResult=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveBoundsReduction);
                return gpu_seed_runs::evaluate(auxiliary,seedRuns,observation.texture.p,image.width,image.height,
                    record.viewport.X+record.viewport.Width/2,record.viewport.Y+record.viewport.Height/2,false,false,maximumExtentPercent);}();
            if(!seedResult.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(seedResult.stage,seedResult.hr);return seedResult.hr;}
            if(seedResult.eligible){
                hr=captureObservation(false);if(hr!=S_OK)return hr;
                auto initialClip=bf2oe_region::Bounds{record.viewport.X,record.viewport.Y,
                    record.viewport.X+record.viewport.Width,record.viewport.Y+record.viewport.Height};
                if(proofScale){
                    RECT scissor{};DWORD enabled=FALSE;
                    hr=auxiliary->GetRenderState(D3DRS_SCISSORTESTENABLE,&enabled);
                    if(SUCCEEDED(hr)&&enabled)hr=auxiliary->GetScissorRect(&scissor);
                    if(FAILED(hr)){clear_ads_lock();clear_effect();gate("region_scale_source_domain_query",hr);return hr;}
                    if(enabled){
                        initialClip.x0=UINT((std::max)(int64_t(initialClip.x0),int64_t(scissor.left)));
                        initialClip.y0=UINT((std::max)(int64_t(initialClip.y0),int64_t(scissor.top)));
                        initialClip.x1=UINT((std::max)(int64_t(0),(std::min)(int64_t(initialClip.x1),int64_t(scissor.right))));
                        initialClip.y1=UINT((std::max)(int64_t(0),(std::min)(int64_t(initialClip.y1),int64_t(scissor.bottom))));
                    }
                }
                // 0=strict, 1=verified action plus exact draw history,
                // 2=Confirmed current target in the native camera interval.
                // Keep action priority and short-circuit query order from LP4.
                unsigned verticalPermission=0;
                if(mode==LensMode::Normal){
                    if(historicalMatch&&effect_query(33,&probe))verticalPermission=1;
                    else if(effect_query(34,&probe))verticalPermission=2;
                }
                const auto* sortFootprint=xm4Alternate&&seedRuns.committedKey==adsLock.key?&xm4AlternateFootprint:nullptr;
                initialResult=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::InitialCertificate);
                    return gpu_initial_proof::evaluate(auxiliary,initialProof,observation.texture.p,rawObservation.texture.p,
                        seedResult,image.width,image.height,record.viewport,displayDivisor,proofScale,
                        &initialClip,maximumExtentPercent,boundaryPolicy,verticalPermission!=0,sortFootprint,false,
                        (geometryOnly||((ordinaryLens||mode==LensMode::Force)&&
                         (!replacementCandidate||returnToMain||colorTargetReplacement)))&&
                        !wantsPost&&!liveFollowBlocked,gapDraw);}();
                xm4SortReproved=initialResult.usedReproofFootprint&&initialResult.outcome==gpu_initial_proof::Outcome::Accepted;
                if(initialResult.seedEmpty&&sortFootprint){
                    // Sort changes only inherit a search position. The new
                    // draw must pass the full current raw and visible proof.
                    const auto alternateSeed=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::LiveBoundsReduction);
                        return gpu_seed_runs::evaluate(auxiliary,seedRuns,observation.texture.p,image.width,image.height,
                            record.viewport.X+record.viewport.Width/2,record.viewport.Y+record.viewport.Height/2,
                            true,true,maximumExtentPercent,false,true);}();
                    if(!alternateSeed.restored){
                        captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();
                        gate(alternateSeed.stage,alternateSeed.hr);return alternateSeed.hr;
                    }
                    if(alternateSeed.eligible){
                        auto alternateResult=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::InitialCertificate);
                            return gpu_initial_proof::evaluate(auxiliary,initialProof,observation.texture.p,rawObservation.texture.p,
                                alternateSeed,image.width,image.height,record.viewport,displayDivisor,proofScale,
                                &initialClip,maximumExtentPercent,boundaryPolicy,false,sortFootprint,true);}();
                        xm4SortReproved=alternateResult.outcome==gpu_initial_proof::Outcome::Accepted;
                        if(xm4SortReproved||!alternateResult.restored){
                            alternateResult.compactReadbacks+=initialResult.compactReadbacks;
                            alternateResult.compactReadbackBytes+=initialResult.compactReadbackBytes;
                            alternateResult.readbackTicks+=initialResult.readbackTicks;
                            initialResult=std::move(alternateResult);seedResult=alternateSeed;
                        }else{
                            initialResult.compactReadbacks+=alternateResult.compactReadbacks;
                            initialResult.compactReadbackBytes+=alternateResult.compactReadbackBytes;
                            initialResult.readbackTicks+=alternateResult.readbackTicks;
                        }
                    }
                }
                diag.initialGpuReason=initialResult.stage;
                if((verticalPermission!=0)&&initialResult.outcome==gpu_initial_proof::Outcome::Accepted&&
                   bf2oe_component_extent::classify(initialResult.region,{record.viewport.X,record.viewport.Y,
                     record.viewport.X+record.viewport.Width,record.viewport.Y+record.viewport.Height},maximumExtentPercent)==bf2oe_component_extent::Admission::Rejected)
                    diag.initialGpuReason=verticalPermission==2?"settling_vertical_gpu_certified":"movement_vertical_gpu_certified";
                candidate.region=initialResult.stage;
                diag.initialCompactReads+=initialResult.compactReadbacks;
                diag.initialCompactReadBytes+=initialResult.compactReadbackBytes;
                diag.initialAxisUploadBytes+=initialResult.axisUploadBytes;
                diag.initialAxisUploadTicks+=initialResult.axisUploadTicks;
                auto& readCost=performance.frame().cost[bf2oe_perf::InitialCertificateReadback];
                readCost.calls+=initialResult.compactReadbacks;readCost.ticks+=initialResult.readbackTicks;
                if(!initialResult.restored||initialResult.outcome==gpu_initial_proof::Outcome::FatalRestore){
                    captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate(initialResult.stage,initialResult.hr);return initialResult.hr;
                }
                if(gapDraw&&initialResult.guardedBounds){
                    seedResult.bounds=initialResult.guardedBounds;
                    seedFollow=true;liveAperture=true;gpuRetry=true;
                    ++diag.liveBoundsBuilds;
                }else if(initialResult.outcome==gpu_initial_proof::Outcome::Accepted){
                    currentRowsCertified=true;region=initialResult.region;seedProofEligible=true;
                    ++diag.initialGpuAccepted;++diag.seedProofAttempts;++diag.seedProofAccepted;
                    seedProofReason="seed_rows_initial_GPU_certified";
                }else if(initialResult.outcome==gpu_initial_proof::Outcome::DefiniteReject){
                    ++diag.initialGpuRejects;++performance.frame().count[bf2oe_perf::NewRejected];
                    diag.regionRejectReason=initialResult.seedEmpty?"seed_empty":initialResult.stage;
                    // Only the current consumed post-timeout marker proof can
                    // earn this single retry. GPU readback completed above; no
                    // deferred callback, polling, or generic search reset exists.
                    if(recoveryAttempt){
                        const bool transient=timeoutRecovery&&proofRequiresMarker&&initialResult.transientSeedEmpty&&
                            initialResult.stage&&!std::strcmp(initialResult.stage,"initial_seed_empty")&&
                            materialToken&&r6bridge::ConsumedCurrent(*materialToken);
                        if(transient&&markerRecovery.defer_seed_empty(recoveryAttempt,currentTextureMarker,GetTickCount())){
                            ++diag.markerSeedRetryArmed;diag.markerRecoveryReason="initial_seed_empty_retry_wait";
                        }else diag.markerRecoveryReason=recoveryAttempt.ordinal==2?"recovery_retry_spent":initialResult.stage;
                    }
                    const bool sortPoseRejected=xm4Alternate&&
                        (initialResult.transientSeedEmpty||!std::strcmp(initialResult.stage,"initial_center_or_extent_rejected"));
                    using ProbeFailure=bf2oe_probe_budget::Failure;
                    const bool layerPose=ordinaryLens&&!std::strcmp(initialResult.stage,"initial_center_or_extent_rejected");
                    if(ordinaryLens&&!acceptedEver&&!historicalMatch)
                        newProbeBudget.cold.miss(initialResult.transientSeedEmpty);
                    if(ordinaryLens&&!adsLock.active&&(initialResult.seedEmpty||layerPose))
                        newProbeBudget.layers.missed(freshMaskKey,GetTickCount());
                    newProbeBudget.rejected(probeKey,sortPoseRejected?ProbeFailure::SortPose:
                        initialResult.seedEmpty?ProbeFailure::SeedEmpty:layerPose?ProbeFailure::LayerPose:ProbeFailure::Permanent);
                    diag.probeFailure=bf2oe_probe_budget::failure_name(newProbeBudget.last.failure);
                    gate(initialResult.stage,initialResult.hr);return S_FALSE;
                }else if(FAILED(initialResult.hr))initialGpuBlocked=true;
            }else {initialGpuBlocked=true;diag.initialGpuReason=seedResult.stage;}
        }
        if(gapDraw&&!initialResult.guardedBounds){gate("seed_cooldown_gpu_unavailable");return S_FALSE;}
        if((geometryOnly||sceneLodReplacement)&&!currentRowsCertified&&!gapDraw){
            gate(sceneLodReplacement?"scene_lod_no_compact_proof":"independent_no_compact_proof");return S_FALSE;
        }
        if(!currentRowsCertified&&!gapDraw){
            // A speculative return to the earlier layer must not force a full
            // readback. Keep the working layer if compact proof is inconclusive.
            if(layerRetry){gate("earlier_layer_no_compact_proof");return S_FALSE;}
            ++diag.initialGpuFallbacks;candidate.region="cpu_visible_selection";
            // A rejected CPU visible region still avoids the raw CPU readback.
            hr=observe(true,image);if(hr!=S_OK)return hr;
            {bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Select);region=select_mask_region(image,record.viewport);}
            if(!region.eligible_region()||region.mask.empty()){
                ++performance.frame().count[bf2oe_perf::NewRejected];
                diag.regionRejectReason=bf2oe_region::reject_reason_name(region.reason);
                const bool poseMiss=ordinaryLens&&!adsLock.active&&
                    (region.reason==bf2oe_region::RejectReason::SeedEmpty||
                     region.reason==bf2oe_region::RejectReason::TouchesViewportBoundary);
                if(poseMiss)newProbeBudget.layers.missed(freshMaskKey,GetTickCount());
                using ProbeFailure=bf2oe_probe_budget::Failure;
                newProbeBudget.rejected(probeKey,region.reason==bf2oe_region::RejectReason::SeedEmpty?
                    ProbeFailure::SeedEmpty:poseMiss?ProbeFailure::LayerPose:ProbeFailure::Permanent);
                diag.probeFailure=bf2oe_probe_budget::failure_name(newProbeBudget.last.failure);
                gate(bf2oe_region::reject_reason_name(region.reason));return S_FALSE;
            }
            candidate.region="cpu_raw_boundary_proof";hr=observe(false,rawGeometry);if(hr!=S_OK)return hr;
        }
    }
    if(liveAperture&&(scopedMcx||wholeMainGlass)&&(!follow||mcxCoverageCadence.due(frameSerial,configuredMaskRefreshFrames.load()))){
        // First admission and cadence checks confirm a current nonempty region.
        // The GPU still validates current coverage on the intervening frames.
        // On the existing refresh cadence, read the already produced 1x1
        // current bounds, never a prior mask. Payload size does not bound
        // GetRenderTargetData synchronization cost; diagnostics time the wait.
        const auto began=bf2oe_perf::clock();
        const auto current=bf2oe_current_bounds::read(auxiliary,mcxCurrentBounds,
            seedFollow?seedResult.bounds:liveBox.texture,image.width,image.height);
        if(scopedMcx){diag.mcxCoverageReadTicks+=bf2oe_perf::clock()-began;++diag.mcxCoverageReads;}
        else ++gates[scarPaneSelected?"scar_current_glass_bounds_read":"mk47_current_glass_bounds_read"];
        const bool nonempty=SUCCEEDED(current.hr)&&current.coverage==bf2oe_mcx_lens::Coverage::Nonempty;
        const bool extent=nonempty&&bf2oe_component_extent::extent_allows(
            {UINT(current.box[0]),UINT(current.box[1]),UINT(current.box[2]),UINT(current.box[3])},
            {record.viewport.X,record.viewport.Y,record.viewport.X+record.viewport.Width,record.viewport.Y+record.viewport.Height},maximumExtentPercent);
        const bool firstGlass=!wholeMainGlass||follow||(nonempty&&
            current.box[2]-current.box[0]>=4&&current.box[3]-current.box[1]>=4&&
            current.box[0]>record.viewport.X&&current.box[1]>record.viewport.Y&&
            current.box[2]<record.viewport.X+record.viewport.Width&&current.box[3]<record.viewport.Y+record.viewport.Height);
        if(!nonempty||!extent||!firstGlass){
            if(scopedMcx){
                if(current.coverage==bf2oe_mcx_lens::Coverage::Empty)++diag.mcxCoverageEmpty;else ++diag.mcxCoverageErrors;
            }
            // Skip this draw only. A transient occlusion during walking must
            // not retire the verified optic, reset FOV or back off the next pose.
            mcxCoverageCadence.mark(frameSerial);
            gate(scarPaneSelected?(nonempty?"scar_glass_extent_rejected":"scar_glass_no_current_coverage"):mk47PaneSelected?(nonempty?"mk47_glass_extent_rejected":"mk47_glass_no_current_coverage"):nonempty?"mcx_current_bounds_extent_rejected":current.stage,current.hr);return S_FALSE;
        }
        mcxCoverageCadence.mark(frameSerial);
    }else if(liveAperture&&scopedMcx)++diag.mcxCoverageSkipped;
    if(!liveAperture&&!reuseMask&&!fast.eligible&&record.legacyK1){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Select);region=select_mask_region(image,record.viewport,trackLegacy?&previousSeed:nullptr,searchWindow);}
    if(!liveAperture&&!reuseMask&&!currentRowsCertified&&(!region.eligible_region()||(!fast.eligible&&region.mask.empty()))){
        if(record.legacyK1){legacyFailures.rejected(freshMaskKey,frameSerial);++performance.frame().count[bf2oe_perf::LegacyRejected];}
        else ++performance.frame().count[bf2oe_perf::NewRejected];
        diag.regionRejectReason=bf2oe_region::reject_reason_name(region.reason);
        gate(bf2oe_region::reject_reason_name(region.reason));return S_FALSE;
    }
    if(!liveAperture&&!reuseMask&&!currentRowsCertified&&!record.legacyK1&&!bf2oe_material::centered_component(region,record.viewport,maximumExtentPercent)){
        newProbeBudget.rejected(probeKey,bf2oe_probe_budget::Failure::Permanent);diag.probeFailure=bf2oe_probe_budget::failure_name(newProbeBudget.last.failure);
        gate("double_alpha_component_center_or_extent");return S_FALSE;
    }
    if(!liveAperture&&!reuseMask&&!currentRowsCertified&&!record.legacyK1){
        bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Rim);
        if(!bf2oe_region::boundary_proof(rawGeometry.argb,image.argb,region,image.width,image.height,boundaryPolicy)){
            newProbeBudget.rejected(probeKey,bf2oe_probe_budget::Failure::Permanent);diag.probeFailure=bf2oe_probe_budget::failure_name(newProbeBudget.last.failure);
            ++performance.frame().count[bf2oe_perf::NewRejected];gate(proofRequiresMarker?"marked_component_raw_interior_missing":"new_route_no_closed_native_occlusion_rim");return S_FALSE;
        }
    }
    // A failed compact proof can still produce an exact CPU component.
    // Promote only after validating the current pixels, not on a cache hit.
    bool wholeLegacy=fast.wholeRuns,legacyRows=fast.splitRows;
    if(record.legacyK1&&!fast.eligible&&!liveAperture&&!reuseMask&&liveCaptured&&fast.fallbackPixels&&
       !liveFollowBlocked&&!exitingTail&&!timeoutRecovery&&!markedCandidate&&!wantsPost&&applyZoom&&
       mode==LensMode::Normal&&!scopedMcx&&!scarSight&&opticState==bf2oe_mcx_optic::Unknown&&
       region.id==1&&region.area&&!region.mask.empty()&&region.mask[size_t(image.height/2)*image.width+image.width/2]){
        bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Select);
        const auto& b=fast.fallbackCrop;
        wholeLegacy=region.area==fast.fallbackPixels;
        if(!wholeLegacy&&region.area<fast.fallbackPixels){
            legacyRows=seed_run_model::matches_selected_rows(image.argb,region.mask,image.width,image.height,b.x0,b.y0,b.x1,b.y1);
        }
    }
    if(!liveAperture&&!reuseMask&&!currentRowsCertified&&!record.legacyK1){
        ++diag.seedProofAttempts;seedProofReason="seed_rows_unsupported_domain";
        if(observation.texture.p&&observation.samples==D3DMULTISAMPLE_NONE&&same_material(material,material)){
            try{
                std::vector<uint8_t> binary(image.argb.size());
                for(size_t i=0;i<binary.size();++i)binary[i]=image.argb[i]==0xff010000u?1:0;
                const auto model=seed_run_model::extract(binary.data(),image.width,image.height,
                    int(record.viewport.X+record.viewport.Width/2),int(record.viewport.Y+record.viewport.Height/2));
                seedProofEligible=model.valid&&!model.mask.empty()&&model.mask==region.mask;
                seedProofReason=seedProofEligible?"seed_rows_initial_exact":"seed_rows_initial_component_mismatch";
            }catch(...){seedProofReason="seed_rows_initial_allocation_failed";}
        }
        if(seedProofEligible)++diag.seedProofAccepted;
        ++gates[seedProofReason];
    }
    if(searchWindow&&!liveAperture&&!reuseMask){
        const UINT cx=record.viewport.X+record.viewport.Width/2,cy=record.viewport.Y+record.viewport.Height/2;
        const auto& b=region.bounds;
        const bool tracks=xm4Alternate?gpu_initial_proof::overlap_for_reproof(k1Footprint,region,
            {record.viewport.X,record.viewport.Y,record.viewport.X+record.viewport.Width,record.viewport.Y+record.viewport.Height},
            maximumExtentPercent):bf2oe_region::tracking_extent(k1Footprint,b);
        if(!(b.x0<=cx&&cx<b.x1&&b.y0<=cy&&cy<b.y1)&&
           !tracks){
            legacyFailures.rejected(freshMaskKey,frameSerial);++performance.frame().count[bf2oe_perf::LegacyRejected];
            gate("legacy_tracked_extent_discontinuity");return S_FALSE;
        }
    }
    const auto originalExtent=reuseMask?cachedOriginalExtent:region.bounds;
    if(!liveAperture&&!bf2oe_component_extent::extent_allows(originalExtent,
        {record.viewport.X,record.viewport.Y,record.viewport.X+record.viewport.Width,record.viewport.Y+record.viewport.Height},maximumExtentPercent)){
        ++diag.extentRejected;
        if(record.legacyK1){legacyFailures.rejected(freshMaskKey,frameSerial);++performance.frame().count[bf2oe_perf::LegacyRejected];}
        gate("lens_component_extent_limit");return S_FALSE;
    }
    if(!liveAperture&&(wholeLegacy||legacyRows)){
        if(buildLegacyAperture(legacyRows,false))liveAperture=true;
        else{
            if(mode==LensMode::Off)return S_FALSE;
            wholeLegacy=legacyRows=false; // CPU-selected mask is still intact.
        }
    }
    if(!gpuRetry){
        ++gates[record.legacyK1?"selected_legacy_K1":"selected_material_occluded_opening"];
        ++performance.frame().count[record.legacyK1?bf2oe_perf::SelectedLegacy:bf2oe_perf::SelectedNew];
        if(record.legacyK1)legacyFailures.accepted(freshMaskKey);
        else if(colorTargetReplacement||returnToMain)newProbeBudget.accepted(probeKey);
    }
    candidate.regionSelected=!fast.glassBounds&&!gapDraw;
    if(fast.splitRows||fast.wholeRuns)candidate.region=fast.splitRows?"legacy_split_gpu":"legacy_whole_gpu";
    else if(wholeLegacy||legacyRows)candidate.region=wholeLegacy?"legacy_whole_exact":"legacy_rows_exact";
    else if(gapDraw)candidate.region=initialResult.stage;
    else if(fast.glassBounds)candidate.region=fast.stage;
    else if(liveAperture||reuseMask)candidate.region=scarPaneSelected?"scar_main_glass_visible":mk47PaneSelected?"mk47_main_glass_visible":nearPaneSelected?"mcx_eye_face_visible":follow?"current_follow":"cached_proof";
    // A heat-only draw without the clean scene does not renew the FOV arm.
    // finish_frame keeps the existing bounded gap policy for paired zoom.
    if(!gpuRetry){
        if(!missingNearScene||!wantsZoom)frameEligible=true;
        if((record.legacyK1&&!fast.glassBounds)||wantsPost)acceptedEver=true;
        ++selected;
    }
    bool clipReady=false;
    if(clipRequested&&bf2oe_hud_gui::sight_matches_optic(clipSight,opticState)&&!reuseMask&&
       (record.legacyK1||geometryOnly||(materialToken&&r6bridge::ConsumedCurrent(*materialToken)))){
        // Publish unscaled physical lens coverage before any zoom-only resizing.
        // The HUD can be drawn much later; copy only the current observation.
        const bool rows=currentRowsCertified||seedFollow;
        auto* pixels=rows?seedResult.rows:physicalPane?panePixels:(follow||wholeLegacy)?liveCapture.texture.p:(fast.reacquired||fast.glassBounds||waitingGlass)?observation.texture.p:fast.eligible?fast.view.texture:nullptr;
        auto* bounds=seedFollow?seedResult.bounds:liveAperture?liveBox.texture:nullptr;
        clipReady=reticleClip.publish(auxiliary,freshMaskKey,frameSerial,image.width,image.height,
            record.viewport,maximumExtentPercent,originalExtent,pixels,bounds,rows,region.mask);
        if(clipReady){
            ++diag.hudPublished;
            reticleClip.markerRequired=proofRequiresMarker;
            reticleClip.sight=clipSight;
            reticleClip.level=probe.level;
        }
    }
    IDirect3DTexture9* heatSource=nullptr;
    bool thermalWithoutHeat=false;
    if(wantsThermal){
        const char* heatFailure="world_heat_boundary_unavailable_for_lens";
        if(worldMaskEffect==bf2oe_lens_effect::Thermal&&worldBoundarySeen&&
           (!configuredThermalEnemyOnly||(worldEnemyDrawn&&
            worldEnemyTeam==effect_scalar(bf2oe_lens_effect::EnemyTeamRequest,probe.player,probe.actor,probe.weapon))))
            heatSource=worldHeat.texture(target.p,record.viewport,heatFailure);
        if(!heatSource){
            if(!heatFailure)heatFailure="world_heat_texture_unavailable";
            if(++gates[heatFailure]==1)report_mode(heatFailure);
            heatSource=worldHeat.neutral_texture(auxiliary);
            thermalWithoutHeat=heatSource!=nullptr;
            if(thermalWithoutHeat)++gates["thermal_palette_without_world_heat"];
            else{candidate.outcome=heatFailure;++gates["thermal_neutral_texture_unavailable"];}
        }
    }else if(wantsHighlight&&worldMaskEffect==bf2oe_lens_effect::EnemyHighlight&&worldBoundarySeen&&worldEnemyDrawn&&
             worldEnemyTeam==effect_scalar(bf2oe_lens_effect::EnemyTeamRequest,probe.player,probe.actor,probe.weapon)){
        const char* maskFailure=nullptr;
        heatSource=worldHeat.texture(target.p,record.viewport,maskFailure);
    }
    // Normal mode may not magnify the interim glass. Keep only the
    // verified draw identity so the zoom LOD can request its own proof.
    if(unscoped&&record.legacyK1&&liveCaptured&&fast.eligible&&!fast.reacquired&&
       !physicalPane&&!waitingGlass&&!gpuRetry&&!wantsPost&&!historicalMatch)
        remember_historical_hint(freshMaskKey,false,material);
    auto trackHudOnly=[&](){
        if(clipReady&&!gpuRetry&&!fast.glassBounds){
            // Only explicit clip-only mode can reserve this frame. A HUD
            // proof during zoom admission must leave later candidates eligible.
            reticleClip.alone=!wantsZoom&&!wantsPost;
            // A current confirmed HUD aperture completes the initial search.
            // Never treat a conditional GPU preview as such a confirmation.
            acceptedEver=true;searchTimedOut=false;
            // A permitted effect can be below threshold for the entire ADS.
            // Keep the proven geometry for a fresh draw, never a camera ticket.
            if(!physicalPane&&!reticleClip.alone&&mode==LensMode::Normal&&
               !exitingTail&&!timeoutRecovery&&!liveFollowBlocked&&!adsPending){
                // K1 learns only a complete current aperture. Never promote
                // a provisional entry mesh or an unproven partial silhouette.
                const bool legacyProof=liveCaptured&&!waitingGlass&&!fast.reacquired&&
                    (fast.eligible||wholeLegacy||legacyRows);
                if((record.legacyK1?legacyProof:seedProofEligible)&&(!adsLock.active||adsClipOnly)&&!follow){
                    if(record.legacyK1)hold_ads_lock(freshMaskKey);
                    else hold_ads_lock(freshMaskKey,true,&material,originalClipDepth,proofRequiresMarker);
                    adsClipOnly=adsLock.active;
                    if(adsClipOnly)remember_proven_identity(legacyRows,clipSight);
                }
                if(adsClipOnly&&adsLock.key==freshMaskKey&&(currentRowsCertified||seedFollow))
                    seedRuns.commit(freshMaskKey);
                if(!record.legacyK1)newProbeBudget.accepted(probeKey);
            }
            if(reticleClip.alone){
                if(physicalPane&&!follow)hold_ads_lock(freshMaskKey,!record.legacyK1,&material,originalClipDepth,proofRequiresMarker);
                else if(!liveAperture&&!liveFollowBlocked){
                    if(record.legacyK1&&fast.eligible&&liveCaptured)hold_ads_lock(freshMaskKey);
                    else if(!record.legacyK1&&seedProofEligible)
                        hold_ads_lock(freshMaskKey,true,&material,originalClipDepth,proofRequiresMarker);
                }
                if((seedFollow||currentRowsCertified)&&adsLock.active&&adsLock.key==freshMaskKey)
                    seedRuns.commit(freshMaskKey);
                if(adsLock.active&&adsLock.key==freshMaskKey)remember_proven_identity();
                if(record.legacyK1&&!liveAperture){
                    remember_historical_hint(freshMaskKey,false,material);
                    const int slot=historicalHints.find(freshMaskKey);
                    if(slot>=0)historicalK1Footprint[slot]=originalExtent;
                }
                if(markedCandidate){selectedMarked=true;selectedMarkedKey=freshMaskKey;}
                if(!record.legacyK1)newProbeBudget.accepted(probeKey);
                if(colorTargetReplacement&&++gates["lens_color_target_current_reproved"]==1)
                    report_mode("lens_color_target_current_reproved");
            }
            candidate.outcome="reticle_aperture_ready";
        }
    };
    if(!applyZoom&&!heatSource){
        trackHudOnly();
        return S_FALSE;
    }
    // A complete initial region proof may retain identity while waiting for a
    // real paired camera ticket. No old screen mask or drawing ticket is retained.
    if(!gpuRetry&&!clipReady&&applyZoom&&!heatSource&&!physicalPane&&!record.legacyK1&&mode==LensMode::Normal&&!adsLock.active&&
       !replacementCandidate&&!exitingTail&&effect_mode()==1){
        if(!geometryOnly&&(!materialToken||!r6bridge::ConsumedCurrent(*materialToken))){
            gate("material_scope_expired_before_pending_identity");return S_FALSE;
        }
        hold_ads_lock(freshMaskKey,true,&material,originalClipDepth,proofRequiresMarker);
        adsPending=adsLock.active;adsPendingRows=seedProofEligible&&!liveFollowBlocked;adsPendingSince=GetTickCount();
        if(adsPending)++gates["new_Normal_proven_identity_waiting_camera"];
    }
    bool pairedDraw=false;
    float drawRatio=configuredRatio;
    if(gpuRetry){
        if((!geometryOnly&&(!materialToken||!r6bridge::ConsumedCurrent(*materialToken)))||
           (mode==LensMode::Normal&&(!effect_query(2,&probe)||!effect_ratio(probe,drawRatio)))){
            gate("retry_camera_expired");return S_FALSE;
        }
        diag.finalFov=candidate.camera=gapDraw?"seed_retry_current_view":"k1_retry_current_ticket";
    }else if(waitingGlass){
        // Recheck after the visibility pass. This draw cannot reserve the
        // next frame, arm the camera or become the normal zoom identity.
        const int request=coldGlass?bf2oe_lens_effect::FirstGlassRequest:bf2oe_lens_effect::WaitingGlassRequest;
        if((fast.glassBounds&&(!materialToken||!r6bridge::ConsumedCurrent(*materialToken)))||!effect_query(request,&probe)){
            gate("waiting_glass_camera_expired");return S_FALSE;
        }
        diag.finalFov=candidate.camera=coldGlass?"first_glass_admitted":"waiting_glass_admitted";
    }else if(applyZoom&&mode==LensMode::Normal&&effect_mode()==2){
        effectArmed=false;effectPlayer=effectActor=effectWeapon=pairedZoom=pairedLevel=0;
        applyZoom=exitingTail||effect_query(6,&probe);
        diag.finalFov=applyZoom?"uncoupled_admitted":"uncoupled_threshold_rejected";
        candidate.camera=diag.finalFov;
        if(!applyZoom)gate("native_FOV_target_threshold_rejected");
    }else if(applyZoom&&mode==LensMode::Normal){
        // Native admission applies the weapon profile priority, then supplies
        // the current continuous effective ratio through an actual camera ticket.
        if(!exitingTail&&!effect_query(1,&probe)){
            if(!heatSource&&!(adsLock.active&&!adsPending))clear_ads_lock();
            clear_effect();candidate.camera="arm_rejected";gate("FOV_arm_rejected");applyZoom=false;
        }else{
            const bool newlyArmed=!effectArmed;
            effectArmed=true;effectPlayer=probe.player;effectActor=probe.actor;effectWeapon=probe.weapon;
            if(newlyArmed)report_mode("one_region_armed_wait_actual_camera_compensation");
            if(!effect_query(2,&probe)){
                candidate.outcome="await_actual_camera_compensation";diag.finalFov="await_actual_camera";++gates["await_actual_camera_compensation"];applyZoom=false;
            }else if(!effect_ratio(probe,drawRatio)){
                if(!heatSource&&!(adsLock.active&&!adsPending))clear_ads_lock();
                diag.finalFov="paired_ratio_unavailable";clear_effect();gate("paired_effective_lens_ratio_unavailable");applyZoom=false;
            }else{diag.finalFov="paired_admitted";pairedDraw=!exitingTail;}
            candidate.camera=diag.finalFov;
        }
    }
    if(!applyZoom){
        if(!heatSource){trackHudOnly();return S_FALSE;}
        drawRatio=1.f;
        diag.finalFov=wantsThermal?"thermal_without_lens_magnification":"enemy_highlight_without_lens_magnification";
    }
    const unsigned learningReceipt=applyZoom&&!gpuRetry&&mode==LensMode::Normal&&!exitingTail?effect_scalar(30):0;
    const int regionScalePercent=applyZoom?configuredRegionScalePercent:0;
    // Keep the CPU-selected mask unscaled too. A cache hit can serve a
    // post-only frame after the camera drops zoom admission, and vice versa.
    const masked_zoom::MaskView view{image.width,image.height,region.mask.data(),region.mask.size()};
    bool useCache=reuseMask;
    // Off-axis entry is provisional. Revalidate it on every draw until an
    // ordinary centered proof can establish the normal GPU follow lock.
    if(!liveAperture&&!reuseMask&&!currentRowsCertified&&!fast.reacquired&&!waitingGlass){
        cachedMask.clear();cacheValid=false;
        const auto stored=[&](){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Upload);return fast.eligible?masked_zoom::cache_gpu(auxiliary,cachedMask,fast.view):masked_zoom::cache_cpu(auxiliary,cachedMask,view,displayDivisor);}();
        useCache=stored.eligible;
        if(!stored.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("mask_cache_restore_failed",stored.hr);return FAILED(stored.hr)?stored.hr:E_FAIL;}
        if(!useCache)++gates["mask_cache_store_failed_original_path"];
        else {++gates["mask_cache_refreshed"];++performance.frame().count[bf2oe_perf::CacheRefresh];}
    }
    const masked_zoom::Domain domain{target.p,depth.p,record.viewport,!record.legacyK1||liveCaptured};
    masked_zoom::Settings settings{float(record.viewport.X)+.5f*record.viewport.Width-.5f,
        float(record.viewport.Y)+.5f*record.viewport.Height-.5f,drawRatio,1.f,-1.f};
    settings.thermal=wantsThermal&&heatSource;
    settings.enemyHighlight=wantsHighlight&&heatSource;
    if(settings.enemyHighlight){
        const unsigned packed=effect_scalar(bf2oe_lens_effect::EnemyColorRequest);
        settings.enemyColor=(packed>>24)==(bf2oe_lens_effect::EnemyColorTag>>24)?
            packed&0xffffffu:bf2oe_lens_effect::DefaultEnemyColor;
    }
    settings.heat=heatSource;
    auto* cleanThermalScene=heatSource&&mcxWorld.capturedAtBoundary?
        mcxWorld.get(frameSerial,freshOwner,target.p,depth.p,record.viewport):nullptr;
    // The native lens draw supplies its own texture after this composite.
    // First-person particles and other earlier weapon draws are not details.
    settings.worldScene=cleanThermalScene?cleanThermalScene:worldScene;
    settings.thermalStyle=configuredThermalStyle;
    settings.maximumExtentPercent=maximumExtentPercent;
    settings.spatialPercent=applyZoom?spatialTransitionPercent:0u;
    const bool initialRows=currentRowsCertified&&initialResult.liveRows;
    if(currentRowsCertified&&!initialRows)settings.featherPixels=masked_zoom::resolve_feather_pixels(settings.featherPixels,
        float((std::min)(initialResult.displayFootprint.x1-initialResult.displayFootprint.x0,initialResult.displayFootprint.y1-initialResult.displayFootprint.y0)));
    settings.seedRows=seedFollow||initialRows;
    if(liveAperture||initialRows)settings.liveBounds=settings.seedRows?seedResult.bounds:liveBox.texture;
    if(heatSource&&seedFollow&&seedResult.recoveryBounds){
        settings.recoveryMask=observation.texture.p;
        settings.recoveryBounds=seedResult.recoveryBounds;
    }
    if(settings.spatialPercent&&!liveAperture&&!initialRows){
        // Existing selection/cache metadata only. No image scan, CPU distance,
        // mapping validation, texture creation/upload, or additional readback.
        const bool initialReducedEmpty=currentRowsCertified&&initialResult.actualDivisor!=displayDivisor;
        const auto bounds=currentRowsCertified?(initialReducedEmpty?region.bounds:initialResult.displayFootprint):useCache?cachedMask.footprint:(fast.eligible?fast.view.bounds:region.bounds);
        const bool alreadyScaled=currentRowsCertified&&initialResult.scaleApplied&&!initialReducedEmpty;
        const float factor=alreadyScaled||!regionScalePercent?1.f:1.f+regionScalePercent*.01f;
        const float bx=.5f*(float(bounds.x0)+float(bounds.x1)),by=.5f*(float(bounds.y0)+float(bounds.y1));
        const float pad=float(displayDivisor)+3.f; // conservative POINT/scale pixel support
        settings.transitionBounds[0]=bx+(float(bounds.x0)-bx)*factor-pad;
        settings.transitionBounds[1]=by+(float(bounds.y0)-by)*factor-pad;
        settings.transitionBounds[2]=bx+(float(bounds.x1)-bx)*factor+pad;
        settings.transitionBounds[3]=by+(float(bounds.y1)-by)*factor+pad;
        for(unsigned i=0;i<4;++i)performance.frame().diagnostic.radialBounds[i]=settings.transitionBounds[i];
        cachedRadial={};cachedRadial.reason="gpu_radial_guards_not_read_back";
    }
    if((!record.legacyK1||gpuRetry)&&!geometryOnly&&(!materialToken||!r6bridge::ConsumedCurrent(*materialToken))){
        clear_ads_lock();clear_effect();gate("material_scope_expired_before_composite");return S_FALSE;
    }
    // Snapshot occurs before this native lens draw. It may still contain earlier
    // weapon draws; this is color resampling, never clean-world/second rendering.
    if(geometryOnly){if(pairedGeometry)++diag.pairedLodAttempts;else ++diag.independentAttempts;}
    diag.submittedLensRatio=drawRatio; // Compatibility: CPU attempt input, even if render never draws.
    // Bounded F6 provenance uses this draw's already-read owner sample. Its
    // getter/receiver traces and the finish_frame camera snapshot are NOT one
    // atomic sample. Do not turn their serials into a common render-frame ID.
    diag.lastComposite.begin(frameSerial,unsigned(mode),freshMaskKey,probe);
    if(heatSource&&r6bridge::ThermalPostSupported())prepared=&thermalPostReplay;
    replacing=true;const auto result=[&](){
        bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::Composite);
        const bf2oe_region::Bounds full{0,0,image.width,image.height};
        constexpr auto normal=masked_zoom::FailPoint::none;
        if(currentRowsCertified&&!initialRows)
            return masked_zoom::render_gpu_data(auxiliary,zoom,initialResult.displayTexture,image.width,image.height,
                initialResult.scaleApplied?full:originalExtent,domain,settings,regionScalePercent,normal,prepared,
                initialResult.actualDivisor,initialResult.scaleApplied);
        if(liveAperture||initialRows){
            auto* pixels=settings.seedRows?seedResult.rows:physicalPane?panePixels:
                fast.glassBounds?observation.texture.p:liveCapture.texture.p;
            return masked_zoom::render_gpu_data(auxiliary,zoom,pixels,image.width,image.height,
                full,domain,settings,regionScalePercent,normal,prepared);
        }
        if(useCache)return masked_zoom::render_cached(auxiliary,zoom,cachedMask,domain,settings,regionScalePercent,normal,prepared);
        if(fast.reacquired||waitingGlass)
            return masked_zoom::render_gpu_data(auxiliary,zoom,observation.texture.p,image.width,image.height,
                fast.view.bounds,domain,settings,regionScalePercent,normal,prepared);
        if(fast.eligible)return masked_zoom::render_gpu(auxiliary,zoom,fast.view,domain,settings,regionScalePercent,normal,prepared);
        // Managed upload fallback uses the same zoom-only sampling rules.
        settings.fallbackScale=regionScalePercent;
        settings.fallbackBounds=originalExtent;
        return masked_zoom::render(auxiliary,zoom,view,domain,settings,normal,prepared);
    }();replacing=false;
    diag.lastComposite.complete(result.drawn,result.restored,uint32_t(result.hr),result.stage);
    diag.lastComposite.maskPath=result.maskPath;
    diag.lastComposite.regionPercent=regionScalePercent;
    diag.lastComposite.edgeReserve=result.edgeReserve;
    diag.lastComposite.largeReserve=result.largeReserve;
    if(!result.restored){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("composite_restore_failed",result.hr);return result.hr;}
    if(!result.drawn||FAILED(result.hr)){clear_effect();gate(result.stage,FAILED(result.hr)?result.hr:E_FAIL);if(follow){clear_ads_lock();liveFollowBlocked=true;cacheValid=false;cachedMask.clear();}return FAILED(result.hr)?result.hr:E_FAIL;}
    if(settings.thermal&&missingNearScene){
        const char* stage="thermal_mcx_current_color_without_world_snapshot";
        if(++gates[stage]==1)report_mode(stage);
    }
    if(settings.spatialPercent){
        const bool shaderFallback=std::strcmp(result.stage,"drawn_transition_shader_fallback")==0;
        const char* edgeStage=shaderFallback?"gpu_radial_shader_unavailable_original_path":"gpu_radial_shader_composited";
        if(++gates[edgeStage]==1)report_mode(edgeStage);
        performance.frame().diagnostic.radialShaderActive=!shaderFallback;
        cachedRadial.reason=shaderFallback?"gpu_radial_shader_unavailable_original_path":"gpu_radial_guards_not_read_back";
    }
    if(gpuRetry){
        // Preserve native detail and post replay for this interval only.
        candidate.outcome=gapDraw?"seed_cooldown_gpu_submitted":"k1_gpu_submitted";
        // Conditional coverage may be empty. A preview must not exclude
        // a later confirmed region, or claim its native post replay.
        if(!gapDraw)frameComposited=true;
        if(settings.thermal)diag.thermal.compositeSubmitted=true;
        ++gates[gapDraw?"seed_cooldown_gpu_submitted":"k1_gpu_retry_submitted"];
        return S_OK;
    }
    if(waitingGlass){
        if(!fast.reacquired&&!fast.glassBounds){
            // Preserve both exact alpha-sort ranges seen on approach and at rest.
            if(waitingHints[0].key!=freshMaskKey)waitingHints[1]=waitingHints[0];
            waitingHints[0]={freshMaskKey,{originalExtent.x1-originalExtent.x0,originalExtent.y1-originalExtent.y0,
                                          region.area,probe.level}};
        }
        candidate.outcome=fast.glassBounds?"glass_gpu_submitted":"composited";
        performance.frame().selectedKey=freshMaskKey;
        frameComposited=true;++replacements;++totals.replacementDraws;
        waitingDrawFrame=frameSerial;
        ++gates["waiting_glass_composited"];
        return S_OK;
    }
    // A rejected replacement never revoked the pinned identity. Commit only now,
    // after the new candidate's original full validation and composite succeeded.
    if(returnToMain){
        legacyPreferred=false;legacyMisses=0;frameLegacySelected=false;
        cacheValid=false;cachedMask.clear();clear_proven_identities();zoomReturn.clear();
        ++gates["zoom_return_composited"];
    }
    if(layerRetry){
        clear_proven_identities();
        newProbeBudget.layers={};
        ++gates["earlier_layer_current_composite"];
    }
    if(sceneLodReplacement&&++gates["lens_scene_lod_reproved"]==1)report_mode("lens_scene_lod_reproved");
    if(wholeLegacy||legacyRows){cachedMask.clear();cacheValid=false;}
    if(replacementCandidate||(adsPending&&!adsPendingRows))clear_active_lock();
    if(follow){++performance.frame().diagnostic.liveComposites;if(seedFollow)++diag.seedCompositeSubmissions;}
    else if(physicalPane)hold_ads_lock(freshMaskKey,!record.legacyK1,&material,originalClipDepth,proofRequiresMarker);
    else if(!liveFollowBlocked&&record.legacyK1&&((fast.eligible&&useCache)||wholeLegacy||legacyRows)&&liveCaptured&&!exitingTail){hold_ads_lock(freshMaskKey);if(adsLock.active)++performance.frame().diagnostic.lockAcquires;}
    else if(!liveFollowBlocked&&!record.legacyK1&&seedProofEligible&&!exitingTail){hold_ads_lock(freshMaskKey,true,&material,originalClipDepth,proofRequiresMarker);if(adsLock.active)++diag.lockAcquires;}
    if(pairedDraw){
        pairedFrame=frameSerial;pairedTick=GetTickCount();pairedZoom=probe.zoom;pairedLevel=probe.level;
    }
    if(currentRowsCertified)diag.actualMaskDivisor=initialResult.actualDivisor;
    if(currentRowsCertified||liveAperture||(liveCaptured&&fast.eligible)){currentLiveMask=true;currentLiveFrame=frameSerial;}
    if(markedCandidate){selectedMarked=true;selectedMarkedKey=freshMaskKey;++diag.markerSelected;diag.markerReason="current_proof_composite_succeeded";}
    if(scopedMcx){diag.mcxSelectedRole=unsigned(mcxRole);diag.mcxSelectionReason="role_current_proof_composited";}
    if((scopedMcx||wholeMainGlass)&&!follow)mcxCoverageCadence.mark(frameSerial); // Successful full current proof, not a cached-mask lease.
    adsClipOnly=false;adsPending=false;adsPendingRows=false;acceptedEver=true;searchTimedOut=false;
    if(adsLock.active&&adsLock.key==freshMaskKey){
        adsLock.presented(probe.level,probe.nativeCurrent,probe.nativeTarget);
        remember_proven_identity(legacyRows);
    }
    // Keep the recovered, historically successful layer. A prior edge miss
    // must not promote its unproven neighbour after the camera has settled.
    if(ordinaryLens&&!follow&&!reuseMask&&historicalMatch&&newProbeBudget.last.poseRetry)
        newProbeBudget.layers={};
    if(!record.legacyK1)newProbeBudget.accepted(probeKey);
    // The active registry already retains successful sorted LODs. Do not
    // evict the K1 mesh witness when four or more sorted ranges rotate.
    if(!exitingTail&&!fast.reacquired&&!geometryOnly){
        remember_historical_hint(freshMaskKey,!record.legacyK1,material,proofRequiresMarker);
        if(record.legacyK1&&(!liveAperture||wholeLegacy||legacyRows)&&!reuseMask){
            const int slot=historicalHints.find(freshMaskKey);
            if(slot>=0){
                historicalK1Footprint[slot]=originalExtent;
                if(mainK1&&applyZoom&&liveCaptured&&fast.eligible&&!trackLegacy&&!searchWindow){
                    centeredK1[slot]={originalExtent.x1-originalExtent.x0,originalExtent.y1-originalExtent.y0,
                        region.area,probe.level};
                }
            }
        }
    }
    if(learningReceipt&&effect_scalar(29,learningReceipt)==1)++diag.qualificationLearned;
    if(record.legacyK1&&!exitingTail){
        legacyPreferred=true;legacyOwner=freshOwner;frameLegacySelected=true;legacyMisses=0;
        if(mode==LensMode::Normal&&applyZoom&&!wantsPost&&!physicalPane&&!markedCandidate&&!exitingTail&&
           !timeoutRecovery&&adsLock.active&&!adsLockNew&&adsLock.key==freshMaskKey)
            zoomReturn.observe(freshMaskKey,probe.level,probe.nativeCurrent,probe.nativeTarget);
        else zoomReturn.clear();
    }else zoomReturn.clear();
    if(!exitingTail&&(seedFollow||currentRowsCertified)&&adsLock.active&&adsLock.key==freshMaskKey){
        seedRuns.commit(freshMaskKey);
        if(((record.legacyK1&&seedFollow)||ordinaryLens)&&seedRuns.committedKey==freshMaskKey)
            seedRuns.sortHints[seedRuns.committedSlot]={freshMaskKey,frameSerial};
    }
    if(!follow&&(currentRowsCertified||(record.legacyK1&&liveCaptured&&!liveAperture&&!reuseMask))&&
       adsLock.active&&adsLock.key==freshMaskKey){
        auto history=readXm4Sort();
        if(history.scope.geometry){history.footprint=originalExtent;xm4SortHistory=history;}
        if((xm4SortReproved||(record.legacyK1&&xm4Alternate))&&
           ++gates["xm4_thermal_sort_current_reproved"]==1)
            report_mode("xm4_thermal_sort_current_reproved");
    }
    candidate.outcome="composited";
    frameComposited=true;++replacements;
    if(settings.thermal)diag.thermal.compositeSubmitted=true;
    if(colorTargetReplacement&&++gates["lens_color_target_current_reproved"]==1)report_mode("lens_color_target_current_reproved");
    performance.frame().selectedKey=freshMaskKey;
    if(useCache&&!follow&&!exitingTail){cacheValid=true;cacheProofRequiresMarker=proofRequiresMarker;cacheKey=freshMaskKey;cacheOwner=freshOwner;if(!reuseMask){cacheFrame=frameSerial;cachedOriginalExtent=originalExtent;}}++totals.replacementDraws;
    if(settings.enemyHighlight)diag.thermal.highlightSubmitted=true;
    if(reports++<3)report_mode(thermalWithoutHeat?"thermal_palette_composited_without_world_heat":
        settings.thermal?(applyZoom?"world_heat_and_magnification_composited_inside_lens":"world_soldier_heat_composited_inside_lens"):
        settings.enemyHighlight?"world_enemy_highlight_composited_inside_lens":
        mode==LensMode::Force?"Force_local_composite_native_FOV_requested":"Normal_paired_composite_before_native_lens_draw");
    return S_OK;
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
    if(nativeFinalOutput&&!saved)++heat.unprotectedFinalDraws;
    const auto frame=frameSerial;
    const HRESULT hr=real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);
    if(saved&&SUCCEEDED(hr)){
        const unsigned restores=heat.finalTargetRestores;
        restore_thermal_post_color(frame,finalOutput?bound.p:nullptr);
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
    auto& wrapperDiag=performance.frame().diagnostic;wrapperDiag.sampled=(frameSerial%64u)==0;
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
    if(materialMatched&&!worldBoundarySeen&&(!worldHeatAdsKnown||worldHeatAds)&&
       world_mask_available()&&mode!=LensMode::Off&&!replacing&&gameSceneBegun&&auxiliaryNative&&
       (worldHeatAdsKnown||(r6bridge::WorldThermalSupported()&&world_heat_requested()))){
        const char* wornRejection=nullptr;
        const auto heat=r6bridge::ClassifyWorldDraw(token,worldEnemyTeam,
            worldMaskEffect==bf2oe_lens_effect::Thermal,wornRejection);
        if(wornRejection&&++gates[wornRejection]==1)report_mode(wornRejection);
        if(heat!=r6bridge::HeatSource::None){
            const bool wornKit=heat==r6bridge::HeatSource::WornGear;
            const bool vehicleDraw=heat==r6bridge::HeatSource::Vehicle;
            if(wornKit)++wrapperDiag.thermal.wornSeen;
            using bf2oe_world_heat::Source;
            const Source source=wornKit?Source::WornGear:vehicleDraw?Source::Vehicle:Source::Soldier;
            const auto queued=worldHeat.record(auxiliary,{type,base,minimum,vertices,first,primitives},source);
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
            if(vehicleDraw&&queued.hr==S_OK)++wrapperDiag.thermal.vehicleQueued;
            if(wornKit){
                if(queued.hr==S_OK){
                    ++wrapperDiag.thermal.wornQueued;
                }else if(++gates["world_worn_kit_heat_not_queued"]==1){
                    char stage[108];_snprintf_s(stage,sizeof(stage),_TRUNCATE,"world_worn_kit_heat_not_queued reason=%s",queued.stage);
                    report_mode(stage,queued.hr);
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
            markedProbeRead?&markedProbe:nullptr,mode==LensMode::Off?"mode_off":frameComposited?"one_region_already_composited":searchTimedOut?"initial_search_timed_out":"not_evaluated",markerSnapshot,&markerContext,near_view_check(nearViewActive));
        if(manualCapture.restore_failed()){captureDisabled=true;mode=LensMode::Off;clear_effect();clear_gpu();gate("F7_capture_restore_failed",E_FAIL);}
    }
    masked_zoom::Replay prepared;bool composedThisDraw=false;
    const auto compositeAttemptsBefore=wrapperDiag.lastComposite.attempts;
    if(mode!=LensMode::Off&&!replacing&&type==D3DPT_TRIANGLELIST&&primitives&&vertices&&
       ((configuredEffects&bf2oe_lens_effect::Magnification)||reticleScopeInstalled||
        (world_mask_available()&&gameSceneBegun&&auxiliaryNative))){
        try{composedThisDraw=try_lens({type,base,minimum,vertices,first,primitives},configuredPreserveLensDetails?nullptr:&prepared,material,materialMatched?&token:nullptr,!hasMaterialScope)==S_OK;}
        catch(...){replacing=false;mode=LensMode::Off;captureDisabled=true;clear_effect();gate("effect_exception_original_draw_attempted",E_FAIL);clear_gpu();}
    }
    const auto compositeAttempt=!replacing&&wrapperDiag.lastComposite.attempts!=compositeAttemptsBefore?
        wrapperDiag.lastComposite.attempts:0u;
    const auto compositeInterval=frameSerial;
    unsigned motionSubset=0,motionSlots=0;
    const bool motionDraw=!replacing&&materialMatched&&auxiliaryNative&&motionSchedule.drawCandidate()&&
        r6bridge::ScheduleHandDraw(token,motionSchedule.actor(),motionSchedule.mesh(),motionSchedule.palette(),motionSubset,motionSlots)&&
        motionSchedule.mainTarget(auxiliary);
    const auto motionDrawQpc=motionDraw?bf2oe_motion_schedule::clock():0;
    // Exactly one unchanged native lens draw through the original proxy chain:
    // keep its depth replay/addon events and all unselected lens components.
    wrapperTiming.stop(); // Inclusive prefix; excludes mutex wait and native DIP.
    ++totals.nativeDraws;const HRESULT hr=[&](){if(composedThisDraw){bf2oe_perf::Timer timing(performance.frame(),bf2oe_perf::SelectedNativeDraw);return real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);}return real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);}();
    if(motionDraw&&frameSerial==compositeInterval)motionSchedule.nativeDraw(motionSubset,motionSlots,motionDrawQpc,hr);
    // Also retain failure returns, but do not overwrite a newer attempt if the
    // original/addon chain reenters this wrapper or ends the Present interval.
    wrapperDiag.lastComposite.native_returned(compositeAttempt,compositeInterval,uint32_t(hr));
    if(recordedWorldHeat&&FAILED(hr))worldHeat.discard_frame();
    if(FAILED(hr)&&composedThisDraw){thermalPostReplay.clear();clear_ads_lock();clear_effect();gate("native_lens_draw_failed_after_composite",hr);}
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
HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type,UINT first,UINT primitives){
    if(reticleScopeInstalled&&bf2oe_hud_reticle::current()){
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if(mode!=LensMode::Off&&gameSceneBegun&&!replacing&&type==D3DPT_TRIANGLELIST){
            bf2oe_fov_probe::Sample owner{};
            auto& hud=performance.frame().diagnostic;
            ++hud.hudScoped;
            if(!reticleClip.valid||reticleClip.frame!=frameSerial){
                ++hud.hudNoMask;
                return real->DrawPrimitive(type,first,primitives);
            }
            if(!fov_query(owner)||!owner.ads||owner.level!=reticleClip.level||
               owner.player!=reticleClip.key[0]||owner.actor!=reticleClip.key[1]||
               owner.weapon!=reticleClip.key[2]||owner.zoom!=reticleClip.key[3]||
               ads_reticle_sight(owner)!=reticleClip.sight){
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
    if(mode==LensMode::Off||!gameSceneBegun||replacing||!auxiliaryNative||worldBoundarySeen||
       !worldHeat.pending()||!world_heat_requested()||worldMaskEffect!=bf2oe_lens_effect::Thermal)
        return real->DrawPrimitive(type,first,primitives);
    coverage::Ref<IDirect3DPixelShader9> shader;
    coverage::Ref<IDirect3DBaseTexture9> texture;
    bf2oe_shader_sampler::Resolution sampler{};
    if(SUCCEEDED(auxiliary->GetPixelShader(shader.out()))&&shader.p){
        try{sampler=staticFacts.marker_pixel_shader(shader.p,frameSerial,GetTickCount()).diffuseSampler;}
        catch(const std::bad_alloc&){}
    }
    const bool current=sampler.reason==bf2oe_shader_sampler::Reason::Resolved&&sampler.slot<16&&
        SUCCEEDED(auxiliary->GetTexture(sampler.slot,texture.out()))&&reinterpret_cast<uintptr_t>(texture.p)==flame;
    if(!current&&++gates["world_flame_diffuse_binding_rejected"]==1)
        report_mode("world_flame_diffuse_binding_rejected");
    const auto worldFrame=frameSerial;
    const HRESULT hr=real->DrawPrimitive(type,first,primitives);
    if(!current||FAILED(hr)||worldFrame!=frameSerial||mode==LensMode::Off||worldBoundarySeen)return hr;
    coverage::Ref<IDirect3DBaseTexture9> after;
    coverage::Ref<IDirect3DPixelShader9> afterShader;
    if(FAILED(auxiliary->GetTexture(sampler.slot,after.out()))||after.p!=texture.p||
       FAILED(auxiliary->GetPixelShader(afterShader.out()))||afterShader.p!=shader.p)return hr;
    replacing=true;
    const auto result=worldHeat.paint_fire(auxiliary,type,first,primitives);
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
    MotionPresentScope motion(*owner,real);
    owner->finish_frame();owner->tick();coverage::Ref<IDirect3DSurface9> back;
    if(SUCCEEDED(real->GetBackBuffer(0,D3DBACKBUFFER_TYPE_MONO,back.out())))owner->draw_marker(back.p);
    const auto began=bf2oe_perf::clock();const HRESULT hr=real->Present(source,destination,window,region,flags);
    owner->performance.present_return(bf2oe_perf::clock()-began);motion.after(hr);return hr;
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
        if(!settings||(settings->size!=legacySettingsSize&&settings->size!=regionSettingsSize&&
           settings->size!=effectsSettingsSize&&settings->size!=sizeof(*settings))||settings->enabled>1||
           !std::isfinite(settings->ratio)||settings->ratio<1.1f||settings->ratio>4.f||
           !std::isfinite(settings->minimumMagnification)||settings->minimumMagnification<1.f||settings->minimumMagnification>8.f||
           settings->preserveLensDetails>1||settings->profileAK!=1||!main||!settings->adsActive||!settings->readFov||!settings->effectControl){SetLastError(ERROR_INVALID_PARAMETER);return FALSE;}
        const std::int32_t regionScalePercent=settings->size>=regionSettingsSize?settings->regionScalePercent:0;
        const bool hasEffects=settings->size>=effectsSettingsSize;
        const DWORD effects=hasEffects?settings->effectFlags:
            (settings->enabled?bf2oe_lens_effect::Magnification:0u);
        const auto swimRead=settings->size==sizeof(*settings)?settings->readSwimScene:nullptr;
        if(regionScalePercent < -50 || regionScalePercent > 50 || (effects&~bf2oe_lens_effect::ComponentFlags) ||
           (settings->enabled!=(effects!=0||swimRead))){SetLastError(ERROR_INVALID_PARAMETER);return FALSE;}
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
        attachedRenderer=rendererModule;configuredRatio=settings->ratio;configuredMinimum=settings->minimumMagnification;configuredPreserveLensDetails=settings->preserveLensDetails;configuredRegionScalePercent=regionScalePercent;configuredEffects=effects;configuredWeaponEffects=hasEffects;
        adsActiveCallback.store(settings->adsActive);fovReadCallback.store(settings->readFov);effectControlCallback.store(settings->effectControl);installationError=ERROR_SUCCESS;
        if(thermal_available()){
            configuredThermalStyle=bf2oe_lens_thermal::decode(effect_scalar(bf2oe_lens_thermal::Request));
            configuredThermalEnemyOnly=effect_scalar(bf2oe_lens_effect::ThermalEnemyOnlyRequest)==1u;
        }
        if(effects){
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
        if(okay&&(effects&bf2oe_lens_effect::AdsReticleClip)){
            reticleScopeInstalled=bf2oe_hud_reticle::install(GetModuleHandleW(nullptr),rendererModule,&ads_reticle_active);
            report(reticleScopeInstalled?"ads_reticle_scope_installed":"ads_reticle_scope_unavailable");
        }
        // World thermal's original-site matcher also reads this boundary.
        // Install the separate swim stage only after the material hooks above.
        if(okay&&swimRead){
            const bool swimInstalled=bf2oe_swim_boundary::install(rendererModule);
            if(swimInstalled)swimSceneCallback.store(swimRead);
            report(swimInstalled?"swim_postprocess_prehud_installed":"swim_postprocess_prehud_unavailable");
        }
        installationComplete=okay;report(okay?"renderer_imports_attached_N13_Off_F9_Normal_F8_Force":"renderer_import_install_incomplete_module_must_remain_loaded",okay?S_OK:HRESULT_FROM_WIN32(installationError));SetLastError(okay?ERROR_SUCCESS:installationError);return okay;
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
