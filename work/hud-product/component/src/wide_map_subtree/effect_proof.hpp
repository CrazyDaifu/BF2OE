#pragma once
#include "compass_proof.hpp"
#include "../partial_alpha_contract.hpp"
#include <cmath>

// Only the local conditions for candidate traversal. This cannot establish a
// Map association or authorize changing a parent argument by itself.
namespace candidate_effect {
struct Wrapper {uint32_t node=0,vptr=0,draw=0,sibling=0,callback=0,object=0;partialalpha::Effect effect{};};
struct Show {uint32_t node=0,vptr=0,draw=0,child=0,alpha=0;};
template<class Read> bool show(uint32_t node,uint32_t exe,Read& read,Show& out)noexcept {
 out={};if(!node||node>UINT32_MAX-0x17||!exe||exe>UINT32_MAX-0x538720)return false;
 uint32_t v=0,draw=0,child=0,bits=0;float a=0;
 if(!read(node,v)||!v||v>UINT32_MAX-0x57||!read(v+0x54,draw)||draw!=exe+0x435df0||
    !read(node+4,child)||!read(node+0x14,bits))return false;
 std::memcpy(&a,&bits,4);
 // Partial alpha may invoke an arbitrary predicate; defer to a later proof.
 if(!std::isfinite(a)||(a>0.f&&a<1.f))return false;
 out={node,v,draw,child,bits};return true;
}
template<class Read> bool sameShow(const Show& expected,uint32_t exe,Read& read)noexcept {
 Show now;return show(expected.node,exe,read,now)&&std::memcmp(&now,&expected,sizeof now)==0;
}
template<class Read> bool wrapper(uint32_t node,uint32_t exe,Read& read,Wrapper& out)noexcept {
 out={};if(!node||node>UINT32_MAX-11||!exe||exe>UINT32_MAX-0x42c4e0)return false;
 uint32_t v=0,d=0,s=0,c=0,e=0;
 if(!read(node,v)||!v||v>UINT32_MAX-0x6b||!read(v+0x54,d)||
    (d!=exe+0x42c240&&d!=exe+0x42c4e0)||!read(v+0x68,c)||c!=exe+0xd2ab0||
    !read(node+4,s)||!read(node+8,e))return false;
 partialalpha::Effect stamp{};
 if(e&&!partialalpha::capture(e,exe,read,stamp))return false;
 out={node,v,d,s,c,e,stamp};return true;
}
template<class Read> bool sameWrapper(const Wrapper& expected,uint32_t exe,Read& read)noexcept {
 Wrapper now;if(!wrapper(expected.node,exe,read,now))return false;
 return now.vptr==expected.vptr&&now.draw==expected.draw&&now.sibling==expected.sibling&&
        now.callback==expected.callback&&now.object==expected.object&&
        (!expected.object||partialalpha::recheck(expected.effect,read));
}
template<class Read> bool code(uint32_t exe,bool hasBar,Read& read)noexcept {
 using namespace compass_candidate_native;
 return partialalpha::verifyPartialCode(exe,hasBar,read)&&
  widepicture::matchesWideNativeRange(exe,ColorWrapperRva,ColorWrapperBytes,ColorWrapperRelocs,ColorWrapperCount,read);
}
}
