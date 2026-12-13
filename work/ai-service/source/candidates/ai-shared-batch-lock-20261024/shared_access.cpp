#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <algorithm>
#include "product_receipt.hpp"

#pragma pack(push,4)
struct Descriptor {char magic[8];uint32_t version,ready,pid,lane,variant,formalSize,targetBase,offset,total,reserved;uint64_t ticks,nonce;};
#pragma pack(pop)
static_assert(sizeof(Descriptor)==64,"descriptor ABI");
struct Result {uint32_t ok,before,after,reserved;uint64_t readCalls,readBytes,writeCalls,writeBytes;char error[192];
 uint64_t comparedPages,copiedPages,packetCopyBytes,packetRequestedBytes,proofCopyBytes,proofRequestedBytes,fullPublish,shadowHit,shadowRejected;
 uint32_t faultCode,faultOffset,faultSize,partialWrite;};
static_assert(sizeof(Result)==328,"slices result ABI");
constexpr uint32_t LOCAL_FORMAL=0x490000,CLUSTER_FORMAL=0xA70000,PREFIX=0x1000,TOTAL=0xA71000,SLOTS=0x410000,LOCAL_SLOT_SIZE=0x10000,CLUSTER_SLOT_SIZE=0xCC000,COUNT=8;
static uint32_t formalSize(uint32_t variant){if(variant==26)return LOCAL_FORMAL;if(variant==30)return CLUSTER_FORMAL;throw std::runtime_error("unsupported shared publisher variant");}
static uint32_t slotSize(uint32_t variant){if(variant==26)return LOCAL_SLOT_SIZE;if(variant==30)return CLUSTER_SLOT_SIZE;throw std::runtime_error("unsupported shared publisher variant");}
static uint32_t load(const void*p){const uint32_t v=*static_cast<const volatile uint32_t*>(p);MemoryBarrier();return v;}
extern "C" __declspec(dllexport) uint32_t shared_load32(const void*p){return load(p);}
extern "C" __declspec(dllexport) void shared_store32(void*p,uint32_t v){InterlockedExchange(static_cast<volatile LONG*>(p),static_cast<LONG>(v));}

// One host call per poll. Every status/cookie is an aligned acquire load;
// this is a set of fresh observations, not a simultaneous pool snapshot.
// A later harvest still validates the exact retired status/cookie itself.
extern "C" __declspec(dllexport) uint32_t shared_slot_headers_v1(const void*view,uint32_t mappedSize,uint32_t pid,uint64_t ticks,uint64_t nonce,uint32_t targetBase,uint32_t variant,uint32_t*out,uint32_t words){
 if(!out||words<COUNT*2)return 3;
 const auto*map=static_cast<const unsigned char*>(view);
 if(!map)return 1;
 if(mappedSize!=TOTAL||(variant!=26&&variant!=30))return 2;
 if(load(map+12)!=1)return 1;
 Descriptor d{};memcpy(&d,map,sizeof(d));MemoryBarrier();
 const uint32_t formal=variant==26?LOCAL_FORMAL:CLUSTER_FORMAL,step=variant==26?LOCAL_SLOT_SIZE:CLUSTER_SLOT_SIZE;
 if(memcmp(d.magic,"BF2SHM01",8)||d.version!=2||d.ready!=1||d.pid!=pid||d.ticks!=ticks||d.nonce!=nonce||!nonce||d.variant!=variant||d.lane!=(variant==26?1u:2u)||d.formalSize!=formal||d.targetBase!=targetBase||d.offset!=PREFIX||d.total!=TOTAL||d.reserved||load(map+12)!=1)return 2;
 uint32_t headers[COUNT*2];
 for(uint32_t i=0;i<COUNT;++i){const auto*slot=map+PREFIX+SLOTS+i*step;headers[i*2]=load(slot);headers[i*2+1]=load(slot+4);}
 if(load(map+12)!=1)return 2;
 memcpy(out,headers,sizeof(headers));return 0;
}

// Statically compiled host-side SEH only guards a local mapping memcpy. A
// fault may have copied part of the current range; never publish READY then.
static uint32_t copyFilter(uint32_t code){return code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_IN_PAGE_ERROR||code==EXCEPTION_GUARD_PAGE?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;}
static bool safeCopy(void*to,const void*from,size_t size,uint32_t*error){
 __try{memcpy(to,from,size);return true;}
 __except(copyFilter(GetExceptionCode())){*error=GetExceptionCode();return false;}
}

static void operation_impl(void*view,uint32_t mappedSize,uint32_t pid,uint64_t ticks,uint64_t nonce,uint32_t targetBase,uint32_t variant,uint32_t op,uint32_t slot,uint32_t cookie,const void*packet,const void*previousProofShadow,void*proof,Result*out,uint32_t proofCapacity,int expectedDebug){
 *out={};out->before=out->after=UINT32_MAX;auto*map=static_cast<unsigned char*>(view);auto*base=map+PREFIX;bool identified=false;const uint32_t formal=formalSize(variant),packetSize=slotSize(variant),total=TOTAL,pageCount=packetSize/4096;
 auto get=[out](const void*p){++out->readCalls;out->readBytes+=4;return load(p);};
 auto put=[out](void*p,uint32_t v){++out->writeCalls;out->writeBytes+=4;shared_store32(p,v);};
 try{
  if(!map||mappedSize!=total)throw std::runtime_error("shared mapping size mismatch");
  if(get(map+12)!=1)throw std::runtime_error("shared mapping is not ready");
  Descriptor d{};memcpy(&d,map,sizeof(d));++out->readCalls;out->readBytes+=sizeof(d);
  if(memcmp(d.magic,"BF2SHM01",8)||d.version!=2||d.ready!=1||d.pid!=pid||d.ticks!=ticks||d.nonce!=nonce||!nonce||d.variant!=variant||d.lane!=(variant==26?1u:2u)||d.formalSize!=formal||d.targetBase!=targetBase||d.offset!=PREFIX||d.total!=total||d.reserved||get(map+12)!=1)throw std::runtime_error("shared mapping identity mismatch");
  unsigned char header[0x54];memcpy(header,base,sizeof(header));++out->readCalls;out->readBytes+=sizeof(header);
  auto u32=[](const void*p){uint32_t v;memcpy(&v,p,4);return v;};
  if(memcmp(header,"BF2HSP01",8)||u32(header+8)!=1||u32(header+32)!=variant||u32(header+20)!=32768||u32(header+24)!=64)throw std::runtime_error("not this variant private allocation");
  bool compact=false;
  if(expectedDebug>=0){
   unsigned char mode[32];memcpy(mode,base+bf2_product_receipt::ModeOffset,32);MemoryBarrier();++out->readCalls;out->readBytes+=32;
   uint64_t modeNonce=0;memcpy(&modeNonce,mode+16,8);
   if(u32(mode)!=bf2_product_receipt::ModeMagic||u32(mode+4)!=1||u32(mode+8)!=uint32_t(expectedDebug)||u32(mode+12)!=bf2_product_receipt::Size||modeNonce!=nonce||u32(mode+24)||u32(mode+28))throw std::runtime_error("fresh session mode/nonce ABI mismatch");
   compact=expectedDebug==0;
  }else if(get(base+bf2_product_receipt::ModeOffset)==bf2_product_receipt::ModeMagic&&get(base+bf2_product_receipt::ModeOffset+8)==0)throw std::runtime_error("normal session requires bounded receipt API v2");
  identified=true;if(slot<COUNT)out->before=get(base+SLOTS+slot*packetSize);
  if(op==1){
   // Fresh control gate, after identity validation. No prior snapshot reuse.
   unsigned char controls[68];memcpy(controls,base+12,sizeof(controls));MemoryBarrier();++out->readCalls;out->readBytes+=sizeof(controls);
   if(u32(controls)!=1||u32(controls+16)!=1||u32(controls+0x44-12)!=2||u32(controls+0x48-12)!=1||u32(controls+0x4c-12)!=0)throw std::runtime_error("publishing is disabled/stopping or publisher lifetime is not pinned");
   if(!packet)throw std::runtime_error("packet is required");
   if(!cookie||u32(static_cast<const unsigned char*>(packet)+4)!=cookie||!u32(static_cast<const unsigned char*>(packet)+8))throw std::runtime_error("invalid cookie/resource or packet cookie mismatch");
   if(slot>=COUNT)throw std::runtime_error("slot outside 0..7");auto*address=base+SLOTS+slot*packetSize;
   if(get(address)!=0)throw std::runtime_error("slot is not empty");const auto resource=u32(static_cast<const unsigned char*>(packet)+8);
   for(uint32_t i=0;i<COUNT;++i){const auto state=get(base+SLOTS+i*packetSize);if((state==2||state==3)&&get(base+SLOTS+i*packetSize+8)==resource)throw std::runtime_error("same resource already READY or ADOPTED");}
   const auto*input=static_cast<const unsigned char*>(packet);const auto*shadow=compact?nullptr:static_cast<const unsigned char*>(previousProofShadow);
   bool usable=false;bool dirty[CLUSTER_SLOT_SIZE/4096]{};uint32_t changed=0;
   // EMPTY slots have no owner writers in the qualified owner protocol. The
   // cache is only a full actual proof read immediately before its recycle.
   // A fresh whole header/cookie check catches a different reuse generation.
   if(shadow){unsigned char liveHeader[252];memcpy(liveHeader,address+4,sizeof(liveHeader));MemoryBarrier();++out->readCalls;out->readBytes+=sizeof(liveHeader);
    usable=u32(shadow)==0&&!memcmp(liveHeader,shadow+4,sizeof(liveHeader))&&get(address)==0;
    if(usable)out->shadowHit=1;else out->shadowRejected=1;
   }
   if(usable){for(uint32_t page=0;page<pageCount;++page){const auto skip=page?0u:4u;const auto offset=page*4096+skip,size=4096-skip;++out->comparedPages;
     dirty[page]=memcmp(input+offset,shadow+offset,size)!=0;changed+=dirty[page];}}
   else{for(auto&v:dirty)v=true;changed=pageCount;}
   out->fullPublish=changed==pageCount;put(address,1);
   auto copyRange=[&](uint32_t offset,uint32_t size){++out->writeCalls;out->packetRequestedBytes+=size;
    if(!safeCopy(address+offset,input+offset,size,&out->faultCode)){out->faultOffset=offset;out->faultSize=size;out->partialWrite=1;throw std::runtime_error("local packet copy fault; WRITING slot retained, READY was not published");}
    out->writeBytes+=size;out->packetCopyBytes+=size;
   };
   if(changed==pageCount){copyRange(4,packetSize-4);out->copiedPages=pageCount;}
   else{for(uint32_t page=0;page<pageCount;++page)if(dirty[page]){const auto skip=page?0u:4u;copyRange(page*4096+skip,4096-skip);++out->copiedPages;}}
   put(address,2);
  }else if(op==2){
   if(get(base+0x48)!=1)throw std::runtime_error("publisher lifetime is not pinned");if(slot>=COUNT)throw std::runtime_error("slot outside 0..7");auto*address=base+SLOTS+slot*packetSize;const auto state=get(address);
   if((state!=4&&state!=5)||!cookie||get(address+4)!=cookie)throw std::runtime_error("slot is not retired/rejected or cookie differs");
   const uint32_t required=compact?bf2_product_receipt::Size:packetSize;
   if(!proof||proofCapacity<required)throw std::runtime_error("bounded proof/receipt output is too small");
   if(compact){
    const bool copied=bf2_product_receipt::collect(static_cast<unsigned char*>(proof),variant,slot,cookie,nonce,
     [&](void*to,uint32_t offset,uint32_t size){++out->readCalls;out->proofRequestedBytes+=size;
      if(!safeCopy(to,address+offset,size,&out->faultCode)){out->faultOffset=offset;out->faultSize=size;return false;}
      out->readBytes+=size;out->proofCopyBytes+=size;return true;});
    if(!copied)throw std::runtime_error("compact receipt read fault; slot was not recycled");
   }else{++out->readCalls;out->proofRequestedBytes=packetSize;
    if(!safeCopy(proof,address,packetSize,&out->faultCode)){out->faultSize=packetSize;throw std::runtime_error("local full proof read fault; slot was not recycled");}
    out->readBytes+=packetSize;out->proofCopyBytes=packetSize;}
   MemoryBarrier();const auto*captured=static_cast<const unsigned char*>(proof)+(compact?32:0);
   if(u32(captured)!=state||u32(captured+4)!=cookie||get(address)!=state||get(address+4)!=cookie)throw std::runtime_error("slot changed during harvest");put(address,0);
  }else if(op==3){if(slot||cookie)throw std::runtime_error("DONE requires zero slot/cookie");if(get(base+0x48)>1)throw std::runtime_error("publisher pin corrupt");put(base+0x48,0);
  }else if(op==4){if(slot||cookie)throw std::runtime_error("STOP requires zero slot/cookie");put(base+0x54,1);
  }else throw std::runtime_error("unknown publisher opcode");
  out->ok=1;
 }catch(const std::exception&e){strncpy_s(out->error,e.what(),_TRUNCATE);}
 if(identified&&slot<COUNT)out->after=get(base+SLOTS+slot*packetSize);
}


extern "C" __declspec(dllexport) void shared_operation_slices(void*view,uint32_t mappedSize,uint32_t pid,uint64_t ticks,uint64_t nonce,uint32_t targetBase,uint32_t variant,uint32_t op,uint32_t slot,uint32_t cookie,const void*packet,const void*previousProofShadow,void*proof,Result*out){
 operation_impl(view,mappedSize,pid,ticks,nonce,targetBase,variant,op,slot,cookie,packet,previousProofShadow,proof,out,slotSize(variant),-1);
}
extern "C" __declspec(dllexport) void shared_operation_receipt_v1(void*view,uint32_t mappedSize,uint32_t pid,uint64_t ticks,uint64_t nonce,uint32_t targetBase,uint32_t variant,uint32_t op,uint32_t slot,uint32_t cookie,const void*packet,const void*previousProofShadow,void*proof,uint32_t proofCapacity,uint32_t expectedDebug,Result*out){
 if(expectedDebug>1){*out={};strcpy_s(out->error,"invalid debug mode");return;}
 operation_impl(view,mappedSize,pid,ticks,nonce,targetBase,variant,op,slot,cookie,packet,previousProofShadow,proof,out,proofCapacity,static_cast<int>(expectedDebug));
}
