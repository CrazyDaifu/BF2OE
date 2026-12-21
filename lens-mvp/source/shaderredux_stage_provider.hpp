#pragma once

#include "auxiliary_device.hpp"
#include "shaderredux_render_stage.hpp"
#include <string>

namespace bf2oe_shaderredux_stage {
inline constexpr unsigned WorldPair = BeforeWorldClear | AfterWorldClear;

constexpr unsigned complete_stages(unsigned stages) noexcept {
    return (stages & BeforeHud) | ((stages & WorldPair) == WorldPair ? WorldPair : 0u);
}

inline HMODULE loaded_game_d3d9(std::wstring gameImage) {
    const auto separator = gameImage.find_last_of(L"\\/");
    if(separator == std::wstring::npos)return nullptr;
    gameImage.resize(separator + 1);
    gameImage += L"d3d9.dll";

    HMODULE module = nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,gameImage.c_str(),&module))
        return nullptr;
    std::wstring actual(gameImage.size() + 1,L'\0');
    const DWORD length = GetModuleFileNameW(module,actual.data(),static_cast<DWORD>(actual.size()));
    if(length != gameImage.size())return nullptr;
    return CompareStringOrdinal(gameImage.c_str(),static_cast<int>(gameImage.size()),actual.data(),
                                static_cast<int>(length),TRUE) == CSTR_EQUAL ? module : nullptr;
}

inline HMODULE loaded_game_d3d9() {
    std::wstring path(32768,L'\0');
    const DWORD length = GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if(!length || length >= path.size())return nullptr;
    path.resize(length);
    return loaded_game_d3d9(std::move(path));
}

inline unsigned install(const void* factory,const void* factoryEx,unsigned requested,Callback callback) noexcept {
    requested = complete_stages(requested);
    if(!requested || !callback)return 0;
    try {
        const HMODULE base = bf2oe_auxiliary::module_for_address(factory);
        const HMODULE ex = bf2oe_auxiliary::module_for_address(factoryEx);
        HMODULE pinned = nullptr;
        for(unsigned i = 0; i != 3; ++i) {
            const auto module = i == 0 ? base : i == 1 ? ex : loaded_game_d3d9();
            if(!module || (i != 0 && module == base) || (i == 2 && module == ex))continue;
            const auto entry = GetProcAddress(module,RegistrationExport);
            if(!entry || bf2oe_auxiliary::module_for_address(reinterpret_cast<const void*>(entry)) != module)
                continue;
            if(!pinned && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                              reinterpret_cast<LPCWSTR>(callback),&pinned))return 0;
            const auto accepted = reinterpret_cast<Register>(entry)(requested,callback);
            // A nonzero return means this provider registered the callback.
            // Stop discovery even if only part of its grant can be consumed.
            if(accepted)return (accepted & ~requested) == 0 ? complete_stages(accepted) : 0;
        }
    }catch(...){}
    return 0;
}
}
