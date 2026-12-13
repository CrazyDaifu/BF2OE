#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using U=std::uint32_t;using Q=std::uint64_t;using Bytes=std::vector<unsigned char>;
using Read=int(*)(U,U,unsigned char*);
constexpr U SIZE=0x10000,NODES=0x4400,STRIDE=44,MAX_NODES=201,MAX_WORDS=4096,CHECK_CAPACITY=0x4000;
struct Cursor {
 const unsigned char* p;size_t left;
 const unsigned char* take(size_t size){if(size>left)throw std::runtime_error("native mailbox seed truncated");auto result=p;p+=size;left-=size;return result;}
 U word(){U v;std::memcpy(&v,take(4),4);return v;}
};
U word(const unsigned char* p){U value;std::memcpy(&value,p,4);return value;}
void put(unsigned char* out,U at,U value){std::memcpy(out+at,&value,4);}
float number(U bits){float v;std::memcpy(&v,&bits,4);return v;}
void message(char* out,size_t capacity,const char* text){if(!out||!capacity)return;const size_t n=std::min(capacity-1,std::strlen(text));std::memcpy(out,text,n);out[n]=0;}
struct Memory {
 enum Phase{GENERATION=0,COST_OBJECT=1,COST_POINTERS=2,COST_RECORDS=3};
 Read callback;Q calls=0,bytes=0,queries=0,cost_calls=0,cost_bytes=0;std::array<Q,4> phase_calls{},phase_bytes{};
 Bytes read(U address,U size,Phase phase){Bytes out(size);++calls;bytes+=size;++phase_calls[phase];phase_bytes[phase]+=size;if(!callback(address,size,out.data()))throw std::runtime_error("short mailbox input read");return out;}
 void stats(Q* out,Q words=0,Q encoded=0)const{if(!out)return;out[0]=calls;out[1]=bytes;out[2]=words;out[3]=encoded;out[4]=queries;out[5]=cost_calls;out[6]=cost_bytes;for(size_t i=0;i<4;++i){out[7+i*2]=phase_calls[i];out[8+i*2]=phase_bytes[i];}}
};
extern "C" __declspec(dllexport) int pack_mailbox(const unsigned char* seed,size_t seed_size,Read callback,
 unsigned char* packet,size_t packet_size,Q* stats,char* error,size_t error_capacity){
 Memory memory{callback};
 try {
  if(!seed||!callback||!packet||packet_size!=SIZE||!stats)throw std::runtime_error("native mailbox output contract");
  Cursor c{seed,seed_size};const auto* magic=c.take(8);const bool numeric=!std::memcmp(magic,"NMCOST03",8),canonical=numeric||!std::memcmp(magic,"NMCOST02",8);
  if(!canonical&&std::memcmp(magic,"NMCOST01",8))throw std::runtime_error("native mailbox seed identity");
  std::array<U,34> h{};for(auto& v:h)v=c.word();
  double worker_cost=0;if(canonical)std::memcpy(&worker_cost,c.take(8),8);
  const U resource=h[0],tid=h[1],sequence=h[2],owner=h[3],manager=h[4],tree=h[5],cost_object=h[6];
  const U count=h[10],nodes_base=h[11],result_node=h[12],allocation=h[13],slot=h[14],cost_count=h[21];
  if(slot>=8||count<2||count>MAX_NODES||h[25]!=count*(numeric?20:STRIDE)||h[26]!=count)throw std::runtime_error("adoption node count");
  const Q expected=Q(allocation)+0x410000+Q(slot)*SIZE+NODES;
  if(expected+Q(count)*STRIDE>0x100000000ULL||nodes_base!=expected||result_node!=expected+Q(count-1)*STRIDE)throw std::runtime_error("fake node allocation identity");
  const unsigned char* raw=c.take(h[25]);const unsigned char* path=c.take(size_t(h[26])*4);
  if(cost_count<1||cost_count>64)throw std::runtime_error("owned cost count");
  const unsigned char* costs=c.take(size_t(cost_count)*4);
  const U begin=c.word(),end=c.word(),capacity=c.word();const auto* records=c.take(size_t(cost_count)*4);
  auto aligned=[](U address){return address>=0x10000&&address<=0xfffffffcu&&!(address&3);};
  if(!aligned(cost_object)||cost_object>0xfffffff0u||!aligned(begin)||!aligned(end)||!aligned(capacity)||Q(begin)+Q(cost_count)*4!=end||end>capacity||Q(capacity)-begin>1024*1024)throw std::runtime_error("owned cost vector bounds/identity");
  std::map<U,U> cost_words;
  for(U i=0;i<cost_count;++i){const U pointer=word(records+i*4),expected_cost=word(costs+i*4);
   if(!aligned(pointer)||!std::isfinite(number(expected_cost)))throw std::runtime_error("owned cost record bounds/value");
   const auto found=cost_words.find(pointer);if(found!=cost_words.end()&&found->second!=expected_cost)throw std::runtime_error("conflicting owned cost pointer values");cost_words[pointer]=expected_cost;
  }
  const unsigned char* alt=c.take(size_t(h[22])*4);const unsigned char* regions=c.take(size_t(h[23])*4);
  if(h[27]!=c.left)throw std::runtime_error("native mailbox span seed size");
  const auto table=memory.read(allocation+0xB000,64*32,Memory::GENERATION);U matches=0;const unsigned char* matched=nullptr;
  for(U i=0;i<64;++i)if(word(table.data()+i*32)==resource){++matches;matched=table.data()+i*32;}
  if(matches!=1)throw std::runtime_error("request generation slot unavailable");
  if(word(matched+4)!=tid||word(matched+8)!=sequence||word(matched+12)!=owner||word(matched+24)!=manager)throw std::runtime_error("request generation changed before publication");
  const U startptr=word(matched+16),goalptr=word(matched+20);
  Bytes expanded;if(numeric)expanded.resize(size_t(count)*STRIDE);
  for(U i=0;i<count;++i){
   const U parent=i?(canonical&&!numeric?0x10000:nodes_base)+(i-1)*STRIDE:0;
   std::array<U,11> fields{};
   if(numeric){const auto* wire=raw+i*20;fields={0,0,parent,parent,word(path+i*4),word(wire),word(wire+4),i,word(wire+8),word(wire+12),word(wire+16)};}
   const unsigned char* node=numeric?reinterpret_cast<const unsigned char*>(fields.data()):raw+i*STRIDE;
   if(canonical&&(word(node)||word(node+4)))throw std::runtime_error("worker prepared node structure");
   if(word(node+8)!=parent||word(node+12)!=parent||word(node+16)!=word(path+i*4))throw std::runtime_error("fake node chain");
   if(word(node+28)!=i)throw std::runtime_error("invalid fake node fields");
   for(U offset:{20u,24u,32u,36u,40u})if(!std::isfinite(number(word(node+offset))))throw std::runtime_error("invalid fake node fields");
   if(canonical&&!i&&(word(node+20)||word(node+24)||std::memcmp(node+32,h.data()+28,12)))throw std::runtime_error("worker prepared start node");
   if(numeric)std::memcpy(expanded.data()+i*STRIDE,node,STRIDE);
  }
  if(numeric)raw=expanded.data();
  if(canonical){
   const double final_cost=number(word(raw+(count-1)*STRIDE+24));const double delta=std::abs(final_cost-worker_cost);
   if(!std::isfinite(worker_cost)||!(delta<=1e-3||delta<=1e-4*std::max(std::abs(final_cost),std::abs(worker_cost))))
    throw std::runtime_error("reconstructed simple-chain cost differs from worker");
  }
  std::vector<std::pair<U,U>> required;
  required.reserve(std::min<size_t>(seed_size/4,MAX_WORDS));
  auto add=[&](Q address,const unsigned char* data,U size){
   if(address%4||size%4||address<0x10000||address+size>0x100000000ULL)throw std::runtime_error("unaligned validation word range");
   for(U i=0;i<size;i+=4)required.emplace_back(U(address+i),word(data+i));
  };
  for(U i=0;i<h[24];++i){const U address=c.word(),size=c.word();add(address,c.take(size),size);}
  if(c.left)throw std::runtime_error("native mailbox trailing seed");
  std::array<U,4> endpoint{h[15],h[28],h[29],h[30]};add(Q(startptr)+0x10,reinterpret_cast<unsigned char*>(endpoint.data()),4);add(Q(startptr)+0x20,reinterpret_cast<unsigned char*>(endpoint.data()+1),12);
  endpoint={h[16],h[31],h[32],h[33]};add(Q(goalptr)+0x10,reinterpret_cast<unsigned char*>(endpoint.data()),4);add(Q(goalptr)+0x20,reinterpret_cast<unsigned char*>(endpoint.data()+1),12);
  std::sort(required.begin(),required.end(),[](const auto&a,const auto&b){return a.first<b.first;});
  size_t unique=0;
  for(const auto& item:required){
   if(unique&&required[unique-1].first==item.first){
    if(required[unique-1].second!=item.second)throw std::runtime_error("conflicting validation words");
   }else required[unique++]=item;
  }
  required.resize(unique);
  if(required.empty()||required.size()>MAX_WORDS)throw std::runtime_error("path validation word capacity");
  Bytes checks;auto append=[&](U value){const auto at=checks.size();checks.resize(at+4);std::memcpy(checks.data()+at,&value,4);};
  for(auto it=required.begin();it!=required.end();){const U first=it->first;auto finish=it;U n=1;while(++finish!=required.end()&&Q(finish->first)==Q(first)+Q(n)*4)++n;
   append(first);append(n);for(auto j=it;j!=finish;++j)append(j->second);it=finish;
  }
  if(checks.size()>CHECK_CAPACITY)throw std::runtime_error("path validation byte capacity");
  // Geometry remains in the original ordered comparison stream. Its current
  // bytes are checked and copied by the original owner before adoption, then
  // checked against this expected stream by the host after proof harvest.
  // No live geometry callback is issued by this packer.
  // Cost addresses and values are owned preparation inputs. No live cost
  // callback or VirtualQueryEx occurs here; the original owner's final cost
  // traversal compares current structure/values and emits the actual CST1.
  auto configuration=[&](const unsigned char* keys,U n,U pointer,U max){if(n>512||(!pointer&&n))throw std::runtime_error("invalid owned configuration keys");for(U i=0;i<n;++i){const U value=word(keys+i*4);if(value>max)throw std::runtime_error("invalid owned configuration key");if(i&&value<=word(keys+(i-1)*4))throw std::runtime_error("invalid owned configuration keys");}};
  configuration(alt,h[22],h[18],0xFFFFFFFF);configuration(regions,h[23],h[19],0xFFFF);
  std::memset(packet,0,SIZE);
  for(const auto& item:std::initializer_list<std::pair<U,U>>{{0,1},{4,h[20]},{8,resource},{12,tid},{16,sequence},{20,owner},{24,manager},{28,tree},{32,cost_object},{36,h[7]},{40,h[8]},{44,h[9]},{48,count},{52,U(required.size())},{56,cost_count},{60,h[17]},{64,h[18]},{68,h[19]},{72,result_node},{76,begin},{80,end},{84,startptr},{88,goalptr},{92,h[15]},{96,h[16]},{124,U(checks.size())},{168,h[22]},{180,h[23]}})put(packet,item.first,item.second);
  std::memcpy(packet+0x64,h.data()+28,24);std::memcpy(packet+0x100,checks.data(),checks.size());
  for(U i=0;i<cost_count;++i){put(packet,0x4100+i*8,word(records+i*4));put(packet,0x4104+i*8,word(costs+i*4));}
  put(packet,0xd1f0,capacity);
  std::memcpy(packet+NODES,raw,size_t(count)*STRIDE);
  if(canonical&&!numeric)for(U i=0;i<count;++i){const U parent=i?nodes_base+(i-1)*STRIDE:0;put(packet,NODES+i*STRIDE+8,parent);put(packet,NODES+i*STRIDE+12,parent);}
  std::memcpy(packet+0x8000,alt,size_t(h[22])*4);std::memcpy(packet+0x8800,regions,size_t(h[23])*4);
  memory.stats(stats,required.size(),checks.size());return 1;
 }catch(const std::exception& ex){memory.stats(stats);message(error,error_capacity,ex.what());return 0;}
}
