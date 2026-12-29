#include "R6BridgeX86.h"
#include "model_optic_limits.hpp"
#include "R6MaterialRead.h"
#include "world_thermal_layout.hpp"
#include "world_flame_layout.hpp"
#include <intrin.h>
#include <atomic>

namespace r6bridge {
static Identity identity_ = {};
static OriginalDip adapter_ = 0;
static __declspec(thread) ThreadScopes scopes_;
static __declspec(thread) uint64_t frame_ = 0;
static std::atomic<uint64_t> lifecycle_{1};
static __declspec(thread) uint64_t seenLifecycle_ = 0;
static uintptr_t thermalRenderer_, thermalGame_;
static bool thermalWornKit_;
static bool thermalVehicle_;
static bool thermalVehicleOccupant_;
static __declspec(thread) bool worldClear_;
static uintptr_t thermalPostRenderer_;
static bool thermalPostInstalled_;
static __declspec(thread) uint32_t thermalPost_;
static uintptr_t thermalFinalRenderer_;
static bool thermalFinalInstalled_;
static __declspec(thread) bool thermalFinal_;
static uintptr_t thermalTinnitusRenderer_;
static bool thermalTinnitusInstalled_;
static __declspec(thread) bool thermalTinnitus_;
static uintptr_t flameRenderer_;
struct FlameScope {uintptr_t texture; UINT type, first, count; uint64_t epoch;};
static __declspec(thread) FlameScope flameScope_;
static void ObserveLifecycle() {
    const uint64_t current=lifecycle_.load();
    if(current!=seenLifecycle_){scopes_.Invalidate();seenLifecycle_=current;}
}

void ConfigureForOwnedAdapter(const Identity& identity, OriginalDip adapter) {
    identity_ = identity; adapter_ = adapter;
}
void BeginFrame(uint64_t frame) {
    frame_ = frame; scopes_.NewFrame(GetCurrentThreadId(), frame);
}
void Invalidate() { scopes_.Invalidate(); }
void InvalidateAll() { lifecycle_.fetch_add(1); }
bool Current(Token& out) { ObserveLifecycle();return scopes_.Current(GetCurrentThreadId(), frame_, out); }
bool Consume(const Token& token, const DipTuple& tuple, DrawRole role, MaterialSnapshot& out) {
    ObserveLifecycle();
    return scopes_.Consume(token, GetCurrentThreadId(), frame_, tuple, role, out);
}
bool ConsumedCurrent(const Token& token) {
    ObserveLifecycle();return scopes_.ConsumedCurrent(token,GetCurrentThreadId(),frame_);
}
void ConfigureWorldThermal(uintptr_t renderer, uintptr_t game, bool wornKit) {
    thermalRenderer_ = renderer;
    thermalGame_ = game;
    thermalWornKit_ = renderer&&game&&wornKit;
    thermalVehicle_ = bf2oe_world_thermal_layout::vehicle_matches(
        reinterpret_cast<HMODULE>(renderer),reinterpret_cast<HMODULE>(game));
    thermalVehicleOccupant_ = thermalVehicle_&&bf2oe_world_thermal_layout::vehicle_occupant_matches(
        reinterpret_cast<HMODULE>(game));
}
bool WorldThermalSupported() { return thermalRenderer_ && thermalGame_; }
bool WorldWornKitSupported() { return thermalWornKit_; }
bool WorldVehicleSupported() { return thermalVehicle_; }
void BindThermalPostRenderer(uintptr_t renderer,bool installed) {
    thermalPostRenderer_=renderer;
    thermalPostInstalled_=installed;
}
bool ThermalPostSupported() { return thermalPostInstalled_; }
bool InThermalPost() { return thermalPost_!=0; }
uint32_t ThermalPostEffects() { return thermalPost_; }
void BindThermalFinalOutputRenderer(uintptr_t renderer,bool installed) {
    thermalFinalRenderer_=renderer;
    thermalFinalInstalled_=installed;
}
bool InThermalFinalOutput() { return thermalPost_&&thermalFinal_; }
void BindThermalTinnitusRenderer(uintptr_t renderer,bool installed) {
    thermalTinnitusRenderer_=renderer;
    thermalTinnitusInstalled_=installed;
}
bool InThermalTinnitusOutput() { return (thermalPost_&PostTinnitus)&&thermalTinnitus_; }
void ConfigureWorldFlame(uintptr_t renderer) { flameRenderer_=renderer; }
bool WorldFlameSupported() { return flameRenderer_!=0; }
uintptr_t WorldFlameTexture(uint32_t type,UINT first,UINT count) {
    const auto& s=flameScope_;
    return flameRenderer_&&s.texture&&s.type==type&&s.first==first&&s.count==count&&
           s.epoch==lifecycle_.load()?s.texture:0;
}
static uintptr_t worldClearHelper_;
void BindWorldDepthClear(uintptr_t helperAddress) { worldClearHelper_=helperAddress; }
bool WorldDepthClearSupported() { return worldClearHelper_!=0; }
bool InWorldDepthClear() { return worldClear_; }

// One-time witness for an existing successful draw. Record the displayed
// LOD, not the requested zoom level. Missing evidence leaves the old lock alone.
bool DisplayedOpticLod(const Token& token,uintptr_t weapon,uintptr_t& instance,uintptr_t& meshTemplate,unsigned& lod,bf2oe_model::Attachment* attachment){
    ObserveLifecycle();
    instance=meshTemplate=lod=0;
    if(attachment)*attachment={};
    bf2oe_model::Attachment chain{};
    uintptr_t g=0,r=0;
    if(!weapon||!(identity_.boundExactR6||identity_.boundExactA8)||!identity_.rendererBase||
       !scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,g,r))return false;
    __try {
        auto m=*reinterpret_cast<const uintptr_t*>(weapon+0x38);
        const auto parameters=*reinterpret_cast<const uintptr_t*>(r+0x118);
        uintptr_t owner=weapon;
        if(!m||m>UINTPTR_MAX-0x2acu)return false;
        if(parameters!=m+0x34){
            // Opt-in for attached sights only. Require both object
            // links and the B420 parent, never just a shared material/slot.
            if(!attachment||parameters<0x34||parameters-0x34>UINTPTR_MAX-0x2acu||
               *reinterpret_cast<const uintptr_t*>(m)!=identity_.rendererBase+0x21b350||
               *reinterpret_cast<const uintptr_t*>(m+0x2ac)!=weapon)return false;
            m=parameters-0x34;
            if(!m||*reinterpret_cast<const uintptr_t*>(m)!=identity_.rendererBase+0x21b350)return false;
            owner=*reinterpret_cast<const uintptr_t*>(m+0x2ac);
            if(owner==weapon||!chain.read(owner,weapon)||
               *reinterpret_cast<const uintptr_t*>(owner+0x38)!=m)return false;
        }
        if(*reinterpret_cast<const uintptr_t*>(m)!=identity_.rendererBase+0x21b350||
           *reinterpret_cast<const uintptr_t*>(m+0x2ac)!=owner||
           *reinterpret_cast<const unsigned*>(m+0x28c)||
           *reinterpret_cast<const uintptr_t*>(r)!=g||
           *reinterpret_cast<const uintptr_t*>(g)!=identity_.rendererBase+0x21a6cc)return false;
        const auto def=*reinterpret_cast<const uintptr_t*>(m+0x258);
        const auto index=*reinterpret_cast<const unsigned*>(m+0x290);
        if(!def||index>=8||*reinterpret_cast<const uintptr_t*>(g+8)!=def)return false;
        const auto group=*reinterpret_cast<const uintptr_t*>(def+0xd0);
        if(!group)return false;
        const auto begin=*reinterpret_cast<const uintptr_t*>(group+4);
        const auto end=*reinterpret_cast<const uintptr_t*>(group+8);
        const auto list=begin+index*16;
        if(!begin||end<begin||end-begin<16*(index+1)||
           *reinterpret_cast<const uintptr_t*>(m+0x288)!=list)return false;
        const auto first=*reinterpret_cast<const uintptr_t*>(list+4);
        const auto last=*reinterpret_cast<const uintptr_t*>(list+8);
        if(!first||last<=first||last-first>128*4||(last-first)%4)return false;
        for(auto ptr=first;ptr<last;ptr+=4)if(*reinterpret_cast<const uintptr_t*>(ptr)==g){
            if(!scopes_.ConsumedCurrent(token,GetCurrentThreadId(),frame_))return false;
            if(attachment)*attachment=chain;
            instance=m;meshTemplate=def;lod=index;return true;
        }
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
                 EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
    return false;
}

// A template can own several similar transparent parts. Compare the actual
// consumed material record to this exact LOD slot, including alpha sort offset.
bool MatchesOpticSegment(const Token& token,uintptr_t instance,uintptr_t meshTemplate,unsigned lod,unsigned slot,
                         unsigned base,unsigned vertices,unsigned primitives,unsigned first,bool solid){
    ObserveLifecycle();
    uintptr_t g=0,r=0;
    if(!instance||instance>UINTPTR_MAX-0x2acu||!meshTemplate||lod>=8||slot>=128||
       !(identity_.boundExactR6||identity_.boundExactA8)||!identity_.rendererBase||
       !scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,g,r))return false;
    __try {
        // BundledMesh queue entries bind &instance->m_parameters. Siblings
        // share a template, material, stream and draw dimensions, not this address.
        if(*reinterpret_cast<const uintptr_t*>(r+0x118)!=instance+0x34||
           *reinterpret_cast<const uintptr_t*>(instance)!=identity_.rendererBase+0x21b350||
           *reinterpret_cast<const uintptr_t*>(instance+0x258)!=meshTemplate||
           *reinterpret_cast<const unsigned*>(instance+0x28c)||
           *reinterpret_cast<const unsigned*>(instance+0x290)!=lod)return false;
        const auto* root=reinterpret_cast<const BYTE*>(meshTemplate);
        const auto group=*reinterpret_cast<const uintptr_t*>(root+0xd0);
        if(!group||*reinterpret_cast<const uintptr_t*>(r)!=g||
           *reinterpret_cast<const uintptr_t*>(g)!=identity_.rendererBase+0x21a6cc||
           *reinterpret_cast<const uintptr_t*>(g+8)!=meshTemplate)return false;
        const auto lods=*reinterpret_cast<const uintptr_t*>(group+4);
        const auto end=*reinterpret_cast<const uintptr_t*>(group+8);
        if(!lods||end<lods||end-lods<16*(lod+1)||
           *reinterpret_cast<const uintptr_t*>(instance+0x288)!=lods+lod*16)return false;
        const auto table=*reinterpret_cast<const uintptr_t*>(lods+lod*16+4);
        const auto last=*reinterpret_cast<const uintptr_t*>(lods+lod*16+8);
        if(!table||last<table||last-table<4*(slot+1)||
           *reinterpret_cast<const uintptr_t*>(table+slot*4)!=g)return false;
        const auto start=*reinterpret_cast<const unsigned*>(g+0x168);
        const auto offset=*reinterpret_cast<const unsigned*>(r+0x114);
        return *reinterpret_cast<const unsigned*>(g+0x160)==(solid?0u:1u)&&
            *reinterpret_cast<const unsigned*>(g+0x164)==base&&
            *reinterpret_cast<const unsigned*>(g+0x170)==vertices&&
            *reinterpret_cast<const unsigned*>(g+0x16c)==primitives&&
            first>=start&&offset==first-start&&primitives&&
            (solid?(offset==0&&primitives<=100000):(vertices<=bf2oe_model::denseVertices&&primitives<=bf2oe_model::denseFaces&&offset%(3*primitives)==0))&&
            first<=UINT32_MAX-3*primitives&&
            first+3*primitives<=*reinterpret_cast<const unsigned*>(root+0xb8)&&
            scopes_.ConsumedCurrent(token,GetCurrentThreadId(),frame_);
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
                 EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
}

bool ScheduleHandDraw(const Token& token,uintptr_t actor,uintptr_t mesh,uintptr_t palette,
                      unsigned& subset,unsigned& tableSlots) {
    if(!actor||!mesh||!palette||!identity_.rendererBase)return false;
    uintptr_t geometry=0,record=0;
    if(!scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,geometry,record))return false;
    __try {
        if(*reinterpret_cast<const uintptr_t*>(record)!=geometry||
           *reinterpret_cast<const uintptr_t*>(record+0x118)!=mesh+0x360||
           *reinterpret_cast<const uintptr_t*>(mesh)!=identity_.rendererBase+bf2oe_world_thermal_layout::SkinnedVtable||
           *reinterpret_cast<const uintptr_t*>(mesh+0x330)!=actor||
           *reinterpret_cast<const uintptr_t*>(actor+0x38)!=mesh||
           *reinterpret_cast<const uintptr_t*>(mesh+0x174)!=palette||
           *reinterpret_cast<const uint32_t*>(mesh+0x178)!=70)return false;
        const float fov=*reinterpret_cast<const float*>(mesh+0x340);
        if(!(fov>0.f&&fov<3.2f))return false;
        const auto table=*reinterpret_cast<const uintptr_t*>(record+0x4c);
        const auto count=*reinterpret_cast<const unsigned*>(record+0x50);
        if(count<1||count>26)return false;
        for(unsigned i=0;i<4;++i)if(table==mesh+0x180+i*0x68&&
            count==*reinterpret_cast<const unsigned*>(mesh+0x320+4*i)){
            subset=i;tableSlots=count;return true;
        }
        return false;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
                 EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return false;}
}

// Called only with a proved actor and native occupant proxy under a guarded read.
static bool enemy_controller(uintptr_t actor,uintptr_t proxy,unsigned localTeam) {
    using namespace bf2oe_world_thermal_layout;
    if((localTeam!=1&&localTeam!=2)||!proxy||
       (*reinterpret_cast<const uint32_t*>(actor+4)&0x20u))return false;
    const auto player=*reinterpret_cast<const uintptr_t*>(proxy+4);
    if(!player||*reinterpret_cast<const uintptr_t*>(player)!=thermalGame_+PlayerVtable||
       *reinterpret_cast<const uintptr_t*>(thermalGame_+PlayerVtable+0xe4)!=thermalGame_+PlayerTeamGetter||
       !*reinterpret_cast<const uint8_t*>(player+0xd5))return false;
    const auto controlled=*reinterpret_cast<const uintptr_t*>(player+0x80);
    return controlled&&*reinterpret_cast<const uintptr_t*>(controlled+4)==actor&&
        *reinterpret_cast<const uint32_t*>(player+0xd8)==3u-localTeam;
}

static bool enemy_soldier(uintptr_t actor,unsigned localTeam) {
    return *reinterpret_cast<const uintptr_t*>(actor)==thermalGame_+bf2oe_world_thermal_layout::SoldierInstanceVtable&&
        enemy_controller(actor,*reinterpret_cast<const uintptr_t*>(actor+0x168),localTeam);
}

// Read only while the current draw owns the actor. Match the same B420
// Armor component and HP field as SwimRuntime::breathLivingArmor.
static void soldier_sample(uintptr_t actor,bf2oe_world_heat::SoldierSample* sample) {
    if(!sample)return;
    __try {
        if(*reinterpret_cast<const uintptr_t*>(actor)!=thermalGame_+bf2oe_world_thermal_layout::SoldierInstanceVtable)return;
        const auto armor=*reinterpret_cast<const uintptr_t*>(actor+0x3c);
        if(!armor||*reinterpret_cast<const uintptr_t*>(armor)!=thermalGame_+0x50b570||
           *reinterpret_cast<const uintptr_t*>(armor+0xc)!=actor)return;
        const float hp=*reinterpret_cast<const float*>(armor+0x10);
        if(hp>0.f||hp<=0.f)*sample={actor,*reinterpret_cast<const uint32_t*>(actor+0x10),hp<=0.f};
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {}
}

// A downed actor can lose its player proxy before the model leaves the
// scene. Only the cooling table can authorize this case, from a recent live
// sample of this same actor/serial and local team. Never admit a new live
// target this way, or override a conflicting current team.
static bool soldier_source(uintptr_t actor,unsigned localTeam,bf2oe_world_heat::SoldierSample* sample) {
    soldier_sample(actor,sample);
    if(!localTeam||enemy_soldier(actor,localTeam))return true;
    if(!sample||!sample->down||localTeam>2||(*reinterpret_cast<const uint32_t*>(actor+4)&0x20u))return false;
    const auto proxy=*reinterpret_cast<const uintptr_t*>(actor+0x168);
    const auto player=proxy?*reinterpret_cast<const uintptr_t*>(proxy+4):0;
    return !player||(*reinterpret_cast<const uintptr_t*>(player)==thermalGame_+bf2oe_world_thermal_layout::PlayerVtable&&
        *reinterpret_cast<const uint32_t*>(player+0xd8)==3u-localTeam);
}

static bool world_soldier(uintptr_t parameters,bool* wornKit,const char** wornRejection,unsigned localTeam,
                          bf2oe_world_heat::SoldierSample* sample) {
    __try {
        if (parameters<=0x360) return false;
        const auto mesh=parameters-0x360;
        if (*reinterpret_cast<const uintptr_t*>(mesh)!=thermalRenderer_+bf2oe_world_thermal_layout::SkinnedVtable) return false;
        const bool worldView=*reinterpret_cast<const uint32_t*>(mesh+0x340)==0xbf800000u;
        const auto owner=*reinterpret_cast<const uintptr_t*>(mesh+0x330);
        if (!owner) return false;
        const auto objectTemplate=*reinterpret_cast<const uintptr_t*>(owner+0x14);
        if (!objectTemplate) return false;
        using namespace bf2oe_world_thermal_layout;
        const auto templateKind=*reinterpret_cast<const uintptr_t*>(objectTemplate);
        if (templateKind==thermalGame_+SoldierTemplateVtable) {
            return worldView&&soldier_source(owner,localTeam,sample);
        }
        if (!thermalWornKit_ || *reinterpret_cast<const uintptr_t*>(owner)!=thermalGame_+KitInstanceVtable) return false;
        // Stock tests the template's native type getter. Match its executable
        // entry rather than invoking a virtual on the borrowed owner.
        if(!templateKind||*reinterpret_cast<const uintptr_t*>(templateKind+0x10)!=thermalGame_+KitTemplateTypeGetter){
            if(wornRejection)*wornRejection="world_worn_kit_template_mismatch";
            return false;
        }
        if(!worldView){if(wornRejection)*wornRejection="world_worn_kit_not_world_view";return false;}
        if(*reinterpret_cast<const uintptr_t*>(owner+0x38)!=mesh){
            if(wornRejection)*wornRejection="world_worn_kit_geometry_mismatch";
            return false;
        }
        // A held item can also have a Soldier parent. Only the reciprocal
        // relationship with the Soldier's current Kit marks its worn geometry.
        const auto parent=*reinterpret_cast<const uintptr_t*>(owner+0x28);
        if (!parent || *reinterpret_cast<const uintptr_t*>(parent)!=thermalGame_+SoldierInstanceVtable ||
            *reinterpret_cast<const uintptr_t*>(parent+0x1f0)!=owner){
            if(wornRejection)*wornRejection="world_worn_kit_not_current";
            return false;
        }
        if(!soldier_source(parent,localTeam,sample))return false;
        if (wornKit) *wornKit=true;
        return true;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

static bool world_vehicle(uintptr_t parameters,unsigned localTeam) {
    if (!thermalVehicle_||(localTeam&&!thermalVehicleOccupant_)) return false;
    using namespace bf2oe_world_thermal_layout;
    __try {
        if (parameters<=0x34) return false;
        const auto mesh=parameters-0x34;
        if (*reinterpret_cast<const uintptr_t*>(mesh)!=thermalRenderer_+BundledVtable||
            *reinterpret_cast<const uint32_t*>(mesh+0x268)!=0xbf800000u) return false;
        auto object=*reinterpret_cast<const uintptr_t*>(mesh+0x2ac);
        if (!object||*reinterpret_cast<const uintptr_t*>(object+0x38)!=mesh) return false;

        // Follow only native PCO links. A turret can have a PCO parent; a
        // Soldier, weapon, or generic attachment cannot qualify this route.
        for (unsigned level=0;level<8;++level) {
            if (*reinterpret_cast<const uintptr_t*>(object)!=thermalGame_+PcoInstanceVtable) return false;
            const auto objectTemplate=*reinterpret_cast<const uintptr_t*>(object+0x14);
            if (!objectTemplate||*reinterpret_cast<const uintptr_t*>(objectTemplate)!=thermalGame_+PcoTemplateVtable)
                return false;
            const auto parent=*reinterpret_cast<const uintptr_t*>(object+0x28);
            if(parent){object=parent;continue;}

            // The root's stock hasMobilePhysics field and registered native
            // entry points separate mobile vehicles from stationary mounts.
            const auto begin=*reinterpret_cast<const uintptr_t*>(object+0x20c);
            const auto end=*reinterpret_cast<const uintptr_t*>(object+0x210);
            const bool mobile=(*reinterpret_cast<const uint8_t*>(objectTemplate+0xdc)&2)!=0&&
                begin&&end>begin&&(begin&3)==0&&(end&3)==0&&
                *reinterpret_cast<const uintptr_t*>(begin)!=0;
            if(!mobile||!localTeam)return mobile;
            // The root driver qualifies the hull and its linked turrets.
            // Verify the native control subobject before reading its occupant.
            return *reinterpret_cast<const uintptr_t*>(object+PcoControlOffset)==thermalGame_+PcoControlVtable&&
                enemy_controller(object,*reinterpret_cast<const uintptr_t*>(object+PcoOccupantOffset),localTeam);
        }
        return false;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

// The scope and parameter address are valid for this synchronous draw only.
// Read them once, including when the soldier test falls through to vehicles.
HeatSource ClassifyWorldDraw(const Token& token,unsigned localTeam,bool includeVehicles,const char*& wornRejection,
                            bf2oe_world_heat::SoldierSample* sample) {
    if(sample)*sample={};
    wornRejection=nullptr;
    if(!WorldThermalSupported())return HeatSource::None;
    ObserveLifecycle();
    uintptr_t geometry=0,record=0;
    if(!scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,geometry,record))return HeatSource::None;
    uintptr_t parameters=0;
    __try {
        if(*reinterpret_cast<const uintptr_t*>(record)!=geometry)return HeatSource::None;
        parameters=*reinterpret_cast<const uintptr_t*>(record+0x118);
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        return HeatSource::None;
    }
    bool worn=false;
    if(world_soldier(parameters,&worn,&wornRejection,localTeam,sample))
        return worn?HeatSource::WornGear:HeatSource::Soldier;
    if(sample)*sample={}; // rejected live draws must not establish cooling history
    if(includeVehicles&&world_vehicle(parameters,localTeam))return HeatSource::Vehicle;
    return HeatSource::None;
}

extern "C" HRESULT __fastcall A8WorldDepthClear(void* self, void*, DWORD flags, DWORD color,
        float z, DWORD stencil, DWORD count, const void* rectangles) {
    using Clear = HRESULT (__thiscall*)(void*,DWORD,DWORD,float,DWORD,DWORD,const void*);
    const auto original=reinterpret_cast<Clear>(worldClearHelper_);
    const bool previous=worldClear_;
    HRESULT result=E_FAIL;
    __try {
        // This one native call site separates the main world from the 1P queue.
        worldClear_=flags==2 && z==1.f && !color && !stencil && !count && !rectangles;
        result=original(self,flags,color,z,stencil,count,rectangles);
    } __finally {
        worldClear_=previous;
    }
    return result;
}

static uint32_t thermal_post_effects(const void* self) noexcept {
    if(!self)return 0;
    const auto* post=reinterpret_cast<const BYTE*>(self);
    __try {
        // Mirror the verified native dispatch, without treating its no-effect
        // scene blit as an active effect. The caller still verifies real writes.
        uint32_t effects=0;
        if(post[0xfa])effects|=PostFlashbang;
        if(*reinterpret_cast<const float*>(post+0xe0)>0.f)effects|=PostWaveDistortion;
        if(*reinterpret_cast<const uint32_t*>(post+0x164)==1)effects|=PostTinnitus;
        if(post[0xd4]||post[0x25]||post[0x27]||*reinterpret_cast<const uintptr_t*>(post+0x200))effects|=PostOther;
        return effects;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return 0;}
}

extern "C" void __fastcall A8ThermalPost(void* self,void*) {
    using Post=void (__thiscall*)(void*);
    const auto original=reinterpret_cast<Post>(thermalPostRenderer_+bf2oe_world_thermal_layout::ThermalPostHelper);
    const uint32_t effects=thermalPostInstalled_&&!thermalPost_?thermal_post_effects(self):0;
    if(!effects){
        original(self);
        return;
    }
    __try {
        thermalPost_=effects;
        original(self);
    } __finally {
        thermalPost_=0;
    }
}

extern "C" void __fastcall A8ThermalFinalOutput(void* self,void*,uint32_t pass,void* source,
        uint32_t first,uint32_t second,uint32_t third,uint32_t fourth) {
    using Blit=void (__thiscall*)(void*,uint32_t,void*,uint32_t,uint32_t,uint32_t,uint32_t);
    const auto original=reinterpret_cast<Blit>(thermalFinalRenderer_+bf2oe_world_thermal_layout::ThermalFinalHelper);
    if(!thermalFinalInstalled_||!thermalPost_||thermalFinal_||pass||!source||first!=1||second!=1||third||fourth){
        original(self,pass,source,first,second,third,fourth);
        return;
    }
    __try {
        thermalFinal_=true;
        original(self,pass,source,first,second,third,fourth);
    } __finally {
        thermalFinal_=false;
    }
}

extern "C" void __fastcall A8ThermalTinnitusOutput(void* self,void*,uint32_t mode) {
    using Quad=void (__thiscall*)(void*,uint32_t);
    const auto original=reinterpret_cast<Quad>(thermalTinnitusRenderer_+bf2oe_world_thermal_layout::ThermalTinnitusHelper);
    if(!thermalTinnitusInstalled_||!(thermalPost_&PostTinnitus)||thermalTinnitus_||mode){
        original(self,mode);
        return;
    }
    __try {
        thermalTinnitus_=true;
        original(self,mode);
    } __finally {
        thermalTinnitus_=false;
    }
}

static uintptr_t flame_texture(uintptr_t frame,uintptr_t caller) noexcept {
    using namespace bf2oe_world_flame_layout;
    if(!flameRenderer_||caller<flameRenderer_)return 0;
    const unsigned local=texture_local(caller-flameRenderer_);
    if(!local||frame<=local)return 0;
    __try {
        const auto wrapper=*reinterpret_cast<const uintptr_t*>(frame-local);
        if(!wrapper||*reinterpret_cast<const uintptr_t*>(wrapper)!=flameRenderer_+EngineTextureVtable)return 0;
        const auto texture=*reinterpret_cast<const uintptr_t*>(wrapper+8);
        const auto length=*reinterpret_cast<const unsigned*>(wrapper+0x6c);
        const auto capacity=*reinterpret_cast<const unsigned*>(wrapper+0x70);
        if(!texture||!length||length>=128||length>capacity||capacity<15)return 0;
        const char* text=capacity==15?reinterpret_cast<const char*>(wrapper+0x5c):
            *reinterpret_cast<const char* const*>(wrapper+0x5c);
        return text&&text[length]==0&&hot_texture_asset(text,length)?texture:0;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)
                    ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return 0;}
}

extern "C" __declspec(noinline) void __fastcall A8FlameDispatch(void* renderer, uintptr_t frame,
                                                               UINT count, UINT type, UINT first) {
    using Draw=void (__thiscall*)(void*,UINT,UINT,UINT);
    const auto original=reinterpret_cast<Draw>(flameRenderer_+bf2oe_world_flame_layout::DrawHelper);
    const FlameScope previous=flameScope_;
    __try {
        // The native helper flushes effect state before the actual device draw.
        // The consumer must still match a fresh D3D sampler to this texture.
        const uintptr_t texture=type==4&&count&&!(count&1u)
            ?flame_texture(frame,reinterpret_cast<uintptr_t>(_ReturnAddress())):0;
        flameScope_={texture,type,first,count,lifecycle_.load()};
        original(renderer,count,type,first);
    } __finally {
        flameScope_=previous;
    }
}

extern "C" __declspec(naked) void A8ScopedFlameDraw() {
    __asm {
        // Keep the caller return address and original renderer / stack args.
        mov edx, ebp
        jmp A8FlameDispatch
    }
}
struct GuardedMarkerRead {
    bool read(uint32_t address,void* out,unsigned bytes)const {
        __try {const volatile unsigned char* p=reinterpret_cast<const volatile unsigned char*>(address);
            auto* q=static_cast<unsigned char*>(out);for(unsigned i=0;i<bytes;++i)q[i]=p[i];return true;
        } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
    }
};
bf2oe_texture_marker::Result ReadTextureMarker(const Token& token,uint32_t currentTexture){
    ObserveLifecycle();uintptr_t geometry=0,record=0;
    if(!(identity_.boundExactR6||identity_.boundExactA8)||!scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,geometry,record))return {};
    GuardedMarkerRead reader;auto result=bf2oe_texture_marker::read(reader,uint32_t(identity_.rendererBase),uint32_t(geometry),uint32_t(record),currentTexture);
    ObserveLifecycle();if(!scopes_.ConsumedCurrent(token,GetCurrentThreadId(),frame_))return {};
    return result;
}
bf2oe_xm4_sort::Scope ReadXm4SortScope(const Token& token,uintptr_t indexBuffer,uint32_t currentFirst,uint32_t indexCapacity){
    using namespace bf2oe_xm4_sort;
    ObserveLifecycle();
    uintptr_t g=0,r=0;
    if(!(identity_.boundExactR6||identity_.boundExactA8)||!indexBuffer||
       !scopes_.MarkerAddresses(token,GetCurrentThreadId(),frame_,g,r))return {};
    bf2oe_xm4_sort::Scope out{};
    // The native draw adds record+114 to the owning geometry's index start.
    // This proves current ownership/range, not equality of upload bytes.
    __try {
        if(*reinterpret_cast<const uintptr_t*>(r)!=g||
           *reinterpret_cast<const uintptr_t*>(g)!=identity_.rendererBase+0x21a6cc||
           *reinterpret_cast<const uint32_t*>(g+0x160)!=1||
           *reinterpret_cast<const uintptr_t*>(g+0x180)!=indexBuffer)return {};
        const auto base=*reinterpret_cast<const uint32_t*>(g+0x168);
        const auto offset=*reinterpret_cast<const uint32_t*>(r+0x114);
        const auto material=*reinterpret_cast<const uintptr_t*>(g+0x0c);
        const auto instance=*reinterpret_cast<const uintptr_t*>(r+0x118);
        if(!material||!instance||base>=indexCapacity||indexCapacity-base<IndexCount*Variants||
           offset>=IndexCount*Variants||offset%IndexCount||currentFirst!=base+offset)return {};
        out={g,material,instance,base};
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
                    EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return {};}
    ObserveLifecycle();
    return scopes_.ConsumedCurrent(token,GetCurrentThreadId(),frame_)?out:bf2oe_xm4_sort::Scope{};
}
bool HasActiveStackForTest() { return scopes_.HasStack(); }

// PUSHAD image followed by PUSHFD, caller return and seven stdcall arguments.
struct Entry {
    uint32_t edi, esi, ebp, savedEsp, ebx, edx, ecx, eax, flags, returnAddress;
    DipTuple tuple;
};
static_assert(sizeof(DipTuple) == 28, "DIP tuple");
static_assert(offsetof(Entry, tuple) == 40, "entry layout");
struct Post { uint32_t eax, ecx, edx, flags, ebx, esi, edi, ebp; };

// An explicitly supplied adapter stands in for the existing R6 2CE7B3 target.
// Restore entry FP/SSE and volatile/flag input before forwarding; capture the
// target's actual FP/SSE, HRESULT, volatile and flags before any cleanup helper.
static __declspec(naked) void __stdcall Forward(
    OriginalDip, const DipTuple*, const unsigned char*, const Entry*, Post*) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov eax, [ebp+16]
        fxrstor [eax]
        mov esi, [ebp+12]
        mov ebx, [ebp+20]
        push ebp
        push [ebp+8]
        push [esi+24]
        push [esi+20]
        push [esi+16]
        push [esi+12]
        push [esi+8]
        push [esi+4]
        push [esi]
        push [ebx+32]
        popfd
        mov eax, [ebx+28]
        mov ecx, [ebx+24]
        mov edx, [ebx+20]
        mov esi, [ebx+4]
        mov edi, [ebx]
        mov ebp, [ebx+8]
        mov ebx, [ebx+16]
        call dword ptr [esp+28]
        pushfd
        pushad
        // Preserve the target's DF in Post, but run C++ cleanup with DF clear.
        cld
        mov ebp, [esp+40]
        mov edi, [ebp+16]
        fxsave [edi]
        mov edi, [ebp+24]
        mov eax, [esp+28]
        mov [edi], eax
        mov eax, [esp+24]
        mov [edi+4], eax
        mov eax, [esp+20]
        mov [edi+8], eax
        mov eax, [esp+32]
        mov [edi+12], eax
        mov eax, [esp+16]
        mov [edi+16], eax
        mov eax, [esp+4]
        mov [edi+20], eax
        mov eax, [esp]
        mov [edi+24], eax
        mov eax, [esp+8]
        mov [edi+28], eax
        // Captured target EBP is no longer our compiler frame.
        add esp, 36
        lea esp, [ebp-12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret 20
    }
}

static __declspec(noinline) void __cdecl Dispatch(Entry* entry, unsigned char* fx,
                                                        OriginalDip target) {
    Scope scope = {}; Post post = {}; bool completed = false;
    // The first scope publication and all later work are inside the cleanup
    // domain. Reader failure produces Unknown and still forwards once.
    __try {
        ObserveLifecycle();
        MaterialSnapshot snapshot = ReadMaterial(identity_, entry->esi, entry->edi);
        scopes_.Begin(scope, GetCurrentThreadId(), frame_, entry->tuple, snapshot,entry->esi,entry->edi);
        Forward(target, &entry->tuple, fx, entry, &post);
        completed = true;
    } __finally {
        // Also cover faults before Forward captures a normal return.
        __asm cld
        scopes_.End(scope, !completed || FAILED(static_cast<HRESULT>(post.eax)));
        if (!completed) _fxrstor(fx);
    }
    entry->eax = post.eax; entry->ecx = post.ecx;
    entry->edx = post.edx; entry->flags = post.flags;
    entry->ebx = post.ebx; entry->esi = post.esi; entry->edi = post.edi; entry->ebp = post.ebp;
}

extern "C" HRESULT __declspec(naked) __stdcall R6ScopedDip(
    uint32_t, uint32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    __asm {
        pushfd
        pushad
        mov ebp, esp
        sub esp, 528
        and esp, -16
        fxsave [esp]
        mov eax, esp
        cld
        push adapter_
        push eax
        push ebp
        call Dispatch
        add esp, 12
        fxrstor [esp]
        mov esp, ebp
        popad
        popfd
        ret 28
    }
}

// A8 FF 90 48 01 00 00 -> E8 rel32 + NOP. Capture the exact live vtable
// target before any helper. E8 returns onto the one-byte NOP then 4B7A3.
extern "C" HRESULT __declspec(naked) __stdcall A8ScopedDip(
    uint32_t, uint32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    __asm {
        pushfd
        pushad
        mov ebp, esp
        mov edx, [ebp+28]
        mov edx, [edx+148h]
        sub esp, 528
        and esp, -16
        fxsave [esp]
        mov eax, esp
        cld
        push edx
        push eax
        push ebp
        call Dispatch
        add esp, 12
        fxrstor [esp]
        mov esp, ebp
        popad
        popfd
        ret 28
    }
}
}
