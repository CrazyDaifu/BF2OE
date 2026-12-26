#pragma once

// Called under the route lock for the first verified load, before engine initDll.
// A legacy component can still serve the rest of AI enhancement.
namespace bf2oe_ai_trajectory {
using Configure = int (__cdecl *)(unsigned);
static DWORD configure(HMODULE module, decltype(&::GetProcAddress) resolve, DWORD requested) {
    if (!module || !resolve || requested > 1) return ERROR_INVALID_PARAMETER;
    auto fn = reinterpret_cast<Configure>(resolve(module,"BF2OEConfigureBotTrajectoryV1"));
    if (!fn) return requested ? ERROR_PROC_NOT_FOUND : ERROR_SUCCESS;
    return fn(requested)==1 ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}
}
