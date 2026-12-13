#pragma once
#include <cstdint>
namespace hudcapture {
// Two traversals; a final buffered draw may arrive after native scope exit.
struct GroupCapture {
 static constexpr unsigned MaxGroups=2,MaxDraws=32,MaxVertices=1024,MaxSnapshots=8;
 enum Fault : unsigned {Limit=1,Missing=2,State=4,Upload=8,Io=16};
 uint32_t root=0,frame=0,serial=0,produced=0,captured=0,draws=0,loggedVertices=0,faults=0;
 uint32_t used[MaxGroups]{};unsigned groups=0;bool active=false,closed=false;
 bool available(uint32_t node)const noexcept {if(active||groups==MaxGroups)return false;for(unsigned i=0;i<groups;++i)if(used[i]==node)return false;return true;}
 bool begin(uint32_t node,uint32_t nativeFrame)noexcept {if(!available(node))return false;used[groups++]=node;root=node;frame=nativeFrame;serial=groups;
  produced=captured=draws=loggedVertices=faults=0;active=true;closed=false;return true;}
 void production(unsigned count)noexcept {if(active&&!closed){if(produced>UINT32_MAX-count)faults|=Limit;else produced+=count;}}
 bool reserve(unsigned batchVertices,unsigned groupVertices)noexcept {
  if(!active||!groupVertices)return false;
  if(captured>produced||groupVertices>produced-captured){faults|=Missing;return false;}
  captured+=groupVertices;
  if(draws==MaxDraws||batchVertices>MaxVertices-loggedVertices){faults|=Limit;return false;}
  ++draws;loggedVertices+=batchVertices;return true;
 }
 void exit(uint32_t node,uint32_t nativeFrame)noexcept {if(active&&root==node&&frame==nativeFrame)closed=true;}
 bool ready()const noexcept{return active&&closed&&(captured==produced||(faults&Limit));}
 bool complete()const noexcept{return ready()&&produced&&draws&&!faults;}
 void abandon()noexcept {if(active){faults|=Missing;closed=true;}}
 void finish()noexcept {active=false;}
};
}
