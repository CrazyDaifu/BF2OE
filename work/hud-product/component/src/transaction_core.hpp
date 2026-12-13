#pragma once
// Portable transaction engine. Backend operations must not throw. Windows backend
// catches access faults locally. No allocation, containers, CRT, or OS enumeration.
namespace hudtx {
// Deliberately not a catch-all: C++ EH, stack overflow, illegal instruction,
// breakpoints and other faults must continue their exception search.
constexpr bool ExpectedMemoryAccessFault(unsigned long code) {
 return code==0xC0000005UL || code==0xC0000006UL; // AV, IN_PAGE_ERROR
}

template<class PlanT,class Backend> bool ExecutePatchSet(const PlanT& plan,bool install,Backend& b,bool& poisoned) {
 unsigned touched=0;
 for(unsigned i=0;i<plan.count;++i)b.reset(i);
 bool success=true;
 for(unsigned i=0;i<plan.count;++i) {
  if(!b.writable(i,true)){success=false;break;}
  touched=i+1; // includes interrupted/partial copy
  if(!b.write(i,install)||!b.restore(i)||!b.flush(i)){success=false;break;}
 }
 if(success)return true;
 b.preserveError();
 while(touched) {
  unsigned i=--touched;
  if(!b.writable(i,false)){poisoned=true;continue;}
  if(!b.write(i,!install))poisoned=true;
  if(!b.restore(i))poisoned=true;
  if(!b.flush(i))poisoned=true;
 }
 return false;
}
}
