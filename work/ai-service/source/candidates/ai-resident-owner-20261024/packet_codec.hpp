#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <stdexcept>
#include <algorithm>
namespace packet_codec {
using Buffer=std::vector<unsigned char>;
constexpr uint32_t SIZE=BF2OE_MAILBOX_SLOT_STRIDE, WORDS=SIZE/4, BITMAP=WORDS/8;
inline uint32_t u32(const unsigned char* p){uint32_t v;memcpy(&v,p,4);return v;}
inline void add(Buffer& b,uint32_t v){auto n=b.size();b.resize(n+4);memcpy(b.data()+n,&v,4);}
inline Buffer encode(const unsigned char* p,uint32_t size){
 if(size!=SIZE)throw std::runtime_error("PWB2 exact slot stride required");
 uint32_t used=0,ranges=0,nonzero=0;bool inRange=false;
 for(uint32_t i=0;i<WORDS;++i){const bool nz=u32(p+4*i)!=0;if(nz){++nonzero;used=4*(i+1);if(!inRange)++ranges;}inRange=nz;}
 const uint32_t rangeSize=16+8*ranges+4*nonzero,bitmapSize=16+BITMAP+4*nonzero,prefixSize=16+used;
 uint32_t mode=3,count=used,best=prefixSize;
 if(rangeSize<best){mode=1;count=ranges;best=rangeSize;}
 if(bitmapSize<best){mode=2;count=nonzero;best=bitmapSize;}
 Buffer b={'P','W','B','2'};b.reserve(best);add(b,SIZE);add(b,mode);add(b,count);
 if(mode==3){b.insert(b.end(),p,p+used);return b;}
 if(mode==2){
  b.resize(16+BITMAP,0);
  for(uint32_t i=0;i<WORDS;++i)if(u32(p+4*i)){b[16+i/8]|=static_cast<unsigned char>(1u<<(i%8));b.insert(b.end(),p+4*i,p+4*i+4);}
  return b;
 }
 for(uint32_t i=0;i<WORDS;){if(!u32(p+4*i)){++i;continue;}const auto begin=i++;while(i<WORDS&&u32(p+4*i))++i;add(b,4*begin);add(b,4*(i-begin));b.insert(b.end(),p+4*begin,p+4*i);}
 return b;
}
inline Buffer decode(const unsigned char* p,size_t length){
 if(length<16||memcmp(p,"PWB2",4)||u32(p+4)!=SIZE)throw std::runtime_error("PWB2 codec header");
 const uint32_t mode=u32(p+8),count=u32(p+12);Buffer b(SIZE,0);size_t cursor=16;
 if(mode==3){if(count>SIZE||count%4||length!=16+count)throw std::runtime_error("PWB2 prefix bounds");memcpy(b.data(),p+16,count);return b;}
 if(mode==2){
  if(count>WORDS||length!=16+BITMAP+size_t(count)*4)throw std::runtime_error("PWB2 bitmap bounds");cursor+=BITMAP;uint32_t seen=0;
  for(uint32_t i=0;i<WORDS;++i)if(p[16+i/8]&(1u<<(i%8))){if(cursor+4>length)throw std::runtime_error("PWB2 bitmap count");const auto v=u32(p+cursor);if(!v)throw std::runtime_error("PWB2 bitmap zero value");memcpy(b.data()+4*i,p+cursor,4);cursor+=4;++seen;}
  if(seen!=count||cursor!=length)throw std::runtime_error("PWB2 bitmap population");return b;
 }
 if(mode!=1||count>WORDS)throw std::runtime_error("PWB2 range mode/count");
 uint32_t previous=0;
 for(uint32_t i=0;i<count;++i){
  if(cursor+8>length)throw std::runtime_error("PWB2 range header");const uint32_t offset=u32(p+cursor),n=u32(p+cursor+4);cursor+=8;
  if(!n||(offset|n)&3||offset<previous||offset>SIZE||n>SIZE-offset||cursor+n>length)throw std::runtime_error("PWB2 range bounds/order");
  memcpy(b.data()+offset,p+cursor,n);cursor+=n;previous=offset+n;
 }
 if(cursor!=length)throw std::runtime_error("PWB2 trailing data");return b;
}
}
