#pragma once
#include "math/position_contract.hpp"
#include <cstring>
// Standalone copy of the portable certificate; no external package dependency.
// Memory readers use the existing bool operator()(uint32_t,uint32_t&) SEH leaf.
namespace hudbatchmath {
struct Source {
 uint32_t renderer=0,camera=0,mode=0,dirty=0,domainSites=0;
 uint64_t epoch=0;
 float width=0,height=0,nearPlane=0,farDistance=0;
 hudmath::Matrix world{},view{},projection{};
};
enum class Reason : uint32_t { Admitted, SourceRead, EmissionMissing, EmissionChanged,
 GenerationMismatch, ViewportMissing, BindingMissing, LayoutMissing, MathRejected, Count };
constexpr uint32_t ReasonCount=static_cast<uint32_t>(Reason::Count);
constexpr uint32_t NativeDomainMask=0x7ffu;
template<class R> bool readFloat(R& read,uint32_t address,float& value) {
 uint32_t bits=0;if(!read(address,bits))return false;std::memcpy(&value,&bits,4);return true;
}
template<class R> bool readMatrix(R& read,uint32_t address,hudmath::Matrix& value) {
 if(address>0xffffffffu-63)return false;
 for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)if(!readFloat(read,address+16*i+4*j,value[i][j]))return false;
 return true;
}
template<class R> bool captureSource(R& read,uint32_t module,uint32_t renderer,uint64_t epoch,Source& out) {
 out={};Source s;uint32_t v=0,cameraAgain=0;
 if(!epoch||!module||module>0xffffffffu-0x300000||!renderer||renderer>0xffffffffu-0xfc||
 !read(renderer,v)||v!=module+0x1e0468||!read(renderer+0xf8,s.camera)||!s.camera||s.camera>0xffffffffu-0x42c||
 !read(s.camera,v)||v!=module+0x21c968||!read(s.camera+0x18,s.mode)||!read(s.camera+0x428,s.dirty)||
 !readFloat(read,s.camera+0x28,s.nearPlane)||!readFloat(read,s.camera+0x2c,s.farDistance)||
 !readFloat(read,s.camera+0x34,s.width)||!readFloat(read,s.camera+0x38,s.height)||
 !readMatrix(read,s.camera+0x3c,s.world)||!readMatrix(read,module+0x247b18,s.view)||
 !readMatrix(read,s.camera+0x13c,s.projection)||!read(renderer+0xf8,cameraAgain)||cameraAgain!=s.camera)return false;
 s.renderer=renderer;s.epoch=epoch;out=s;return true;
}
inline bool sameSource(const Source& a,const Source& b) {
 return a.renderer==b.renderer&&a.camera==b.camera&&a.epoch==b.epoch&&a.mode==b.mode&&
 a.domainSites==b.domainSites&&a.width==b.width&&a.height==b.height&&a.nearPlane==b.nearPlane&&a.farDistance==b.farDistance&&
 a.world==b.world&&a.view==b.view&&a.projection==b.projection&&!(a.dirty&1)&&!(b.dirty&1);
}
struct Emission {
 Source source{};uint64_t generation=0;uint32_t covered=0;bool valid=false;
 void reset(){*this={};}
 // Call on every interval, even unknown/unselected; provenance independently gates.
 void observe(uint64_t gen,uint32_t oldCount,uint32_t newCount,const Source* current) {
   if(oldCount==0){reset();generation=gen;valid=gen&&current&&current->epoch&&!(current->dirty&1);if(current)source=*current;}
   else if(generation!=gen||covered!=oldCount||!current||!sameSource(source,*current))valid=false;
   if(!newCount||newCount<=oldCount||(newCount-oldCount!=3&&newCount-oldCount!=6))valid=false;
   covered=newCount;
 }
};
struct DrawEvidence {
 bool viewportObserved=false,bindingObserved=false,layoutObserved=false;
 uint64_t target=0;
 uint32_t x=0,y=0,width=0,height=0,targetWidth=0,targetHeight=0;
 uint32_t layoutState=0; // 1 must be positively observed OFF; 0 unknown, 2 active.
 hudmath::Semantics semantics=hudmath::Semantics::Unknown;
 hudmath::Matrix boundWorld{},boundView{},boundProjection{};
};
struct Certificate {
 Reason reason=Reason::SourceRead;hudmath::Failure mathFailure=hudmath::Failure::MissingObservation;
 hudmath::Matrix rows{};explicit operator bool()const{return reason==Reason::Admitted;}
};
// Match the emitted source to this draw and combine it with the actual final
// viewport. Callers still own layout, geometry and source-matrix policy.
inline Reason snapshotForDraw(const Emission& emission,uint64_t generation,uint32_t count,
 const Source* source,const DrawEvidence& evidence,hudmath::Snapshot& live) {
 if(!source)return Reason::SourceRead;
 if(!emission.valid)return Reason::EmissionMissing;
 if(emission.generation!=generation||emission.covered!=count)return Reason::GenerationMismatch;
 if(!sameSource(emission.source,*source))return Reason::EmissionChanged;
 if(!evidence.viewportObserved)return Reason::ViewportMissing;
 live.renderer=source->renderer;live.camera=source->camera;live.contextEpoch=source->epoch;
 live.mode=source->mode;live.dirtyFlags=source->dirty;live.width=source->width;live.height=source->height;
 live.nearPlane=source->nearPlane;live.farDistance=source->farDistance;
 live.world=source->world;live.view=source->view;live.projection=source->projection;
 live.target=evidence.target;live.viewportX=evidence.x;live.viewportY=evidence.y;
 live.viewportWidth=evidence.width;live.viewportHeight=evidence.height;live.targetWidth=evidence.targetWidth;live.targetHeight=evidence.targetHeight;
 live.layoutState=source->domainSites==NativeDomainMask?1:0;
 return Reason::Admitted;
}
inline Certificate certify(const Emission& emission,uint64_t generation,uint32_t count,
 const Source* source,const DrawEvidence& evidence,hudlayoutplan::Viewport* viewport=nullptr) {
 // Call-local pure value only; Certificate also belongs to the diagnostic wire.
 if(viewport)*viewport={};
 Certificate c;hudmath::Snapshot live;
 c.reason=snapshotForDraw(emission,generation,count,source,evidence,live);
 if(c.reason!=Reason::Admitted)return c;
 if(live.layoutState!=1){c.reason=Reason::LayoutMissing;return c;}
 live.semantics=evidence.semantics;
 live.boundWorld=evidence.boundWorld;live.boundView=evidence.boundView;live.boundProjection=evidence.boundProjection;
 // Native source compatibility was checked above. Policy intentionally targets
 // the final actual viewport; no claim that producer-time D3D state was queried.
 auto result=hudmath::evaluate(live,live,hudmath::Target::CenteredHeightPreservingTicks);
 c.mathFailure=result.failure;c.rows=result.rows;c.reason=result?Reason::Admitted:Reason::MathRejected;
 if(viewport&&result)*viewport=result.plan.viewport;
 return c;
}
// Checks the actual known global-layout modification sites, not configuration
// intent. Requires the host's exact stock executable/native-path live manifest.
// The one overlapping site accepts ONLY this diagnostic's known owned detour.
template<class R,class B> uint32_t captureNativeLayoutSites(R& read,B& byte,uint32_t exe,uint32_t ownedEntryTarget) {
 if(!exe||exe>0xffffffffu-0x610000)return 0;
 struct Site{uint32_t rva;unsigned n;unsigned char bytes[7];};
 static const Site sites[]={
 {0x37d178,6,{0xd9,0x86,0x80,0x07,0,0}}, {0x37d1ec,6,{0xd9,0x86,0x80,0x07,0,0}},
 {0x42d315,5,{0x8b,0x03,0x52,0x8b,0xcb}}, {0x42d386,5,{0x8b,0x16,0x53,0x8b,0xce}},
 {0x3c1e6e,5,{0x8b,0x45,0x10,0xd9,0}}, {0x3ad488,5,{0x68,0,0,0x48,0x44}},
 {0x352b53,7,{0xc7,0x45,0x0c,0,0,0x48,0x44}}, {0x352b91,7,{0xc7,0x45,0xf8,0,0,0xc8,0xc3}}};
 uint32_t mask=0;
 for(unsigned i=0;i<8;++i){bool ok=true;uint32_t v=0;
  for(unsigned j=0;j<sites[i].n;++j)if(!byte(exe+sites[i].rva+j,v)||v!=sites[i].bytes[j]){ok=false;break;}
  if(!ok&&i==3&&ownedEntryTarget&&byte(exe+sites[i].rva,v)&&v==0xe9){uint32_t displacement=0;
   ok=read(exe+sites[i].rva+1,displacement)&&uint32_t(exe+sites[i].rva+5+displacement)==ownedEntryTarget;}
  if(ok)mask|=1u<<i;
 }
 const uint32_t nativeSlots[]={0x4358b0,0x4358f0,0x435940};
 for(unsigned i=0;i<3;++i){uint32_t v=0;if(read(exe+0x537820+4*i,v)&&v==exe+nativeSlots[i])mask|=1u<<(8+i);}
 return mask;
}
struct Sample { bool present=false,multiProducer=false;uint32_t field=0,fieldMask=0;uint64_t generation=0;Source source{};DrawEvidence evidence{};Certificate certificate{}; };
struct Recorder {
 uint64_t counts[ReasonCount]{};Sample first[ReasonCount]{},admittedFields[4]{};
 void record(uint32_t field,uint64_t generation,const Source* source,const DrawEvidence& evidence,const Certificate& certificate,uint32_t fieldMask=0,bool multiProducer=false){
  const uint32_t reason=static_cast<uint32_t>(certificate.reason);if(reason>=ReasonCount)return;
  if(counts[reason]!=~uint64_t(0))++counts[reason];
  Sample sample;sample.present=true;sample.field=field;sample.fieldMask=fieldMask;sample.multiProducer=multiProducer;sample.generation=generation;if(source)sample.source=*source;sample.evidence=evidence;sample.certificate=certificate;
  if(!first[reason].present)first[reason]=sample;
  if(certificate&&!multiProducer&&field<4&&!admittedFields[field].present)admittedFields[field]=sample;
 }
};
} // namespace hudbatchmath
