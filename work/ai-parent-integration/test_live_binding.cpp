// SIMULATED memory/API test of actual core. No Windows loader/process execution.
#include "live_binding_core.hpp"
#include <cassert>
#include <functional>
#include <iostream>
using namespace bf2oe_live;
static const unsigned char productBytes[]={1,2,3,4,5,6,7,8};
static const unsigned char bindBytes[]={8,7,6,5,4,3,2,1};
static const unsigned char snapshotBytes[]={2,4,6,8,1,3,5,7};
static const unsigned char bridgeBytes[]={1,2,3,4,0x20,0,0,0x10};
static const uint32_t reloc[]={4};
static const Window pw[]={{0x1000,productBytes,8,nullptr,0},{0x1010,bindBytes,8,nullptr,0},{0x1020,snapshotBytes,8,nullptr,0}},bw[]={{0x1000,bridgeBytes,8,reloc,1}};
static const Image productImage={0x4000,0x400000,pw,3,0x12345678,0x1000,3,0x400,224,0x3000};
static const Image bridgeImage={0x3000,0x10000000,bw,1,0x87654321,0x1000,2,0x400,224,0};
static const Binding binding={3,{0x2000,704,136,0x32434642,468,664,668},{2,2,96,0x1000,0x1000,0x1010,0x1020},productImage,bridgeImage};
static const SessionExpectation expected={1,0,2,0,3,0};
struct Fake {
 std::vector<unsigned char> p,b;SessionSnapshot session{};int identities=0,policies=0,reads=0,snapshotCalls=0;
 bool dead=false,reused=false,shortRead=false,unmapped=false,depFail=false,wowFail=false,changed=false,mutate=false,wrongFile=false,rpcFail=false,snapshotMutate=false;
 uint32_t dep=0,rpcStatus=0;
 static void set16(std::vector<unsigned char>&v,size_t o,uint16_t x){memcpy(v.data()+o,&x,2);}
 static void set(std::vector<unsigned char>&v,size_t o,uint32_t x){memcpy(v.data()+o,&x,4);}
 static void section(std::vector<unsigned char>&v,size_t index,uint32_t rva,uint32_t flags){const size_t o=0x178+index*40;set(v,o+8,0x1000);set(v,o+12,rva);set(v,o+16,0x1000);set(v,o+36,flags);}
 static void pe(std::vector<unsigned char>&v,uint32_t base,uint32_t bytes,uint32_t timestamp,uint16_t sections,uint32_t finalBuildRva){
  v[0]='M';v[1]='Z';set(v,0x3c,0x80);set(v,0x80,0x00004550);set16(v,0x84,0x14c);set16(v,0x86,sections);set(v,0x88,timestamp);set16(v,0x94,224);
  set16(v,0x98,0x10b);set(v,0x98+16,0x1000);set(v,0x98+28,base);set(v,0x98+32,0x1000);set(v,0x98+56,bytes);set(v,0x98+60,0x400);
  section(v,0,0x1000,0x60000020);section(v,1,0x2000,0xc0000040);if(sections==3)section(v,2,0x3000,0x40000040);
  if(finalBuildRva){
   static const unsigned char marker[16]={'B','F','2','O','E','A','I','H','O','O','K','M','E','T','A','1'};
   memcpy(v.data()+finalBuildRva,marker,sizeof(marker));const size_t x=finalBuildRva+16;
   const uint32_t fields[]={0x31484941,1,80,base,bytes,timestamp,0x1000,0,sections,0x400,224,finalBuildRva};
   for(size_t i=0;i<sizeof(fields)/sizeof(fields[0]);++i)set(v,x+i*4,fields[i]);
   for(size_t i=0;i<32;++i)v[x+48+i]=static_cast<unsigned char>(i+1);
  }
 }
 Fake():p(0x4000),b(0x3000){
  pe(p,0x400000,0x4000,0x12345678,3,0x3000);pe(b,0x10000000,0x3000,0x87654321,2,0);
  memcpy(p.data()+0x1000,productBytes,8);memcpy(p.data()+0x1010,bindBytes,8);memcpy(p.data()+0x1020,snapshotBytes,8);
  memcpy(b.data()+0x1000,bridgeBytes,8);set(b,0x1004,0x11000020);
  set(p,0x2000,0x32434642);set(p,0x2004,binding.config.version);set(p,0x2000+468,1);set(p,0x2000+664,1);set(p,0x2000+676,1);
  const uint32_t s[]={0x324c4941,2,96,2,0x11000000,0x3000,0x1000,4,1,0,2,0,3,0,0,0,0,0,0x11000000,0,0,0,0,0};memcpy(session.word,s,sizeof(s));
 }
 void identity(uint32_t pid,uint64_t ticks){++identities;require(pid==7&&ticks==9&&!dead&&!reused,"identity");}
 Module product(){return {0x400000,0x4000};}Module bridge(Module,uintptr_t base){require(!wrongFile&&base==0x11000000,"private identity");return {base,0x3000};}
 void read(Module m,uintptr_t a,void*out,size_t n){++reads;require(!shortRead&&!unmapped,"read");auto&v=m.base==0x400000?p:b;memcpy(out,v.data()+a-m.base,n);if(mutate&&a==0x400000+0x2000)set(p,0x2000+664,0);}
 bool completed_session_snapshot_rpc(uint32_t pid,uint64_t ticks,Module product,uintptr_t function,uint32_t abi,uint32_t bytes,uint32_t*status,unsigned char*out,size_t capacity){++snapshotCalls;require(pid==7&&ticks==9&&product.base==0x400000&&function==0x401020&&abi==2&&bytes==96&&capacity==96,"snapshot RPC args");if(rpcFail)return false;*status=rpcStatus;SessionSnapshot copy=session;if(snapshotMutate)copy.word[7]=5;memcpy(out,&copy,sizeof(copy));return true;}
 void policy(){++policies;require(!wowFail&&!depFail&&dep==0,"policy");}void unchanged(Module,Module){require(!changed,"module changed");}
};
static Settings checked(Fake&f,bool admission=true){return inspect(f,f,binding,7,9,0x11000000,expected,admission);}
static void rejects(std::function<void(Fake&)> change){Fake f;change(f);bool caught=false;try{checked(f);}catch(const std::runtime_error&){caught=true;}assert(caught);}
int main(){
 Fake good;auto s=checked(good);assert(s.parent==1&&s.child==1&&s.debug==0&&good.identities==2&&good.policies==1&&good.snapshotCalls==1);checked(good);assert(good.policies==2&&good.snapshotCalls==2);
 // Unknown version and moved fields from a matching generated binding.
 Binding future=binding;future.config={0x2000,800,9001,0x32434642,712,780,796};
 Fake moved;Fake::set(moved.p,0x2004,9001);
 Fake::set(moved.p,0x2000+712,1);Fake::set(moved.p,0x2000+780,1);Fake::set(moved.p,0x2000+796,1);
 const auto still=inspect(moved,moved,future,7,9,0x11000000,expected,true);
 assert(still.parent==1&&still.child==1&&still.debug==1);
 for(uint32_t offset:{0u,4u,713u,780u,796u,800u,0xfffffffcu}){
  Binding invalid=future;invalid.config.parentOffset=offset;
  assert(!supported_ai_offsets(invalid.config));
 }
 for(uint32_t size:{0u,16u,799u,65540u}){
  Binding invalid=future;invalid.config.bytes=size;
  assert(!supported_config_abi(invalid.config));
 }
 rejects([](Fake&f){f.dead=true;});rejects([](Fake&f){f.reused=true;});rejects([](Fake&f){f.shortRead=true;});rejects([](Fake&f){f.unmapped=true;});rejects([](Fake&f){f.depFail=true;});rejects([](Fake&f){f.wowFail=true;});rejects([](Fake&f){f.dep=1;});rejects([](Fake&f){f.dep=2;});rejects([](Fake&f){f.changed=true;});rejects([](Fake&f){f.mutate=true;});rejects([](Fake&f){f.wrongFile=true;});
 rejects([](Fake&f){f.p[0x1000]^=1;});rejects([](Fake&f){f.b[0x1000]^=1;});rejects([](Fake&f){Fake::set(f.p,0x2000,0);});rejects([](Fake&f){Fake::set(f.p,0x2004,131);});
 rejects([](Fake&f){Fake::set(f.p,0x2004,132);});rejects([](Fake&f){Fake::set(f.p,0x2004,133);});
 for(auto off:{468,664,668})rejects([off](Fake&f){Fake::set(f.p,0x2000+off,2);});for(auto off:{468,664})rejects([off](Fake&f){Fake::set(f.p,0x2000+off,0);});
 rejects([](Fake&f){f.rpcFail=true;});rejects([](Fake&f){f.rpcStatus=3;});rejects([](Fake&f){f.snapshotMutate=true;});rejects([](Fake&f){f.session.word[8]=9;});rejects([](Fake&f){f.session.word[12]=9;});
 Fake off;Fake::set(off.p,0x2000+468,0);auto observation=checked(off,false);assert(observation.parent==0&&off.policies==0);
 bool caught=false;try{inspect(good,binding,7,9,0x11000000);}catch(const std::runtime_error&){caught=true;}assert(caught); // legacy no-RPC entry is fail-closed
 Binding bad=binding;bad.config.rva=0x3e00;caught=false;try{validate(bad);}catch(...){caught=true;}assert(caught);bad=binding;bad.config.childOffset=0;caught=false;try{validate(bad);}catch(...){caught=true;}assert(caught);
 assert(!bounded(0xffffffff,8,4096));std::cout<<"SIMULATED: actual core passed AIL2 RPC/token/config gates and negative cases\n";
 return 0;
}
