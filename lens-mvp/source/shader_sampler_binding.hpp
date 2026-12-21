#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

// Immutable metadata from runtime-created PS 2/3 bytecode. This resolves a
// semantic binding only; current D3D texture identity is always checked separately.
namespace bf2oe_shader_sampler {
enum class Reason:unsigned {Unavailable,Missing,Malformed,Ambiguous,Unsupported,Resolved,Budget};
struct Resolution {
 Reason reason=Reason::Unavailable;
 unsigned slot=~0u;
 // Stripped bytecode has no named diffuse binding. A single 2D sample
 // at s0 can support a geometry proof, never a manual texture marker.
 bool singleTexture0=false;
 bool supports_aperture()const{
  return (reason==Reason::Resolved&&slot==0)||(reason==Reason::Missing&&singleTexture0);
 }
};
inline const char* reason_name(Reason reason){switch(reason){
 case Reason::Unavailable:return "current_pixel_shader_unavailable";
 case Reason::Missing:return "diffuse_sampler_metadata_missing";
 case Reason::Malformed:return "diffuse_sampler_metadata_invalid";
 case Reason::Ambiguous:return "diffuse_sampler_metadata_ambiguous";
 case Reason::Unsupported:return "diffuse_sampler_program_unsupported";
 case Reason::Resolved:return "sample_diffuse_map_resolved";
 case Reason::Budget:return "diffuse_sampler_cold_read_budget";
 }return "diffuse_sampler_unavailable";}
namespace detail {
struct Bytes {
 const unsigned char* p;std::size_t n;
 bool has(std::size_t at,std::size_t count)const{return at<=n&&count<=n-at;}
 uint16_t u16(std::size_t at)const{return uint16_t(p[at])|uint16_t(uint16_t(p[at+1])<<8);}
 uint32_t u32(std::size_t at)const{return uint32_t(u16(at))|(uint32_t(u16(at+2))<<16);}
 bool string(std::size_t at,std::size_t& length,std::size_t limit=256)const{
  if(!has(at,1))return false;
  length=0;
  while(length<limit&&has(at+length,1)){if(!p[at+length])return true;++length;}return false;
 }
 bool equals(std::size_t at,const char* wanted)const{
  std::size_t length=0;if(!string(at,length))return false;
  return length==std::strlen(wanted)&&std::memcmp(p+at,wanted,length)==0;
 }
};
inline Resolution table(const unsigned char* data,std::size_t bytes,uint32_t version){
 const Bytes b{data,bytes};
 if(!b.has(0,28)||b.u32(0)!=28||b.u32(8)!=version)return {Reason::Malformed,~0u};
 const uint32_t count=b.u32(12),info=b.u32(16);std::size_t ignored=0;
 if(count>1024||info<28||(info&3u)||!b.has(info,std::size_t(count)*20)||
    !b.string(b.u32(4),ignored,512)||!(version==0xffff0201u?
        (b.equals(b.u32(24),"ps_2_a")||b.equals(b.u32(24),"ps_2_b")||b.equals(b.u32(24),"ps_2_sw")):
        b.equals(b.u32(24),version==0xffff0200u?"ps_2_0":"ps_3_0")))return {Reason::Malformed,~0u};
 unsigned found=0,slot=~0u,samplerSlots=0;bool overlap=false;
 for(uint32_t i=0;i<count;++i){
  const std::size_t at=info+std::size_t(i)*20;const uint32_t name=b.u32(at),type=b.u32(at+12),defaults=b.u32(at+16);
  // FXC can emit a nonzero Reserved word. The sampler is identified by its
  // name, register span, typed declaration and actual texture instruction.
  if(!b.string(name,ignored)||!ignored||type<28||(type&3u)||!b.has(type,16)||
     (defaults&&!b.has(defaults,4)))return {Reason::Malformed,~0u};
  const unsigned set=b.u16(at+4),index=b.u16(at+6),registers=b.u16(at+8);
  if(set>3||!registers)return {Reason::Malformed,~0u};
  if(set==3){
   if(index>=16||registers>16-index)return {Reason::Malformed,~0u};
   const unsigned mask=((1u<<registers)-1u)<<index;overlap|=(samplerSlots&mask)!=0;samplerSlots|=mask;
  }
  if(!b.equals(name,"SampleDiffuseMap")&&!b.equals(name,"DiffuseMapSampler"))continue;
  if(++found>1)return {Reason::Ambiguous,~0u};
  if(set!=3||registers!=1||index>=16||b.u16(type)!=4||b.u16(type+2)!=12||
     b.u16(type+4)!=1||b.u16(type+6)!=1||b.u16(type+8)!=1||b.u16(type+10)!=0||b.u32(type+12)!=0)
   return {Reason::Malformed,~0u};
  slot=index;
 }
 if(!found)return {Reason::Missing,~0u};
 if(overlap)return {Reason::Ambiguous,~0u};
 return {Reason::Resolved,slot};
}
inline unsigned register_type(uint32_t token){return ((token>>28)&7u)|((token>>8)&24u);}
inline bool sampler(uint32_t token,unsigned& slot){
 if(!(token&0x80000000u)||(token&0x00002000u)||register_type(token)!=10)return false;
 slot=token&0x7ffu;return slot<16;
}
}
template<class Word> inline Resolution resolve(const Word* words,std::size_t count) noexcept {
 static_assert(sizeof(Word)==4&&std::is_integral<Word>::value&&std::is_unsigned<Word>::value,"32-bit unsigned shader words required");
 if(!words||count<2||count>262144)return {Reason::Malformed,~0u};
 const uint32_t version=words[0];if(version!=0xffff0200u&&version!=0xffff0201u&&version!=0xffff0300u)return {Reason::Unsupported,~0u};
 Resolution result{Reason::Missing,~0u};unsigned tables=0,declared2D=0,declared=0,duplicateDeclarations=0,sampled=0;
 for(std::size_t at=1;at<count;){
  const uint32_t instruction=words[at];const unsigned opcode=instruction&0xffffu;
  if(opcode==0xffffu){
   if(instruction!=0xffffu||at+1!=count)return {Reason::Malformed,~0u};
   if(!tables&&declared==1u&&declared2D==1u&&sampled==1u&&!duplicateDeclarations)
    result.singleTexture0=true;
   if(result.reason!=Reason::Resolved)return result;
   const unsigned bit=1u<<result.slot;
   if(duplicateDeclarations&bit)return {Reason::Ambiguous,~0u};
   if(!(declared2D&bit)||!(sampled&bit))return {Reason::Missing,~0u};
   return result;
  }
  if(opcode==0xfffeu){
   const std::size_t length=(instruction>>16)&0x7fffu;
   if((instruction&0x80000000u)||length>count-at-1)return {Reason::Malformed,~0u};
   if(length&&words[at+1]==0x42415443u){
    if(++tables>1)return {Reason::Ambiguous,~0u};
    result=detail::table(reinterpret_cast<const unsigned char*>(words+at+2),(length-1)*4,version);
   }
   at+=length+1;continue;
  }
  const unsigned length=(instruction>>24)&15u;
  if((instruction&0x80000000u)||opcode>96||length>count-at-1)return {Reason::Malformed,~0u};
  if(opcode==31){ // DCL: usage/texture type followed by destination register.
   if(length!=2||(instruction&0x10000000u))return {Reason::Malformed,~0u};
   unsigned slot=0;if(detail::register_type(words[at+2])==10){
    if(!detail::sampler(words[at+2],slot))return {Reason::Malformed,~0u};
    const unsigned bit=1u<<slot;duplicateDeclarations|=declared&bit;declared|=bit;
    if(((words[at+1]>>27)&15u)==2)declared2D|=bit;
   }
  }else if(opcode==66||opcode==93||opcode==95){ // TEX, TEXLDD, TEXLDL.
   if((instruction&0x10000000u)||length!=(opcode==93?5u:3u))return {Reason::Unsupported,~0u};
   unsigned slot=0;if(!detail::sampler(words[at+3],slot))return {Reason::Malformed,~0u};sampled|=1u<<slot;
  }
  at+=std::size_t(length)+1;
 }
 return {Reason::Malformed,~0u};
}
inline Resolution resolve(std::nullptr_t,std::size_t) noexcept {return {Reason::Malformed,~0u};}
}
