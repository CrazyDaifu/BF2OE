// Pure owned-buffer projection/encoding. No process handles or game pointers are dereferenced.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <stdexcept>
#include <utility>
using U=std::uint32_t;using Q=std::uint64_t;
constexpr U LOW=0x40000000,BOOL2=0x80000000,MAX_CHECKS=67894,CAPACITY=814728;
U word(const unsigned char* p){U v;std::memcpy(&v,p,4);return v;}
struct Cursor {
 const unsigned char* p;size_t left;
 const unsigned char* take(size_t n){if(n>left)throw std::runtime_error("cluster projection seed truncated");auto result=p;p+=n;left-=n;return result;}
 U next(){return word(take(4));}
};
extern "C" __declspec(dllexport) int cluster_checks_v1(
 const unsigned char* seed,size_t seed_size,
 const unsigned char* clusters,size_t cluster_bytes,const unsigned char* portals,size_t portal_bytes,
 const unsigned char* weights,size_t weight_bytes,unsigned char* output,size_t output_size,
 U* result,char* error,size_t error_size){
 try {
  if(!seed||!clusters||!portals||!weights||!output||output_size!=CAPACITY||!result)
   throw std::runtime_error("cluster projection buffer contract");
  Cursor c{seed,seed_size};if(std::memcmp(c.take(8),"CLCHECK1",8))throw std::runtime_error("cluster projection seed identity");
  U counts[3],pointers[3],reads[4];for(auto& n:counts)n=c.next();for(auto& n:pointers)n=c.next();
  const U enabled_count=c.next(),terminal_goal=c.next();for(auto& n:reads)n=c.next();const U extras=c.next();
  if(enabled_count!=counts[0]||!enabled_count||enabled_count>8192||extras>64)
   throw std::runtime_error("cluster projection dimensions");
  const unsigned char* indices[4];for(U i=0;i<4;++i)indices[i]=c.take(size_t(reads[i])*4);
  const auto* enabled=c.take(enabled_count);for(U i=0;i<enabled_count;++i)if(enabled[i]>1)throw std::runtime_error("cluster projected expected value");
  std::map<std::pair<U,U>,U> required;
  auto projected=[](U value,U kind){return kind==LOW?value&65535u:U(bool((value>>16)&255));};
  auto add=[&](Q address,U value,U kind=0){
   if(address%4)throw std::runtime_error("cluster required-word alignment");
   if(address<0x10000||address>0xfffffffc)throw std::runtime_error("cluster validation word bounds");
   const U a=U(address);const auto key=std::make_pair(kind,a);auto old=required.find(key);
   if(old!=required.end()&&old->second!=value)throw std::runtime_error("conflicting validation projection");
   if(kind){auto exact=required.find({0,a});if(exact!=required.end()&&projected(exact->second,kind)!=value)throw std::runtime_error("conflicting exact/projected validation word");}
   else for(U k:{LOW,BOOL2}){auto other=required.find({k,a});if(other!=required.end()&&projected(value,k)!=other->second)throw std::runtime_error("conflicting exact/projected validation word");}
   required[key]=value;
  };
  for(U lane=0;lane<3;++lane){
   const U stride=lane==0?16u:lane==1?20u:4u;const auto* raw=lane==0?clusters:lane==1?portals:weights;
   const size_t bytes=lane==0?cluster_bytes:lane==1?portal_bytes:weight_bytes;
   for(U i=0;i<reads[lane];++i){const U index=word(indices[lane]+size_t(i)*4);
    if(index>=counts[lane])throw std::runtime_error("worker read index outside owned array");
    const Q offset=Q(index)*stride;if(offset+stride>bytes)throw std::runtime_error("cluster owned row alignment/size");
    const auto* row=raw+size_t(offset);const Q a=Q(pointers[lane])+offset;
    if(lane==0){add(a+8,word(row+8));add(a+12,word(row+12)&65535u,LOW);}
    else if(lane==1){for(U j:{0u,4u,8u,16u})add(a+j,word(row+j));add(a+12,word(row+12)&65535u,LOW);}
    else add(a,word(row));
   }
  }
  for(U i=0;i<reads[3];++i){const U index=word(indices[3]+size_t(i)*4);if(index>=enabled_count)throw std::runtime_error("worker enabled read index outside owned overlay");add(Q(pointers[0])+Q(index)*16+12,enabled[index],BOOL2);}
  if(terminal_goal!=0xffffffff){if(terminal_goal>=enabled_count||enabled[terminal_goal])throw std::runtime_error("disabled goal terminal requires owned goal false");add(Q(pointers[0])+Q(terminal_goal)*16+12,0,BOOL2);}
  for(U i=0;i<extras;++i){const U address=c.next(),value=c.next();add(address,value);}
  if(c.left)throw std::runtime_error("cluster projection seed trailing bytes");
  if(required.empty()||required.size()>MAX_CHECKS)throw std::runtime_error("cluster validation capacity");
  size_t used=0;auto put=[&](U value){if(used+4>output_size)throw std::runtime_error("cluster validation byte capacity");std::memcpy(output+used,&value,4);used+=4;};
  for(auto it=required.begin();it!=required.end();){const U kind=it->first.first,first=it->first.second;auto end=it;U n=1;
   while(++end!=required.end()&&end->first.first==kind&&Q(end->first.second)==Q(first)+Q(n)*4)++n;
   put(first);put(n|kind);for(auto row=it;row!=end;++row)put(row->second);it=end;
  }
  result[0]=U(required.size());result[1]=U(used);return 1;
 }catch(const std::exception& e){if(error&&error_size){const size_t n=std::min(error_size-1,std::strlen(e.what()));std::memcpy(error,e.what(),n);error[n]=0;}return 0;}
}
