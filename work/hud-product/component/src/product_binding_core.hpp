#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
#include <vector>
#include <algorithm>
namespace hud_product {
struct Window {uint32_t rva,bytes;const uint8_t* expected;const uint32_t* relocs;uint32_t relocCount;};
struct Binding {uint32_t version,imageBytes,preferredBase,configRva,configBytes,configVersion,modeOffset,queryRva;const Window* windows;uint32_t windowCount;
 uint32_t timestamp,entryRva,sectionCount,headerBytes,optionalHeaderBytes,finalBuildRva;};
struct InspectFailure {const char* stage;uint32_t base,expectedImageBytes,actualImageBytes,preferredBase,win32Error;};
inline bool Range(uint32_t at,uint32_t n,uint32_t size){return n&&at<=size&&n<=size-at;}
inline uint16_t Half(const uint8_t* p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
inline uint32_t Word(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
struct Section {uint32_t rva,size,flags;};
inline bool InSection(const std::vector<Section>& sections,uint32_t rva,uint32_t bytes,bool executable=false){
 const Section* found=nullptr;for(const auto& s:sections)if(rva>=s.rva&&Range(rva-s.rva,bytes,s.size)){if(found)return false;found=&s;}
 return found&&(found->flags&0x40000000u)&&(!executable||(found->flags&0x20000000u));
}
// Reader must bound reads by the actual loaded MODULEENTRY32 extent and prove MEM_IMAGE ownership.
// Binding.imageBytes is provenance for static RVAs; the stamped final PE defines mapped extent.
template<class Reader> bool Inspect(Reader& read,const Binding& b,uint32_t base,uint32_t moduleBytes,bool requireMode=true,InspectFailure* failure=nullptr){
 if(failure)*failure={"binding-or-memory-check",base,b.imageBytes,moduleBytes,b.preferredBase,0};
 if(b.version!=2||!base||moduleBytes<4096||moduleBytes>0x40000000||base>UINT32_MAX-moduleBytes||
    b.preferredBase!=base||!b.timestamp||!b.entryRva||!b.sectionCount||b.sectionCount>96||b.optionalHeaderBytes!=224||
    !Range(b.configRva,b.configBytes,b.imageBytes)||!Range(b.modeOffset,4,b.configBytes)||!Range(b.queryRva,1,b.imageBytes)||
    !Range(b.finalBuildRva,96,b.imageBytes)||!b.windows||!b.windowCount)return false;
 uint8_t dos[64],nt[248];
 if(!read(base,dos,64)||dos[0]!='M'||dos[1]!='Z')return false;
 uint32_t pe=Word(dos+60);if(pe<64||!Range(pe,sizeof nt,moduleBytes)||!read(base+pe,nt,sizeof nt)){
  if(failure)failure->stage="PE.NT_HEADERS.read_or_bounds";return false;}
 if(Word(nt)!=0x4550||Half(nt+4)!=0x14c){if(failure)failure->stage="PE.Machine";return false;}
 uint32_t sections=Half(nt+6),timestamp=Word(nt+8),optionalBytes=Half(nt+20);
 const uint8_t* o=nt+24;uint32_t entry=Word(o+16),imageBase=Word(o+28),alignment=Word(o+32),imageBytes=Word(o+56),headers=Word(o+60);
 if(Half(o)!=0x10b||optionalBytes!=b.optionalHeaderBytes||sections!=b.sectionCount||timestamp!=b.timestamp||entry!=b.entryRva||
    imageBase!=b.preferredBase||imageBytes!=moduleBytes||headers!=b.headerBytes||!alignment||(alignment&(alignment-1))||
    imageBytes%alignment||headers<256||headers>imageBytes){if(failure)failure->stage="PE.final_image_identity";return false;}
 const uint64_t table64=uint64_t(pe)+24+optionalBytes,tableEnd=table64+uint64_t(sections)*40;
 if(tableEnd>headers||tableEnd>imageBytes){if(failure)failure->stage="PE.section_table.bounds";return false;}
 const uint32_t table=uint32_t(table64),tableBytes=sections*40;std::vector<uint8_t> raw(tableBytes);
 if(!read(base+table,raw.data(),tableBytes)){if(failure)failure->stage="PE.section_table.read";return false;}
 std::vector<Section> mapped;mapped.reserve(sections);
 for(uint32_t i=0;i<sections;++i){const uint8_t* s=raw.data()+i*40;uint32_t vs=Word(s+8),rva=Word(s+12),rs=Word(s+16),span=(std::max)(vs,rs),flags=Word(s+36);
  if(!span||rva<headers||rva%alignment||!Range(rva,span,imageBytes)){if(failure)failure->stage="PE.section.bounds";return false;}
  for(const auto& previous:mapped)if(uint64_t(rva)+span>previous.rva&&uint64_t(previous.rva)+previous.size>rva){if(failure)failure->stage="PE.section.overlap";return false;}
  mapped.push_back({rva,span,flags});}
 if(!InSection(mapped,b.finalBuildRva,96)){if(failure)failure->stage="FinalIdentity.section";return false;}
 uint8_t record[96];if(!read(base+b.finalBuildRva,record,sizeof record)){if(failure)failure->stage="FinalIdentity.read";return false;}
 static const uint8_t marker[16]={'B','F','2','O','E','A','I','H','O','O','K','M','E','T','A','1'};
 const uint8_t* x=record+16;
 if(std::memcmp(record,marker,16)||Word(x)!=0x31484941||Word(x+4)!=1||Word(x+8)!=80||Word(x+12)!=imageBase||Word(x+16)!=imageBytes||
    Word(x+20)!=timestamp||Word(x+24)!=entry||Word(x+28)!=0||Word(x+32)!=sections||Word(x+36)!=headers||Word(x+40)!=optionalBytes||Word(x+44)!=b.finalBuildRva){
  if(failure)failure->stage="FinalIdentity.header_mismatch";return false;}
 bool tag=false;for(unsigned i=0;i<32;++i)tag=tag||x[48+i]!=0;if(!tag){if(failure)failure->stage="FinalIdentity.unsealed";return false;}
 if(!InSection(mapped,b.configRva,b.configBytes)||!InSection(mapped,b.queryRva,1,true)){if(failure)failure->stage="Binding.required_rva_section";return false;}
 uint8_t cfg[8],mode[4];
 if(!read(base+b.configRva,cfg,8)||Word(cfg)!=0x32434642||Word(cfg+4)!=b.configVersion||
    !read(base+b.configRva+b.modeOffset,mode,4)||(requireMode&&Word(mode)!=2)||Word(mode)>2){if(failure)failure->stage="RuntimeConfig.read_or_identity";return false;}
 bool query=false;
 for(uint32_t i=0;i<b.windowCount;++i){const auto& w=b.windows[i];
  if(!w.expected||!Range(w.rva,w.bytes,b.imageBytes)||!Range(w.rva,w.bytes,moduleBytes)||w.bytes>32768||(w.relocCount&&!w.relocs)||
     !InSection(mapped,w.rva,w.bytes,w.rva==b.queryRva)){if(failure)failure->stage="IdentityWindow.section_or_bounds";return false;}
  if(w.rva==b.queryRva)query=true;
  uint32_t previous=0;for(uint32_t j=0;j<w.relocCount;++j){if(!Range(w.relocs[j],4,w.bytes)||(j&&w.relocs[j]<previous+4))return false;previous=w.relocs[j];}
  for(uint32_t start=0;start<w.bytes;){uint8_t actual[256];uint32_t count=w.bytes-start;if(count>sizeof actual)count=sizeof actual;
   if(!read(base+w.rva+start,actual,count)){if(failure)failure->stage="IdentityWindow.read";return false;}
   for(uint32_t k=start;k<start+count;++k){uint8_t expected=w.expected[k];for(uint32_t j=0;j<w.relocCount;++j){uint32_t off=w.relocs[j];if(k>=off&&k-off<4){uint32_t value=Word(w.expected+off)+(base-b.preferredBase);expected=uint8_t(value>>(8*(k-off)));break;}}
    if(actual[k-start]!=expected){if(failure)failure->stage="IdentityWindow.bytes";return false;}}
   start+=count;}
 }
 return query;
}
}