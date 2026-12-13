#pragma once
#include "native_predicate_code.hpp"
#include "wide_picture_native_verify.hpp"
#include <cstdint>

// Experimental value-only proof for native read-only Show predicates.
// It does not invoke a predicate, calculate its result, authorize a HUD move,
// store input values after return, or make observations across frames.
namespace fadepredicate {
enum class Failure : uint32_t { None, Invalid, Limit, Cycle, Read, UnknownMethod, NativeCode, Changed };
struct Result { bool safe=false; Failure failure=Failure::Invalid; unsigned nodes=0,methods=0; };
enum class Kind : uint32_t { Binary, Unary, BoundBool, LiteralBool };
struct Node {uint32_t object,vptr,method,first,second,value;Kind kind;};

template<class Read> bool verifyCode(uint32_t exe,Kind kind,Read& read)noexcept {
 using namespace fadepredicate_native;
 switch(kind){
  case Kind::Binary:return widepicture::matchesWideNativeRange(exe,AndRva,AndBytes,AndRelocs,5,read);
  case Kind::Unary:return widepicture::matchesWideNativeRange(exe,NotRva,NotBytes,NotRelocs,3,read);
  case Kind::BoundBool:return widepicture::matchesWideNativeRange(exe,BoundBoolRva,BoundBoolBytes,BoundBoolRelocs,2,read);
  case Kind::LiteralBool:return widepicture::matchesWideNativeRange(exe,LiteralBoolRva,LiteralBoolBytes,LiteralBoolRelocs,2,read);
 }
 return false;
}
template<class Read> Result inspect(uint32_t root,uint32_t exe,Read& read)noexcept {
 enum { Limit=64,Depth=24 };
 Result out;auto fail=[&](Failure f){out.failure=f;return out;};
 if(!root||root>UINT32_MAX-15||!exe||exe>UINT32_MAX-0x42e990u)return fail(Failure::Invalid);
 struct Pending {uint32_t object;unsigned depth;};Pending pending[Limit];Node nodes[Limit];unsigned n=1,count=0,mask=0;
 pending[0]={root,1};
 while(n){const Pending p=pending[--n];if(!p.object||p.object>UINT32_MAX-15||p.depth>Depth||count==Limit)return fail(Failure::Limit);
  for(unsigned i=0;i<count;++i)if(nodes[i].object==p.object)return fail(Failure::Cycle);
  Node node{};node.object=p.object;
  if(!read(node.object,node.vptr)||!node.vptr||node.vptr>UINT32_MAX-0x5fu||!read(node.vptr+0x5c,node.method))return fail(Failure::Read);
  using namespace fadepredicate_native;
  if(node.method==exe+AndRva)node.kind=Kind::Binary;
  else if(node.method==exe+NotRva)node.kind=Kind::Unary;
  else if(node.method==exe+BoundBoolRva)node.kind=Kind::BoundBool;
  else if(node.method==exe+LiteralBoolRva)node.kind=Kind::LiteralBool;
  else return fail(Failure::UnknownMethod);
  const unsigned bit=1u<<unsigned(node.kind);
  if(!(mask&bit)){if(!verifyCode(exe,node.kind,read))return fail(Failure::NativeCode);mask|=bit;++out.methods;}
  if(!read(node.object+8,node.first))return fail(Failure::Read);
  if(node.kind==Kind::Binary){if(!read(node.object+12,node.second))return fail(Failure::Read);}
  if((node.kind==Kind::Binary&&(!node.first||!node.second))||
     (node.kind==Kind::Unary&&!node.first))return fail(Failure::Invalid);
  else if(node.kind==Kind::BoundBool){if(!node.first||node.first>UINT32_MAX-3||!read(node.first,node.value))return fail(Failure::Read);node.value&=255u;}
  else if(node.kind==Kind::LiteralBool)node.value=node.first&255u;
  nodes[count++]=node;out.nodes=count;
  if(node.kind==Kind::Binary&&node.second){if(n==Limit)return fail(Failure::Limit);pending[n++]={node.second,p.depth+1};}
  if((node.kind==Kind::Binary||node.kind==Kind::Unary)&&node.first){if(n==Limit)return fail(Failure::Limit);pending[n++]={node.first,p.depth+1};}
 }
 // Re-read object identities, graph links and only the low bool byte. An input
 // changing during inspection causes refusal; the byte is never logged.
 for(unsigned i=0;i<count;++i){const Node& p=nodes[i];uint32_t v=0,method=0,a=0,b=0;
  if(!read(p.object,v)||!v||v>UINT32_MAX-0x5fu||!read(v+0x5c,method)||!read(p.object+8,a))return fail(Failure::Read);
  if(v!=p.vptr||method!=p.method||a!=p.first)return fail(Failure::Changed);
  if(p.kind==Kind::Binary){if(!read(p.object+12,b))return fail(Failure::Read);if(b!=p.second)return fail(Failure::Changed);}
  else if(p.kind==Kind::BoundBool){if(!read(p.first,b))return fail(Failure::Read);if((b&255u)!=p.value)return fail(Failure::Changed);}
  else if(p.kind==Kind::LiteralBool&&((a&255u)!=p.value))return fail(Failure::Changed);
 }
 // A changed code range between traversal and closure also fails closed.
 for(unsigned i=0;i<4;++i)if(mask&(1u<<i))if(!verifyCode(exe,Kind(i),read))return fail(Failure::NativeCode);
 out.safe=true;out.failure=Failure::None;return out;
}
}
