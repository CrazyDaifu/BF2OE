#pragma once
#include "R6DrawScope.h"
#include "soldier_cooling.hpp"
#include "optic_attachment.hpp"
#include "texture_lens_marker.hpp"
#include "xm4_sort_history.hpp"
#include <windows.h>

#if !defined(_M_IX86)
#error This research binding is x86 only.
#endif
namespace r6bridge {
typedef HRESULT (__stdcall *OriginalDip)(uint32_t device, uint32_t type, int32_t base,
    uint32_t minimum, uint32_t vertices, uint32_t first, uint32_t primitives);
// Internal binding after exact profile and live-layout verification. R6 keeps
// its adapter; A8 captures the live indirect DIP target on each invocation.
void ConfigureForOwnedAdapter(const Identity& identity, OriginalDip adapter);
void ConfigureWorldThermal(uintptr_t renderer, uintptr_t game, bool wornKit=false);
bool WorldThermalSupported();
bool WorldWornKitSupported();
bool WorldVehicleSupported();
void BindThermalPostRenderer(uintptr_t renderer, bool installed);
bool ThermalPostSupported();
bool InThermalPost();
// Values serialized by the F6 thermal diagnostics.
enum ThermalPostEffect : uint32_t { PostFlashbang=1, PostWaveDistortion=2, PostTinnitus=4, PostOther=8 };
uint32_t ThermalPostEffects();
void BindThermalFinalOutputRenderer(uintptr_t renderer,bool installed);
bool InThermalFinalOutput();
extern "C" void __fastcall A8ThermalFinalOutput(void* self,void*,uint32_t pass,void* source,
    uint32_t first,uint32_t second,uint32_t third,uint32_t fourth);
void BindThermalTinnitusRenderer(uintptr_t renderer,bool installed);
bool InThermalTinnitusOutput();
extern "C" void __fastcall A8ThermalTinnitusOutput(void* self,void*,uint32_t mode);
void ConfigureWorldFlame(uintptr_t renderer);
bool WorldFlameSupported();
uintptr_t WorldFlameTexture(uint32_t type, UINT first, UINT count);
enum class HeatSource { None, Soldier, WornGear, Vehicle };
HeatSource ClassifyWorldDraw(const Token&,unsigned localTeam,bool includeVehicles,const char*& wornRejection,
    bf2oe_world_heat::SoldierSample* sample=nullptr);
void BindWorldDepthClear(uintptr_t helperAddress);
bool WorldDepthClearSupported();
bool InWorldDepthClear();
void BeginFrame(uint64_t frame);
void Invalidate();
// Present/mode/reset invalidation reaches every TLS reader; no old outer scope
// can become usable after a nested lifecycle change on another thread.
void InvalidateAll();
bool Current(Token& out);
bool Consume(const Token&, const DipTuple&, DrawRole, MaterialSnapshot&);
bool ConsumedCurrent(const Token&);
bool DisplayedOpticLod(const Token&,uintptr_t weapon,uintptr_t& instance,uintptr_t& meshTemplate,unsigned& lod,bf2oe_model::Attachment* attachment=nullptr);
bool MatchesOpticSegment(const Token& token,uintptr_t instance,uintptr_t meshTemplate,unsigned lod,unsigned slot,
                         unsigned base,unsigned vertices,unsigned primitives,unsigned first,bool solid=false);
bool ScheduleHandDraw(const Token&,uintptr_t actor,uintptr_t mesh,uintptr_t palette,
                      unsigned& subset,unsigned& tableSlots);
bf2oe_texture_marker::Result ReadTextureMarker(const Token&,uint32_t currentTexture);
bf2oe_xm4_sort::Scope ReadXm4SortScope(const Token&,uintptr_t indexBuffer,uint32_t currentFirst,uint32_t indexCapacity);
bool HasActiveStackForTest();
extern "C" HRESULT __stdcall A8ScopedDip(
    uint32_t, uint32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t);
extern "C" HRESULT __stdcall R6ScopedDip(
    uint32_t, uint32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t);
extern "C" HRESULT __fastcall A8WorldDepthClear(
    void*, void*, DWORD, DWORD, float, DWORD, DWORD, const void*);
extern "C" void __fastcall A8ThermalPost(void*, void*);
extern "C" void A8ScopedFlameDraw();
}
