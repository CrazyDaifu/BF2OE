#pragma once
#include <stdint.h>
#include <stddef.h>
#include "batch_shader_inspect.hpp"
namespace hud_shader_log {
static constexpr unsigned MaxWords=4096,Capacity=4;
struct Program { uint32_t shader=0,wordCount=0;uint32_t words[MaxWords]={};hud_batch_shader::Result inspection;hudp0::Caps caps;bool inspected=false; };
// Fixed diagnostic capture only. Pointer identity NEVER authorizes reuse/admission.
struct Log {
 uint64_t attempts=0,failures=0,oversize=0,duplicates=0,overflow=0;
 uint64_t structuralAccepted=0,structuralRejected=0,mathAndStructuralCandidates=0,multiTickSameTargetStructuralCandidates=0;hud_batch_shader::Result latest;
 uint32_t latestShader=0;unsigned count=0;Program programs[Capacity];
 bool add(uint32_t shader,const uint32_t* words,size_t bytes) {
  if(!shader||!words||!bytes||bytes%4){++failures;return false;}
  if(bytes>MaxWords*4){++oversize;return false;}
  unsigned n=static_cast<unsigned>(bytes/4);
  for(unsigned i=0;i<count;++i){const auto& p=programs[i];if(p.wordCount!=n)continue;
   bool same=true;for(unsigned j=0;j<n;++j)if(p.words[j]!=words[j]){same=false;break;}
   if(same){++duplicates;return true;}}
  if(count==Capacity){++overflow;return false;}
  auto& p=programs[count++];p.shader=shader;p.wordCount=n;
  for(unsigned j=0;j<n;++j)p.words[j]=words[j];return true;
 }
};
}
