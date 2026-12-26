#include <initializer_list>
#include <stdio.h>
#include <windows.h>
typedef unsigned u32;
#include "missing_texture_startup/ai_config.hpp"
#include "missing_texture_startup/ai_inventory_cache.hpp"
#include "missing_texture_startup/ai_trajectory.hpp"
#include "runtime_config.generated.hpp"
#include "getter.hpp"
#define EXPECT(c)                                                                                                      \
    if (!(c))                                                                                                          \
    {                                                                                                                  \
        fprintf(f, "failure line %d", __LINE__);                                                                       \
        fclose(f);                                                                                                     \
        return;                                                                                                        \
    }
extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int)
{
    FILE *f = fopen("result", "w");
    using namespace bf2oe_ai_trajectory;
    EXPECT(BF2OEAITrajectoryRequested() == 0);
    for (unsigned parent : {0u, 1u, 2u})
        for (unsigned child : {0u, 1u, 2u})
            for (unsigned async : {0u, 1u})
            {
                RuntimeConfig.AiEnhancementEnabled = parent;
                RuntimeConfig.AiTrajectoryEnabled = child;
                RuntimeConfig.AiAsyncEnabled = async;
                EXPECT(BF2OEAITrajectoryRequested() == unsigned(parent == 1 && child == 1));
            }
    RuntimeConfig.AiEnhancementEnabled = RuntimeConfig.AiTrajectoryEnabled = 1;
    RuntimeConfig.version--;
    EXPECT(!BF2OEAITrajectoryRequested());
    RuntimeConfig.version++;
    RuntimeConfig.magic = 0;
    EXPECT(!BF2OEAITrajectoryRequested());
    for (auto name : {L".\\ordinary.dll", L".\\async.dll", L".\\work\\bf2-native\\Assets\\BF2OE.AIDLL.V022.dll"})
    {
        auto m = LoadLibraryExW(name, nullptr, DONT_RESOLVE_DLL_REFERENCES);
        EXPECT(m);
        bf2oe_ai_config::Operations ops = {VirtualQuery, VirtualProtect, FlushInstructionCache, GetCurrentProcess,
                                           GetLastError};
        bf2oe_ai_config::State config = {};
        EXPECT(bf2oe_ai_config::apply(m, ops, config, {400, false}, false).okay);
        EXPECT(bf2oe_ai_inventory::apply(m, ops, false).okay);
        if (name[2] == 'w')
        {
            EXPECT(configure(m, GetProcAddress, 0) == 0);
            EXPECT(configure(m, GetProcAddress, 1) == ERROR_PROC_NOT_FOUND);
        }
        else
        {
            auto ptr = (BYTE *)GetProcAddress(m, "BF2OEConfigureBotTrajectoryV1");
            EXPECT(ptr);
            auto state = (volatile DWORD *)(ptr + 0x1000);
            EXPECT(*state == 0);
            for (unsigned value : {0u, 1u, 1u, 0u, 1u})
            {
                EXPECT(configure(m, GetProcAddress, value) == 0 && *state == value);
                EXPECT(configure(m, GetProcAddress, 2) == ERROR_INVALID_PARAMETER && *state == value);
            }
        }
        EXPECT(bf2oe_ai_config::apply(m, ops, config, {400, false}, true).okay);
        EXPECT(bf2oe_ai_inventory::apply(m, ops, true).okay);
        FreeLibrary(m);
    }
    fprintf(f, "PASS native flags + both real exports + legacy fallback");
    fclose(f);
}
