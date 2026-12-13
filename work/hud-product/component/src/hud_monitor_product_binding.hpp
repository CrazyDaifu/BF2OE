#pragma once
#include "hud_runtime_monitor.hpp"
namespace hudmon {
// Internal, reporting-only helper. Call from the existing successful same-build
// product verification branch BEFORE publishing hooks, on its serialized setup
// owner. Never feed its data back into admission/trust. No new native Config ABI.
inline void bindVerifiedProductBeforeHooks(Monitor& m,uint32_t persistedMode,Backend backend,
                                           const uint8_t (&runtimeBuildId)[32],
                                           uint32_t rendererBase,bool beforeResetHookWired=false)noexcept {
 auto& d=m.identityBeforeHooks();d.identityKnown=1;d.persistedMode=persistedMode;
 d.backend=uint32_t(backend);d.buildKnown=1;std::memcpy(d.runtimeBuildId,runtimeBuildId,32);
 d.renderer=uint32_t(Renderer::LocalContractAccepted);d.rendererBase=rendererBase;
 d.drawMetricsAvailable=backend==Backend::Corrective?1:0;
 d.beforeResetHookWired=beforeResetHookWired?1:0;
}
} // namespace hudmon
