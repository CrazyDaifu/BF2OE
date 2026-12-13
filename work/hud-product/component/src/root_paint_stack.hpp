#pragma once
#include <cstdint>
namespace hudpaintstack {
// Reporting only: a matching System::paint return proves a current call-chain
// ancestor and its arguments; currentRoot is sampled, not a root-at-entry proof.
enum class Status : uint32_t { Unknown, Match, NoMatch, ArgumentMismatch, InvalidChain, ReadFault, RootChanged, Limit };
struct Evidence { Status status=Status::Unknown;uint32_t frames=0,frame=0,paintFrame=0,system=0,currentRoot=0; };
template<class Read> Evidence scan(uint32_t start,uint32_t low,uint32_t high,uint32_t returnPC,uint32_t system,uint32_t currentRoot,Read& read) noexcept {
 Evidence out;out.system=system;out.currentRoot=currentRoot;
 if(!start||!returnPC||!system||!currentRoot||low>=high||system>UINT32_MAX-0x28u)return out;
 auto contains=[&](uint32_t p,uint32_t bytes){return !(p&3u)&&p>=low&&p<=high&&bytes<=high-p;};
 uint32_t root=0;if(!read(system+0x18,root)){out.status=Status::ReadFault;return out;}
 if(root!=currentRoot){out.status=Status::RootChanged;return out;}
 uint32_t frame=start;
 for(unsigned i=0;i<128;++i){
  if(!contains(frame,8)){out.status=Status::InvalidChain;return out;}
  uint32_t next=0,ret=0;if(!read(frame,next)||!read(frame+4,ret)){out.status=Status::ReadFault;return out;}
  ++out.frames;
  if(ret==returnPC){
   // 82A240 establishes EBP; the virtual root paint callee has five stdcall
   // arguments: System, System+28, System+4, zero, &callerEBP[-1c].
   if(!contains(frame,28)||!contains(next,8)||next<frame+28||next-low<0x1c){out.status=Status::InvalidChain;return out;}
   uint32_t args[5]{};for(unsigned j=0;j<5;++j)if(!read(frame+8+4*j,args[j])){out.status=Status::ReadFault;return out;}
   if(args[0]!=system||args[1]!=system+0x28||args[2]!=system+4||args[3]!=0||args[4]!=next-0x1c){out.status=Status::ArgumentMismatch;return out;}
   if(!read(system+0x18,root)){out.status=Status::ReadFault;return out;}
   if(root!=currentRoot){out.status=Status::RootChanged;return out;}
   // Only the innermost System paint is reported. A nested paint on another
   // System cannot be mistaken for its outer caller's producer association.
   out.frame=frame;out.paintFrame=next;out.status=Status::Match;return out;
  }
  if(!next)break;
  if(next<=frame||!contains(next,8)){out.status=Status::InvalidChain;return out;}
  frame=next;
  if(i==127){out.status=Status::Limit;return out;}
 }
 out.status=Status::NoMatch;return out;
}
}
