#pragma once
#include "profile.hpp"

enum class CrawlRig { Invalid, Standard, ShortWrist };

static CrawlRig ClassifyCrawlRig(void* skeleton){
 if(!skeleton||Field<u32>(skeleton,0x14)!=70)return CrawlRig::Invalid;
 void* definition=Field<void*>(skeleton,8);if(!definition)return CrawlRig::Invalid;
 bool shortWrist=false;
 for(u32 bone=0;bone<70;++bone){
  const short parent=Field<short>(definition,bone*36+6);
  if(parent==RootParents[bone])continue;
  // A wrist may attach to the elbow or the first forearm helper.
  if(bone<ArmChainPolicy::Wrist||!ArmChainPolicy::mask(bone-ArmChainPolicy::Wrist,(u32)parent))return CrawlRig::Invalid;
  shortWrist=true;
 }
 if(!shortWrist)return CrawlRig::Standard;
 // Grounding uses the indexed native palette; verify all slots on the added path.
 for(u32 bone=0;bone<70;++bone)if(Field<u32>(definition,bone*36)!=bone)return CrawlRig::Invalid;
 return CrawlRig::ShortWrist;
}
