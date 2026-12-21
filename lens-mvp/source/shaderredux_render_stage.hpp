#pragma once

#include <d3d9.h>
#include <cstdint>

namespace bf2oe_shaderredux_stage {
inline constexpr char RegistrationExport[] = "ShaderReduxRegisterRenderCallbackV1";
enum Stage : unsigned {
    BeforeHud = 1,
    BeforeWorldClear = 2,
    AfterWorldClear = 4
};
// The provider invokes this on the application's D3D9 render thread.
// The device is borrowed; frame is nonzero and monotonic per device lifetime.
using Callback = void (__cdecl*)(unsigned stage, IDirect3DDevice9* device,
                                  std::uint64_t frame, HRESULT result);
using Register = unsigned (__cdecl*)(unsigned requestedStages, Callback callback);
}
