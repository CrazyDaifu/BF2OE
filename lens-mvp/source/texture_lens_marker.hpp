#pragma once
#include <stdint.h>
#include "shader_sampler_binding.hpp"
namespace bf2oe_texture_marker {
constexpr unsigned MaxName=512,MaxTextures=64;
enum class Status:unsigned {Unsupported,Unmarked,Marked};
enum class Reason:unsigned {None,NoScope,Renderer,Geometry,Material,VectorLayout,WrapperType,StringLayout,NameTooLong,ReadFault,Changed,BindingUnknown,BindingMismatch,SamplerUnknown,ShaderChanged};
struct Result {Status status=Status::Unsupported;Reason reason=Reason::NoScope;unsigned length=0;uint32_t nativeTextureId=0,bindingTextureId=0,bindingShaderId=0,sampler0TextureId=0;unsigned bindingSampler=~0u;bool sampler0Evaluated=false;bf2oe_shader_sampler::Reason samplerResolution=bf2oe_shader_sampler::Reason::Unavailable;char name[MaxName]{};};
inline void forget(Result& result){result.status=Status::Unsupported;result.reason=Reason::NoScope;result.length=0;result.nativeTextureId=0;result.bindingTextureId=0;result.bindingShaderId=0;result.sampler0TextureId=0;result.bindingSampler=~0u;result.sampler0Evaluated=false;result.samplerResolution=bf2oe_shader_sampler::Reason::Unavailable;result.name[0]=0;}
inline unsigned char lower(unsigned char c){return c>='A'&&c<='Z'?static_cast<unsigned char>(c+32):c;}
inline bool matches(const char* text,unsigned length){
 if(!text||!length||length>=MaxName)return false;
 // Validate the complete bounded native name before accepting any occurrence.
 for(unsigned i=0;i<length;++i)if(!text[i])return false;
 static const char marker[]="bf2oelens";constexpr unsigned n=sizeof(marker)-1;
 if(length<n)return false;
 // The marker may appear anywhere; separators, suffixes and extensions do not constrain it.
 for(unsigned start=0;start<=length-n;++start){
  unsigned i=0;for(;i<n;++i)if(lower(static_cast<unsigned char>(text[start+i]))!=static_cast<unsigned char>(marker[i]))break;
  if(i==n)return true;
 }
 return false;
}
inline unsigned canonical_length(const Result& value){
 unsigned n=value.length;if(n>=4&&n<MaxName&&value.name[n-4]=='.'&&lower(static_cast<unsigned char>(value.name[n-3]))=='d'&&lower(static_cast<unsigned char>(value.name[n-2]))=='d'&&lower(static_cast<unsigned char>(value.name[n-1]))=='s')n-=4;return n;
}
// Unmarked transition glass only. Asset names never replace current sampler proof.
inline bool scope_glass(const Result& value){
 const unsigned n=canonical_length(value);
 if(value.status!=Status::Unmarked||value.reason!=Reason::None||!n||n>=MaxName)return false;
 unsigned begin=n;
 while(begin&&value.name[begin-1]!='/'&&value.name[begin-1]!='\\')--begin;
 const auto leaf=[&](const char* name,unsigned length){
    if(n-begin!=length)return false;
    for(unsigned i=0;i<length;++i)if(lower(value.name[begin+i])!=name[i])return false;
    return true;
 };
 return leaf("scope_glass",11)||leaf("scopeglass",10)||leaf("optic_glass",11);
}
inline bool current_binding(const Result& value){
 return value.reason==Reason::None&&(value.status==Status::Marked||value.status==Status::Unmarked)&&
    value.nativeTextureId&&value.nativeTextureId==value.bindingTextureId&&value.bindingShaderId;
}
enum class OpticRole { None, Main, Near, Side };
inline OpticRole optic_role_hint(const Result& value){
 const unsigned n=canonical_length(value);
 if(n>=MaxName)return OpticRole::None;
 auto suffix_matches=[&](const char* suffix,unsigned length){
    if(n<=length)return false;
    for(unsigned i=0;i<length;++i)
        if(lower(static_cast<unsigned char>(value.name[n-length+i]))!=suffix[i])return false;
    return true;
 };
 constexpr char main[]="_bf2oelens_main",near[]="_bf2oelens_near",side[]="_bf2oelens_side";
 if(suffix_matches(side,sizeof(side)-1))return OpticRole::Side;
 if(suffix_matches(main,sizeof(main)-1))return OpticRole::Main;
 if(suffix_matches(near,sizeof(near)-1))return OpticRole::Near;
 return OpticRole::None;
}
inline bool same_asset_name(const Result& a,const Result& b){
 if(!matches(a.name,a.length)||!matches(b.name,b.length))return false;
 const unsigned n=canonical_length(a);if(n!=canonical_length(b))return false;
 for(unsigned i=0;i<n;++i){const unsigned char x=lower(static_cast<unsigned char>(a.name[i])),y=lower(static_cast<unsigned char>(b.name[i]));if((x=='\\'?'/':x)!=(y=='\\'?'/':y))return false;}return true;
}
inline const char* reason_name(Reason r){switch(r){
 case Reason::None:return "none";case Reason::NoScope:return "scope_unavailable";case Reason::Renderer:return "renderer_unsupported";
 case Reason::Geometry:return "geometry_unsupported";case Reason::Material:return "material_unsupported";case Reason::VectorLayout:return "texture_vector_unsupported";
 case Reason::WrapperType:return "texture_wrapper_unsupported";case Reason::StringLayout:return "texture_name_layout_invalid";case Reason::NameTooLong:return "texture_name_too_long";
 case Reason::ReadFault:return "texture_name_read_fault";case Reason::Changed:return "current_material_changed";
 case Reason::BindingUnknown:return "texture1_binding_unavailable";case Reason::BindingMismatch:return "texture1_binding_mismatch";case Reason::SamplerUnknown:return "texture1_diffuse_sampler_unresolved";case Reason::ShaderChanged:return "current_pixel_shader_changed";}
 return "unsupported";
}
// Reader supplies guarded current-scope reads. No source address escapes Result.
// expectedTexture must be a freshly retained GetTexture(resolved diffuse sampler) result, or zero to
// obtain only the owned name before the binding query. A zero is never Marked.
template<class Reader> Result read(Reader& mem,uint32_t renderer,uint32_t geometry,uint32_t record,uint32_t expectedTexture){
 Result out;out.reason=Reason::Renderer;if(!renderer)return out;
 uint32_t v=0,parent=0,material=0,begin=0,end=0,capacityEnd=0,wrapper=0,texture=0,length=0,capacity=0,data=0;
 auto word=[&](uint32_t address,uint32_t& value){if(!address||address>0xfffffffbu||!mem.read(address,&value,4)){out.reason=Reason::ReadFault;return false;}return true;};
 out.reason=Reason::Geometry;
 if(!geometry||geometry>0xfffffe9fu||!word(record,v)||v!=geometry||!word(geometry,v)||v!=renderer+0x21A6CCu)return out;
 if(!word(geometry+8,parent)||!parent||parent>0xffffff57u||!word(parent+0xA8,v)||v<5)return out;
 out.reason=Reason::Material;
 if(!word(geometry+12,material)||!material||material>0xffffffcfu||!word(material,v)||v!=renderer+0x220C94u)return out;
 out.reason=Reason::VectorLayout;
 if(!word(material+0x28,begin)||!word(material+0x2C,end)||!word(material+0x30,capacityEnd))return out;
 if(!begin||begin>end||end>capacityEnd||((begin|end|capacityEnd)&3u)||end-begin<4||capacityEnd-begin>MaxTextures*4u)return out;
 if(!word(begin,wrapper)||!wrapper||wrapper>0xffffff8bu)return out;
 out.reason=Reason::WrapperType;if(!word(wrapper,v)||v!=renderer+0x1DC468u)return out;
 if(!word(wrapper+8,texture)||!texture)return out;
 out.reason=Reason::StringLayout;
 if(!word(wrapper+0x6C,length)||!word(wrapper+0x70,capacity)||length>capacity||(capacity<16&&capacity!=15))return out;
 if(length>=MaxName){out.reason=Reason::NameTooLong;return out;}
 data=wrapper+0x5C;if(capacity>=16&&!word(data,data))return out;
 if(!data||data>0xffffffffu-length-1u){out.reason=Reason::StringLayout;return out;}
 if(!mem.read(data,out.name,length+1u)){out.reason=Reason::ReadFault;return out;}
 if(out.name[length]!=0){out.reason=Reason::StringLayout;return out;}
 for(unsigned i=0;i<length;++i)if(!out.name[i]){out.reason=Reason::StringLayout;return out;}
 out.length=length;out.reason=Reason::Changed;
 if(!word(geometry+12,v)||v!=material||!word(material+0x28,v)||v!=begin||!word(material+0x2C,v)||v!=end||!word(begin,v)||v!=wrapper||!word(wrapper+8,v)||v!=texture)return out;
 out.nativeTextureId=texture;out.bindingTextureId=expectedTexture;
 if(!matches(out.name,length)){out.status=Status::Unmarked;out.reason=Reason::None;return out;}
 out.reason=expectedTexture?Reason::BindingMismatch:Reason::BindingUnknown;
 if(texture!=expectedTexture)return out;
 out.status=Status::Marked;out.reason=Reason::None;return out;
}
}
