#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <algorithm>

#pragma pack(push,4)
struct Descriptor {char magic[8];uint32_t version,ready,pid,lane,variant,formalSize,targetBase,offset,total,reserved;uint64_t ticks,nonce;};
#pragma pack(pop)
static_assert(sizeof(Descriptor)==64,"descriptor ABI");
struct Result {uint32_t ok,before,after,reserved;uint64_t readCalls,readBytes,writeCalls,writeBytes;char error[192];};
static_assert(sizeof(Result)==240,"result ABI");
constexpr uint32_t FORMAL=0x490000,PREFIX=0x1000,TOTAL=PREFIX+FORMAL,SLOTS=0x410000,SLOT_SIZE=0x10000,COUNT=8;
static uint32_t load(const void*p){const uint32_t v=*static_cast<const volatile uint32_t*>(p);MemoryBarrier();return v;}
extern "C" __declspec(dllexport) uint32_t shared_load32(const void*p){return load(p);}
extern "C" __declspec(dllexport) void shared_store32(void*p,uint32_t v){InterlockedExchange(static_cast<volatile LONG*>(p),static_cast<LONG>(v));}

extern "C" __declspec(dllexport) void shared_operation(void*view,uint32_t mappedSize,uint32_t pid,uint64_t ticks,uint64_t nonce,uint32_t targetBase,uint32_t variant,uint32_t op,uint32_t slot,uint32_t cookie,const void*packet,void*proof,Result*out){
 *out={};out->before=out->after=UINT32_MAX;auto*map=static_cast<unsigned char*>(view);auto*base=map+PREFIX;bool identified=false;
 auto get=[out](const void*p){++out->readCalls;out->readBytes+=4;return load(p);};
 auto put=[out](void*p,uint32_t v){++out->writeCalls;out->writeBytes+=4;shared_store32(p,v);};
 try{
  if(!map||mappedSize!=TOTAL)throw std::runtime_error("shared mapping size mismatch");
  if(get(map+12)!=1)throw std::runtime_error("shared mapping is not ready");
  Descriptor d{};memcpy(&d,map,sizeof(d));++out->readCalls;out->readBytes+=sizeof(d);
  if(memcmp(d.magic,"BF2SHM01",8)||d.version!=1||d.ready!=1||d.pid!=pid||d.ticks!=ticks||d.nonce!=nonce||!nonce||d.variant!=variant||d.lane!=(variant==26?1u:2u)||d.formalSize!=FORMAL||d.targetBase!=targetBase||d.offset!=PREFIX||d.total!=TOTAL||d.reserved||get(map+12)!=1)throw std::runtime_error("shared mapping identity mismatch");
  unsigned char header[0x54];memcpy(header,base,sizeof(header));++out->readCalls;out->readBytes+=sizeof(header);
  auto u32=[](const void*p){uint32_t v;memcpy(&v,p,4);return v;};
  if(memcmp(header,"BF2HSP01",8)||u32(header+8)!=1||u32(header+32)!=variant||u32(header+20)!=32768||u32(header+24)!=64)throw std::runtime_error("not this variant private allocation");
  identified=true;if(slot<COUNT)out->before=get(base+SLOTS+slot*SLOT_SIZE);
  if(op==1){
   // Fresh control gate, after identity validation. No prior snapshot reuse.
   unsigned char controls[68];memcpy(controls,base+12,sizeof(controls));MemoryBarrier();++out->readCalls;out->readBytes+=sizeof(controls);
   if(u32(controls)!=1||u32(controls+16)!=1||u32(controls+0x44-12)!=2||u32(controls+0x48-12)!=1||u32(controls+0x4c-12)!=0)throw std::runtime_error("publishing is disabled/stopping or publisher lifetime is not pinned");
   if(!packet)throw std::runtime_error("packet must have 0x10000 bytes");
   if(!cookie||u32(static_cast<const unsigned char*>(packet)+4)!=cookie||!u32(static_cast<const unsigned char*>(packet)+8))throw std::runtime_error("invalid cookie/resource or packet cookie mismatch");
   if(slot>=COUNT)throw std::runtime_error("slot outside 0..7");auto*address=base+SLOTS+slot*SLOT_SIZE;
   if(get(address)!=0)throw std::runtime_error("slot is not empty");const auto resource=u32(static_cast<const unsigned char*>(packet)+8);
   for(uint32_t i=0;i<COUNT;++i){const auto state=get(base+SLOTS+i*SLOT_SIZE);if((state==2||state==3)&&get(base+SLOTS+i*SLOT_SIZE+8)==resource)throw std::runtime_error("same resource already READY or ADOPTED");}
   put(address,1);memcpy(address+4,static_cast<const unsigned char*>(packet)+4,SLOT_SIZE-4);++out->writeCalls;out->writeBytes+=SLOT_SIZE-4;put(address,2);
  }else if(op==2){
   if(get(base+0x48)!=1)throw std::runtime_error("publisher lifetime is not pinned");if(slot>=COUNT)throw std::runtime_error("slot outside 0..7");auto*address=base+SLOTS+slot*SLOT_SIZE;const auto state=get(address);
   if((state!=4&&state!=5)||!cookie||get(address+4)!=cookie)throw std::runtime_error("slot is not retired/rejected or cookie differs");
   if(!proof)throw std::runtime_error("missing exact proof output");memcpy(proof,address,SLOT_SIZE);MemoryBarrier();++out->readCalls;out->readBytes+=SLOT_SIZE;
   if(u32(proof)!=state||u32(static_cast<const unsigned char*>(proof)+4)!=cookie||get(address)!=state||get(address+4)!=cookie)throw std::runtime_error("slot changed during harvest");put(address,0);
  }else if(op==3){if(slot||cookie)throw std::runtime_error("DONE requires zero slot/cookie");if(get(base+0x48)>1)throw std::runtime_error("publisher pin corrupt");put(base+0x48,0);
  }else if(op==4){if(slot||cookie)throw std::runtime_error("STOP requires zero slot/cookie");put(base+0x54,1);
  }else throw std::runtime_error("unknown publisher opcode");
  out->ok=1;
 }catch(const std::exception&e){strncpy_s(out->error,e.what(),_TRUNCATE);}
 if(identified&&slot<COUNT)out->after=get(base+SLOTS+slot*SLOT_SIZE);
}

