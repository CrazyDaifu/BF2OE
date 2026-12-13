#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <stdexcept>
#include <cstring>

// Read-only ACP2 observer for an ALREADY CLAIMED lane. No operation here can
// bind, acquire, claim, stop, retire or release. A snapshot is not a lease.
namespace bf2oe_owner_snapshot {
inline void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
struct Expected {
 uint32_t targetPid=0;uint64_t targetCreation=0;
 uint32_t session[4]{},lease[2]{},lane=0,ownerPid=0;uint64_t ownerCreation=0;
};
struct Snapshot { uint32_t w[24]; };
struct Packet { uint32_t w[32]; };
struct Authority { Expected expected;Snapshot snapshot; };
static_assert(sizeof(Snapshot)==96&&sizeof(Packet)==128,"ACP2/AIL2 wire layout");
inline uint64_t decimal(const std::string& text,uint64_t maximum) {
 require(!text.empty(),"empty AIL2 decimal");uint64_t value=0;
 for(char c:text){require(c>='0'&&c<='9',"invalid AIL2 decimal");uint64_t digit=unsigned(c-'0');require(digit<=maximum&&value<=(maximum-digit)/10,"AIL2 decimal overflow");value=value*10+digit;}
 return value;
}
inline void words(const std::string& text,uint32_t* out,size_t count){
 size_t at=0;for(size_t i=0;i<count;++i){const size_t comma=text.find(',',at);require((i+1==count)==(comma==std::string::npos),"AIL2 token width");const size_t end=comma==std::string::npos?text.size():comma;out[i]=uint32_t(decimal(text.substr(at,end-at),UINT32_MAX));at=end+1;}
}
inline void validate(const Expected& e){
 require(e.targetPid&&e.targetCreation&&e.ownerPid&&e.ownerCreation&&e.lane<2,"AIL2 owner identity");
 require((e.session[0]||e.session[1])&&(e.session[2]||e.session[3])&&(e.lease[0]||e.lease[1]),"AIL2 zero token");
}
inline Packet request(const Expected& e,uint32_t id){
 validate(e);require(id!=0,"ACP2 zero correlation");Packet p{};
 p.w[0]=0x32504341;p.w[1]=2;p.w[2]=128;p.w[3]=1;p.w[4]=id;
 for(unsigned i=0;i<4;++i)p.w[5+i]=e.session[i];for(unsigned i=0;i<2;++i)p.w[9+i]=e.lease[i];
 p.w[13]=e.lane;p.w[14]=e.ownerPid;p.w[15]=uint32_t(e.ownerCreation);p.w[16]=uint32_t(e.ownerCreation>>32);
 p.w[17]=1; // Op1 exact claimed-lane observation under the main owner gate.
 p.w[18]=e.targetPid;p.w[19]=uint32_t(e.targetCreation);p.w[20]=uint32_t(e.targetCreation>>32);return p;
}
inline void check(const Snapshot& s,const Expected& e,uintptr_t module,bool admission){
 validate(e);require(s.w[0]==0x324c4941&&s.w[1]==2&&s.w[2]==96&&s.w[3]==2,"AIL2 snapshot ABI");
 require(module&&module<=UINT32_MAX&&s.w[4]==module&&s.w[18]==module&&s.w[19]==0,"AIL2 ordinary owned module debt");
 for(unsigned i=0;i<4;++i)require(s.w[8+i]==e.session[i],"AIL2 incarnation/session changed");
 for(unsigned i=0;i<2;++i)require(s.w[12+i]==e.lease[i],"AIL2 lease changed");
 require(s.w[16+e.lane]>0&&!(s.w[15]&(1u<<e.lane)),"AIL2 claimed lane retired");
 if(admission)require(s.w[7]==4&&!s.w[14],"AIL2 map stopped/not ready");
}
inline Snapshot response(const Packet& reply,const Packet& sent,const Expected& e,uintptr_t module,bool admission){
 for(unsigned i=0;i<5;++i)require(reply.w[i]==sent.w[i],"ACP2 reply correlation");
 require(reply.w[5]==0&&reply.w[30]==0&&reply.w[31]==0,"ACP2 claimed owner rejected");Snapshot s{};std::memcpy(&s,reply.w+6,96);check(s,e,module,admission);return s;
}
}
