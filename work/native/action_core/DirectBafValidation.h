#pragma once

struct DirectBafInfo {
 unsigned frames,tracks,maximumBone;
};

// Retail's loader trusts compressed word counts; its sampler trusts each
// block's stride and run. Validate their bounds before registering the file.
// Leave interpretation of the sample values to the native decoder.
namespace DirectBaf {
struct Cursor {
 const unsigned char* bytes;
 unsigned remaining;
 bool Read(unsigned width,unsigned& out){
  if(width>remaining)return false;
  out=0;
#ifdef _MSC_VER
  // Retail payloads have no CRT CPU-dispatch data.
#pragma loop(no_vector)
#endif
  for(unsigned i=0;i<width;++i)out|=static_cast<unsigned>(bytes[i])<<(8*i);
  bytes+=width;
  remaining-=width;
  return true;
 }
 bool TakeChannel(unsigned words,Cursor& out){
  if(!words||words>remaining/2)return false;
  const unsigned length=2*words;
  out={bytes,length};
  bytes+=length;
  remaining-=length;
  return true;
 }
};

inline bool ValidateChannel(Cursor channel,unsigned frames){
 unsigned covered=0;
 while(channel.remaining){
  unsigned header=0;
  if(!channel.Read(2,header))return false;
  const unsigned run=header&0x7f;
  const unsigned payload=(header&0x80)?1:run;
  if(!run||run>frames-covered||(header>>8)!=payload+1||payload>channel.remaining/2)return false;
  channel.bytes+=2*payload;
  channel.remaining-=2*payload;
  covered+=run;
 }
 return covered==frames;
}
}

inline bool DirectBafValidate(const unsigned char* bytes,unsigned size,DirectBafInfo& out){
 out={};
 if(!bytes)return false;
 DirectBaf::Cursor input={bytes,size};
 unsigned version=0,tracks=0;
 if(!input.Read(4,version)||version!=4||!input.Read(2,tracks)||!tracks||tracks>255)return false;

 unsigned short ids[255];
 unsigned maximumBone=0;
 for(unsigned i=0;i<tracks;++i){
  unsigned id=0;
  if(!input.Read(2,id))return false;
  for(unsigned previous=0;previous<i;++previous)if(ids[previous]==id)return false;
  ids[i]=static_cast<unsigned short>(id);
  if(maximumBone<id)maximumBone=id;
 }

 unsigned frames=0,precision=0;
 if(!input.Read(4,frames)||!frames||frames>65535||
    !input.Read(1,precision)||!precision||precision>15)return false;
 for(unsigned bone=0;bone<tracks;++bone){
  unsigned capacity=0;
  if(!input.Read(2,capacity))return false;
  for(unsigned c=0;c<7;++c){
   unsigned words=0;
   DirectBaf::Cursor channel={};
   if(!input.Read(2,words)||words>capacity||!input.TakeChannel(words,channel)||
      !DirectBaf::ValidateChannel(channel,frames))return false;
   capacity-=words;
  }
  if(capacity)return false;
 }
 if(input.remaining)return false;
 out={frames,tracks,maximumBone};
 return true;
}

// Direct inspection only accepts first-person bone slots. This check is
// independent of VFS mounts, native decoding and the factory in use.
constexpr unsigned DirectInspectBafMaxBytes=4u*1024*1024;
inline bool DirectInspectBafValidate(const unsigned char* bytes,unsigned size,DirectBafInfo& out){
 out={};
 return size<=DirectInspectBafMaxBytes&&DirectBafValidate(bytes,size,out)&&out.tracks<=70&&out.maximumBone<70;
}
