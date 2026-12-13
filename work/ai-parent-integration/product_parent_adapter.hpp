#pragma once
#include "live_binding_core.hpp"
#if defined(_WIN32) && defined(BF2OE_AI_BINDING_HEADER)
#include BF2OE_AI_BINDING_HEADER
#include "live_binding_windows.hpp"
#include "ail2_claimed_rpc.hpp"
struct LoadedParentProof { bf2oe_owner_snapshot::Authority claimed; };
static thread_local const LoadedParentProof* bf2oeFrozenParentProof=nullptr;
struct FrozenLoadedParentScope {
 const LoadedParentProof* previous;
 explicit FrozenLoadedParentScope(const LoadedParentProof& proof):previous(bf2oeFrozenParentProof){
  if(previous)throw std::runtime_error("nested frozen parent authority");bf2oeFrozenParentProof=&proof;
 }
 ~FrozenLoadedParentScope(){bf2oeFrozenParentProof=previous;}
 FrozenLoadedParentScope(const FrozenLoadedParentScope&)=delete;
 FrozenLoadedParentScope& operator=(const FrozenLoadedParentScope&)=delete;
};
inline bf2oe_live::Settings inspectLoadedSettings(HANDLE process,DWORD pid,uint64_t ticks,uintptr_t module,LoadedParentProof* prepared=nullptr){
 bf2oe_live::WindowsReader reader(process,pid);
 bf2oe_live::ClaimedSessionRpc rpc(process,pid,ticks,module,PUBLISHER_VARIANT==26?0u:1u,
     bf2oeFrozenParentProof?&bf2oeFrozenParentProof->claimed:nullptr);
 const auto settings=bf2oe_live::inspect(reader,rpc,bf2oe_live::PackagedBinding,pid,ticks,module,rpc.expectation(),true);
 if(prepared)prepared->claimed=rpc.authority();return settings;
}
inline LoadedParentProof prepareLoadedParent(HANDLE process,DWORD pid,uint64_t ticks,uintptr_t module){
 if(bf2oeFrozenParentProof)throw std::runtime_error("cannot acquire new snapshot while target frozen");
 LoadedParentProof proof{};inspectLoadedSettings(process,pid,ticks,module,&proof);return proof;
}
inline uint32_t requireLoadedParent(HANDLE process,DWORD pid,uint64_t ticks,uintptr_t module){
 return inspectLoadedSettings(process,pid,ticks,module).parent;
}
// This replaces the existing definition in the ACTUAL resident product-binding
// adapter too; the main ai-parent source previously exposed only Parent.
inline bf2oe_live::Settings requireLoadedSettings(HANDLE process,DWORD pid,uint64_t ticks,uintptr_t module){
 return inspectLoadedSettings(process,pid,ticks,module);
}
#else
struct LoadedParentProof {};
struct FrozenLoadedParentScope { explicit FrozenLoadedParentScope(const LoadedParentProof&){throw std::runtime_error("AIL2 binding unavailable");} };
inline LoadedParentProof prepareLoadedParent(HANDLE,DWORD,uint64_t,uintptr_t){throw std::runtime_error("AIL2 binding unavailable");}
inline uint32_t requireLoadedParent(HANDLE,DWORD,uint64_t,uintptr_t){throw std::runtime_error("AIL2 binding unavailable");}
#endif
