#pragma once
// Only the private helper pipe changes. Native packet validation and pin/lease
// ordering remain in observer_timed.cpp.
#include <sstream>
namespace publisher_wire {
static void append32(Bytes& b, uint32_t v) {
 const auto n=b.size(); b.resize(n+4); memcpy(b.data()+n,&v,4);
}
static Bytes encode(const Bytes& raw) {
 if(raw.empty())return {};
 if(raw.size()!=BF2OE_MAILBOX_SLOT_STRIDE)throw std::runtime_error("wire proof size");
 Bytes result={'P','W','B','1'};append32(result,static_cast<uint32_t>(raw.size()));
 append32(result,1);append32(result,0);uint32_t ranges=0;
 size_t cursor=0;
 while(cursor<raw.size()){
  uint32_t v=0;memcpy(&v,raw.data()+cursor,4);
  if(v==0){cursor+=4;continue;}
  const size_t begin=cursor;cursor+=4;
  while(cursor<raw.size()){
   memcpy(&v,raw.data()+cursor,4);if(v==0)break;cursor+=4;
  }
  append32(result,static_cast<uint32_t>(begin));append32(result,static_cast<uint32_t>(cursor-begin));
  result.insert(result.end(),raw.begin()+begin,raw.begin()+cursor);++ranges;
 }
 memcpy(result.data()+12,&ranges,4);
 if(result.size()>raw.size()+16){result.resize(16);uint32_t zero=0;memcpy(result.data()+8,&zero,4);memcpy(result.data()+12,&zero,4);result.insert(result.end(),raw.begin(),raw.end());}
 return result;
}
static void send(const std::string& metadata,const Bytes& proof,bool binary){
 if(!binary){std::cout<<metadata<<'\n'<<std::flush;return;}
 const auto encoded=encode(proof);const uint32_t sizes[2]={static_cast<uint32_t>(metadata.size()),static_cast<uint32_t>(encoded.size())};
 std::cout.write(reinterpret_cast<const char*>(sizes),sizeof(sizes));
 std::cout.write(metadata.data(),metadata.size());
 if(!encoded.empty())std::cout.write(reinterpret_cast<const char*>(encoded.data()),encoded.size());
 std::cout.flush();if(!std::cout)throw std::runtime_error("publisher binary response failed; pin state must be checked");
}
}
