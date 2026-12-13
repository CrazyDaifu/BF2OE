// Pure owned-memory offline fixture. No process discovery/handles/injection.
#include "../source/candidates/ai-shared-batch-lock-20261024/shared_access.cpp"
#include <vector>
#include <iostream>
#include <stdexcept>
static unsigned checks=0;
static void require(bool value,const char*name){++checks;if(!value)throw std::runtime_error(name);}
int main(){try{
 std::vector<unsigned char> memory(TOTAL);auto*map=memory.data();auto*base=map+PREFIX;
 Descriptor d{};memcpy(d.magic,"BF2SHM01",8);d.version=d.ready=1;d.pid=42;d.ticks=123456789;
 d.nonce=987654321;d.lane=1;d.variant=26;d.formalSize=FORMAL;d.targetBase=0x80000000u;d.offset=PREFIX;d.total=TOTAL;memcpy(map,&d,sizeof(d));
 memcpy(base,"BF2HSP01",8);auto set=[&](uint32_t offset,uint32_t value){memcpy(base+offset,&value,4);};
 set(8,1);set(20,32768);set(24,64);set(32,26);set(0x48,1);
 set(0x1800,bf2_product_receipt::ModeMagic);set(0x1804,1);set(0x1808,0);set(0x180C,1024);memcpy(base+0x1810,&d.nonce,8);
 auto*slot=base+SLOTS;memset(slot,0xA5,SLOT_SIZE);uint32_t state=4,cookie=88;memcpy(slot,&state,4);memcpy(slot+4,&cookie,4);
 Result result{};std::vector<unsigned char> output(1040,0xCD);
 auto call=[&](uint32_t capacity,uint32_t debug,uint64_t nonce=987654321){
  shared_operation_receipt_v1(map,TOTAL,42,d.ticks,nonce,d.targetBase,26,2,0,88,nullptr,nullptr,output.data()+8,capacity,debug,&result);
 };
 call(1023,0);require(!result.ok&&load(slot)==4,"small output must not recycle");
 call(1024,1);require(!result.ok&&load(slot)==4,"mode mismatch must not recycle");
 call(1024,0,1);require(!result.ok&&load(slot)==4,"nonce mismatch must not recycle");
 shared_operation_slices(map,TOTAL,42,d.ticks,d.nonce,d.targetBase,26,2,0,88,nullptr,nullptr,output.data()+8,&result);
 require(!result.ok&&load(slot)==4,"legacy full API must refuse normal mode");
 call(1024,0);require(result.ok&&load(slot)==0,"normal exact receipt recycle");
 require(result.proofCopyBytes==576&&result.proofRequestedBytes==576,"normal must not copy a full slot");
 require(load(output.data()+8)==bf2_product_receipt::Magic&&load(output.data()+8+32)==4,"actual receipt header");
 require(!memcmp(output.data()+8+288,slot+0xD000,128),"actual geometry metadata slice");
 require(!memcmp(output.data()+8+416,slot+0xD200,128),"actual cost metadata slice");
 require(!memcmp(output.data()+8+736,slot+0x4400,64),"actual terminal metadata slice");
 for(unsigned i=0;i<8;++i)require(output[i]==0xCD&&output[1032+i]==0xCD,"output canary");
 call(1024,0);require(!result.ok,"empty slot cannot be harvested again");
 state=3;memcpy(slot,&state,4);call(1024,0);require(!result.ok&&load(slot)==3,"adopted slot cannot recycle");
 state=5;memcpy(slot,&state,4);set(0x48,0);call(1024,0);require(!result.ok&&load(slot)==5,"PIN must remain authoritative");set(0x48,1);
 cookie=89;memcpy(slot+4,&cookie,4);call(1024,0);require(!result.ok&&load(slot)==5,"wrong cookie cannot recycle");cookie=88;memcpy(slot+4,&cookie,4);
 // Debug retains the actual full slot, with explicit output capacity.
 set(0x1808,1);std::vector<unsigned char> full(SLOT_SIZE);
 shared_operation_receipt_v1(map,TOTAL,42,d.ticks,d.nonce,d.targetBase,26,2,0,88,nullptr,nullptr,full.data(),SLOT_SIZE,1,&result);
 require(result.ok&&result.proofCopyBytes==SLOT_SIZE&&load(full.data())==5,"Debug full proof retained");
 // Cluster uses the same fresh ABI but only header+CUT1 witness/descriptor.
 d.lane=2;d.variant=29;memcpy(map,&d,sizeof(d));set(32,29);set(0x1808,0);state=4;memcpy(slot,&state,4);
 std::fill(output.begin(),output.end(),static_cast<unsigned char>(0xCD));
 shared_operation_receipt_v1(map,TOTAL,42,d.ticks,d.nonce,d.targetBase,29,2,0,88,nullptr,nullptr,output.data()+8,1024,0,&result);
 require(result.ok&&load(slot)==0,"cluster compact recycle");
 require(result.proofCopyBytes==448&&result.proofRequestedBytes==448,"cluster bounded copy bytes");
 require(!memcmp(output.data()+8+544,slot+0xC480,128),"actual CUT1 witness");
 require(!memcmp(output.data()+8+672,slot+0xC400,64),"actual CUT1 descriptor");
 std::cout<<"PURE_OFFLINE_COMPACT_TRANSPORT_CHECKS="<<checks<<"\n";
 return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
