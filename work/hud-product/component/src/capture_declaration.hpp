#pragma once
#include <cstdint>
#include <cstring>
namespace hudcapture {
struct Element {uint16_t stream,offset;uint8_t type,method,usage,index;};
static_assert(sizeof(Element)==8,"D3D9 declaration record");
struct Declaration {
 Element elements[65]{};uint32_t count=0,vb=0,offset=0,stride=0;bool valid=false;
 bool color(const uint32_t* words,uint32_t* result)const noexcept {
  if(!valid||stride!=44)return false;const Element* color=nullptr;
  for(unsigned i=0;i<count;++i){const auto& e=elements[i];if(e.stream==255)break;
   if(e.usage==10&&e.index==0){if(color)return false;color=&e;}}
  if(!color||color->stream||color->method)return false;
  const unsigned bytes=color->type<=3?(color->type+1)*4:color->type==4?4:0;
  if(!bytes||unsigned(color->offset)+bytes>44)return false;
  float value[4]={0,0,0,1};const auto* input=reinterpret_cast<const uint8_t*>(words)+color->offset;
  if(color->type<=3)std::memcpy(value,input,bytes);
  else {uint32_t packed;std::memcpy(&packed,input,4);value[0]=float((packed>>16)&255)/255;
   value[1]=float((packed>>8)&255)/255;value[2]=float(packed&255)/255;value[3]=float(packed>>24)/255;}
  std::memcpy(result,value,16);return true;
 }
};
}
