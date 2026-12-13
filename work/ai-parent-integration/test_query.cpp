#include <cassert>
#include <cstdint>
#include <stdexcept>
#define __cdecl
using u32=uint32_t;
#include "../native/runtime_config.generated.hpp"
#include "../native/ai_async_query.hpp"
using HANDLE=void*;using DWORD=uint32_t;
#include "product_parent_adapter.hpp"
int main() {
 BF2OEAiSettingsProof p={};
 assert(!BF2OEQueryAiSettings(nullptr,sizeof p));
 assert(!BF2OEQueryAiSettings(&p,sizeof p-4));
 for(u32 parent=0;parent<2;++parent)for(u32 child=0;child<2;++child)for(u32 debug=0;debug<2;++debug){
  RuntimeConfig.AiEnhancementEnabled=parent;RuntimeConfig.AiAsyncEnabled=child;RuntimeConfig.AiAsyncDebugEnabled=debug;
  assert(BF2OEQueryAiSettings(&p,sizeof p));
  assert(p.magic==0x31514941u&&p.version==1&&p.bytes==sizeof p);
  assert(p.configVersion==RuntimeConfigVersion&&p.configBytes==sizeof(Config));
  assert(p.parentEnabled==parent&&p.childRequested==child&&p.debugRequested==debug);
  bool refused=false;try{requireLoadedParent(nullptr,123,456,0x400000);}catch(const std::runtime_error&){refused=true;}assert(refused);
 }
 RuntimeConfig.magic=0;assert(!BF2OEQueryAiSettings(&p,sizeof p));assert(!p.magic&&!p.parentEnabled);
 RuntimeConfig.magic=0x32434642u;RuntimeConfig.version=RuntimeConfigVersion-1;
 assert(!BF2OEQueryAiSettings(&p,sizeof p));
 RuntimeConfig.version=RuntimeConfigVersion;RuntimeConfig.AiEnhancementEnabled=2;
 assert(!BF2OEQueryAiSettings(&p,sizeof p));
 RuntimeConfig.AiEnhancementEnabled=1;RuntimeConfig.AiAsyncEnabled=2;
 assert(!BF2OEQueryAiSettings(&p,sizeof p));
 RuntimeConfig.AiAsyncEnabled=1;RuntimeConfig.AiAsyncDebugEnabled=2;
 assert(!BF2OEQueryAiSettings(&p,sizeof p));
}
