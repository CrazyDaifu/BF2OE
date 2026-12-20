#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <algorithm>
namespace bf2oe_live {
struct Window { uint32_t rva; const unsigned char* bytes; size_t size; const uint32_t* relocations; size_t relocationCount; };
struct Image { uint32_t bytes, preferredBase; const Window* windows; size_t count;
 uint32_t timestamp,entryRva,sectionCount,headerBytes,optionalHeaderBytes,finalBuildRva; };
struct Config { uint32_t rva,bytes,version,magic,parentOffset,childOffset,debugOffset; };
struct SessionApi { uint32_t version,policy,snapshotBytes,queryRva,anchorRva,bindRva,snapshotRva; };
struct Binding { uint32_t version; Config config; SessionApi sessionApi; Image product,bridge; };
struct Module { uintptr_t base; uint32_t bytes; };
struct Settings { uint32_t parent,child,debug; };
struct SessionExpectation { uint32_t moduleLow,moduleHigh,sessionLow,sessionHigh,leaseLow,leaseHigh; };
struct SessionSnapshot { uint32_t word[24]; };
static_assert(sizeof(SessionSnapshot)==96,"AIL2 snapshot ABI");
inline void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline bool bounded(uint32_t rva,size_t size,uint32_t total){return size>0&&rva<total&&size<=size_t(total-rva);}
inline uint16_t half(const unsigned char* p){uint16_t v;std::memcpy(&v,p,2);return v;}
inline uint32_t word(const unsigned char* p){uint32_t v;std::memcpy(&v,p,4);return v;}
struct MappedSection {uint32_t rva,size,flags;};
inline bool in_section(const std::vector<MappedSection>& sections,uint32_t rva,uint32_t bytes,bool executable=false){
 const MappedSection* found=nullptr;for(const auto& s:sections)if(rva>=s.rva&&bounded(rva-s.rva,bytes,s.size)){
  if(found)return false;found=&s;}
 return found&&(found->flags&0x40000000u)&&( !executable || (found->flags&0x20000000u));
}
// The trusted binding identifies this build. Unrelated settings can grow or move.
constexpr bool supported_config_abi(const Config& c) {
 return c.magic==0x32434642u && c.version!=0 && c.bytes>=20 && c.bytes<=65536 &&
        c.bytes%4==0 && c.rva%4==0;
}
constexpr bool flag_in_config(uint32_t offset,uint32_t bytes) {
 return offset>=8 && offset%4==0 && bytes>=4 && offset<=bytes-4;
}
constexpr bool supported_ai_offsets(const Config& c) {
 return flag_in_config(c.parentOffset,c.bytes) && flag_in_config(c.childOffset,c.bytes) &&
        flag_in_config(c.debugOffset,c.bytes) && c.parentOffset!=c.childOffset &&
        c.parentOffset!=c.debugOffset && c.childOffset!=c.debugOffset;
}
inline void validate(const Binding& b){
 require(b.version==3,"live binding version");const Config& c=b.config;const SessionApi& a=b.sessionApi;
 require(supported_config_abi(c),"config ABI");
 require(supported_ai_offsets(c),"config field ABI");
 require(bounded(c.rva,c.bytes,b.product.bytes),"config range");
 require(a.version==2&&a.policy==2&&a.snapshotBytes==96,"AIL2 session API ABI");
 require(b.product.preferredBase<=UINT32_MAX-b.product.bytes,"product preferred image range");
 require(b.product.timestamp&&b.product.entryRva&&b.product.sectionCount&&b.product.sectionCount<=96&&
  b.product.headerBytes&&b.product.optionalHeaderBytes==224&&bounded(b.product.finalBuildRva,96,b.product.bytes),"product final identity metadata");
 for(uint32_t rva:{a.queryRva,a.bindRva,a.snapshotRva})require(rva<b.product.bytes,"AIL2 host export RVA");
 require(a.anchorRva<b.bridge.bytes,"AIL2 verified module anchor RVA");
 require(b.product.count==3,"query and AIL2 export identity windows required");
 bool query=false,bind=false,snapshot=false;
 for(const Image* image : {&b.product,&b.bridge}){
  require(image->bytes>=4096&&image->bytes<=0x40000000&&image->count>0&&image->count<=128,"image metadata");
  require(image->timestamp&&image->entryRva&&image->sectionCount&&image->sectionCount<=96&&image->headerBytes&&image->optionalHeaderBytes==224,"PE build identity metadata");
  if(image==&b.bridge)require(image->finalBuildRva==0,"private bridge cannot carry product final identity");
  uint64_t end=0;
  for(size_t i=0;i<image->count;++i){const Window& w=image->windows[i];
   require(w.bytes&&w.size<=4096&&bounded(w.rva,w.size,image->bytes)&&w.rva>=end,"identity range");end=uint64_t(w.rva)+w.size;
   if(image==&b.product){
    require(uint64_t(w.rva)+w.size<=c.rva||uint64_t(c.rva)+c.bytes<=w.rva,"identity window overlaps mutable config");
    if(w.rva==a.queryRva)query=true;if(w.rva==a.bindRva)bind=true;if(w.rva==a.snapshotRva)snapshot=true;
    if(w.rva==a.queryRva){const uint32_t targets[]={b.product.preferredBase+c.rva,b.product.preferredBase+c.rva+4,
      b.product.preferredBase+c.rva+c.parentOffset,b.product.preferredBase+c.rva+c.childOffset,b.product.preferredBase+c.rva+c.debugOffset};
     for(size_t j=0;j<w.relocationCount;++j){const uint32_t value=word(w.bytes+w.relocations[j]);bool allowed=false;
      for(uint32_t target:targets)allowed=allowed||value==target;require(allowed,"unexpected query relocation target");}}
   }
   require(w.relocationCount<=w.size/4,"relocation count");uint64_t last=0;
   for(size_t j=0;j<w.relocationCount;++j){uint32_t r=w.relocations[j];require(r>=last&&r<=w.size&&w.size-r>=4,"relocation range");last=uint64_t(r)+4;}
  }
 }
 require(query&&bind&&snapshot,"AIL2 export identity windows mismatch");
}
template<class API> void image(API& api,Module module,const Image& expected,bool dynamicFinalImage=false){
 require(module.base<=UINT32_MAX&&module.bytes>=4096&&module.bytes<=0x40000000&&module.bytes<=UINT32_MAX-module.base,"loaded image bounds");
 if(!dynamicFinalImage)require(module.bytes==expected.bytes,"loaded fixed image bounds mismatch");
 unsigned char dos[64];api.read(module,module.base,dos,sizeof dos);require(dos[0]=='M'&&dos[1]=='Z',"loaded DOS identity");
 uint32_t pe=word(dos+60);require(bounded(pe,248,module.bytes),"loaded PE header bounds");unsigned char nt[248];api.read(module,module.base+pe,nt,sizeof nt);
 require(word(nt)==0x4550&&half(nt+4)==0x14c,"loaded PE machine identity");
 const uint32_t count=half(nt+6),timestamp=word(nt+8),optionalBytes=half(nt+20);
 require(half(nt+24)==0x10b&&optionalBytes==expected.optionalHeaderBytes&&count==expected.sectionCount,"loaded PE layout identity");
 const unsigned char* o=nt+24;const uint32_t entry=word(o+16),base=word(o+28),alignment=word(o+32);
 const uint32_t imageBytes=word(o+56),headers=word(o+60);
 require(imageBytes==module.bytes&&base==expected.preferredBase&&timestamp==expected.timestamp&&entry==expected.entryRva&&headers==expected.headerBytes,
  "loaded PE final image identity mismatch");
 require(alignment&&!(alignment&(alignment-1))&&imageBytes%alignment==0&&headers>=0x100&&headers<=imageBytes,"loaded PE alignment/headers");
 const uint32_t table=pe+24+optionalBytes;uint64_t tableEnd=uint64_t(table)+uint64_t(count)*40;
 require(tableEnd<=headers&&tableEnd<=imageBytes,"loaded PE section table bounds");
 std::vector<unsigned char> raw(size_t(count)*40);api.read(module,module.base+table,raw.data(),raw.size());std::vector<MappedSection> sections;sections.reserve(count);
 for(uint32_t i=0;i<count;++i){const unsigned char* s=raw.data()+i*40;uint32_t virtualSize=word(s+8),rva=word(s+12),rawSize=word(s+16),span=(std::max)(virtualSize,rawSize),flags=word(s+36);
  require(span&&rva>=headers&&rva%alignment==0&&bounded(rva,span,imageBytes),"loaded PE section bounds");
  for(const auto& prior:sections)require(uint64_t(rva)+span<=prior.rva||uint64_t(prior.rva)+prior.size<=rva,"overlapping PE sections");
  sections.push_back({rva,span,flags});}
 if(expected.finalBuildRva){
  require(in_section(sections,expected.finalBuildRva,96),"final build identity is outside readable mapped section");
  unsigned char record[96];api.read(module,module.base+expected.finalBuildRva,record,sizeof record);
  static const unsigned char marker[16]={'B','F','2','O','E','A','I','H','O','O','K','M','E','T','A','1'};
  require(!std::memcmp(record,marker,16),"final build marker mismatch");const unsigned char* x=record+16;
  require(word(x)==0x31484941&&word(x+4)==1&&word(x+8)==80&&word(x+12)==base&&word(x+16)==imageBytes&&
   word(x+20)==timestamp&&word(x+24)==entry&&word(x+28)==0&&word(x+32)==count&&word(x+36)==headers&&
   word(x+40)==optionalBytes&&word(x+44)==expected.finalBuildRva,"sealed final build metadata disagrees with mapped PE");
  bool tag=false;for(unsigned i=0;i<32;++i)tag=tag||x[48+i]!=0;require(tag,"final build tag is unsealed");
 }else require(!dynamicFinalImage,"dynamic product image has no final build identity RVA");

 for(size_t i=0;i<expected.count;++i){const Window& w=expected.windows[i];
  const bool executable=dynamicFinalImage;
  require(in_section(sections,w.rva,uint32_t(w.size),executable),"identity RVA is outside a valid mapped section");
  std::vector<unsigned char> wanted(w.bytes,w.bytes+w.size),actual(w.size);
  for(size_t j=0;j<w.relocationCount;++j){auto r=w.relocations[j];uint32_t value=word(wanted.data()+r)+uint32_t(module.base-expected.preferredBase);std::memcpy(wanted.data()+r,&value,4);}
  api.read(module,module.base+w.rva,actual.data(),actual.size());require(actual==wanted,"loaded code identity mismatch");
 }
}
// The caller holds the existing owner reservation/activation lock. This guard
// neither authorizes adoption nor retirement; no cleanup path calls it.
template<class API,class Rpc> Settings inspect(API& api,Rpc& rpc,const Binding& b,uint32_t pid,uint64_t ticks,
        uintptr_t bridgeBase,const SessionExpectation& expected,bool admission=true){
 validate(b);api.identity(pid,ticks);const Module product=api.product();const Module bridge=api.bridge(product,bridgeBase);
 require(product.base==b.product.preferredBase,"product fixed base mismatch");
 image(api,product,b.product,true);image(api,bridge,b.bridge,false);
 require((expected.moduleLow|expected.moduleHigh)!=0&&(expected.sessionLow|expected.sessionHigh)!=0&&
         (expected.leaseLow|expected.leaseHigh)!=0,"nonzero MapReady token set required");
 SessionSnapshot snapshot{};uint32_t rpcStatus=UINT32_MAX;
 const bool completed=rpc.completed_session_snapshot_rpc(pid,ticks,product,product.base+b.sessionApi.snapshotRva,
     b.sessionApi.version,b.sessionApi.snapshotBytes,&rpcStatus,reinterpret_cast<unsigned char*>(&snapshot),sizeof(snapshot));
 require(completed,"AIL2 snapshot RPC did not complete synchronously");require(rpcStatus==0,"AIL2 snapshot RPC status");
 const uint32_t* x=snapshot.word;
 require(x[0]==0x324c4941u&&x[1]==b.sessionApi.version&&x[2]==b.sessionApi.snapshotBytes&&x[3]==b.sessionApi.policy,"AIL2 snapshot ABI mismatch");
 require(x[4]==bridge.base&&x[5]==bridge.bytes&&x[6]==b.sessionApi.anchorRva,"AIL2 module identity mismatch");
 require(x[7]==4&&x[8]==expected.moduleLow&&x[9]==expected.moduleHigh&&x[10]==expected.sessionLow&&x[11]==expected.sessionHigh&&x[12]==expected.leaseLow&&x[13]==expected.leaseHigh,
         "AIL2 MapReady/module/session/lease identity mismatch");
 require(x[14]==0&&x[15]==0&&x[18]==bridge.base&&x[19]==0&&x[22]==0&&x[23]==0,"AIL2 admission is stopping, retired, or not leased");
 std::vector<unsigned char> first(b.config.bytes),second(b.config.bytes);api.read(product,product.base+b.config.rva,first.data(),first.size());
 require(word(first.data())==b.config.magic&&word(first.data()+4)==b.config.version,"loaded config header");
 Settings s={word(first.data()+b.config.parentOffset),word(first.data()+b.config.childOffset),word(first.data()+b.config.debugOffset)};
 require(s.parent<=1&&s.child<=1&&s.debug<=1,"loaded config boolean");api.read(product,product.base+b.config.rva,second.data(),second.size());require(first==second,"config changed while reading");
 if(admission){api.policy();require(s.parent==1&&s.child==1,"loaded parent/child disabled");}
 api.identity(pid,ticks);api.unchanged(product,bridge);return s;
}
template<class API> Settings inspect(API&,const Binding&,uint32_t,uint64_t,uintptr_t,bool=true){
 throw std::runtime_error("AIL2 host snapshot RPC and exact MapReady tokens required; admission refused");
}
}
