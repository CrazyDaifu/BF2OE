#pragma once
#include <d3d9.h>
#include <cstdint>

namespace bf2oe_gpu_surface {
inline constexpr std::uint64_t MiB=1024ull*1024;
inline constexpr std::uint64_t ColorTargetBudget=40*MiB;

// Check the device limits and logical bytes of private GPU targets before
// allocation. Format support and actual memory availability still go through D3D9.
inline bool allows(const D3DCAPS9& caps,UINT width,UINT height,UINT bytesPerPixel,
                   std::uint64_t extraBytes,std::uint64_t budget) noexcept {
    return width&&height&&bytesPerPixel&&width<=caps.MaxTextureWidth&&height<=caps.MaxTextureHeight&&
        extraBytes<=budget&&std::uint64_t(width)*height<=(budget-extraBytes)/bytesPerPixel;
}

inline bool allows(IDirect3DDevice9* device,UINT width,UINT height,UINT bytesPerPixel,
                   std::uint64_t extraBytes,std::uint64_t budget) noexcept {
    D3DCAPS9 caps{};
    return device&&SUCCEEDED(device->GetDeviceCaps(&caps))&&
        allows(caps,width,height,bytesPerPixel,extraBytes,budget);
}
}
