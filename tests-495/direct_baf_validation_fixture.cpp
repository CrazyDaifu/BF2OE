#include <windows.h>
#include <cstdio>
#include <vector>
#include "DirectBafValidation.h"

using Bytes = std::vector<unsigned char>;

static void Append(Bytes& bytes,unsigned value,unsigned width){
 for(unsigned i=0;i<width;++i)bytes.push_back(static_cast<unsigned char>(value>>(8*i)));
}
static void Set(Bytes& bytes,unsigned offset,unsigned value,unsigned width){
 for(unsigned i=0;i<width;++i)bytes[offset+i]=static_cast<unsigned char>(value>>(8*i));
}
static Bytes MakeBaf(unsigned frames,const std::vector<unsigned>& ids){
 Bytes stream,channel;
 Append(stream,4,4);
 Append(stream,static_cast<unsigned>(ids.size()),2);
 for(unsigned id:ids)Append(stream,id,2);
 Append(stream,frames,4);
 Append(stream,14,1);

 unsigned left=frames;
 while(left>2){
  const unsigned run=left<127?left:127;
  Append(channel,0x0280|run,2);
  Append(channel,0,2);
  left-=run;
 }
 if(left){
  Append(channel,((left+1)<<8)|left,2);
  for(unsigned i=0;i<left;++i)Append(channel,i,2);
 }
 const unsigned words=static_cast<unsigned>(channel.size()/2);
 for(size_t i=0;i<ids.size();++i){
  Append(stream,7*words,2);
  for(unsigned c=0;c<7;++c){
   Append(stream,words,2);
   stream.insert(stream.end(),channel.begin(),channel.end());
  }
 }
 return stream;
}

struct Checks {
 unsigned count=0;
 const char* failure=nullptr;
 void Verify(bool result,const char* name){
  if(result)++count;
  else if(!failure)failure=name;
 }
 void Reject(const Bytes& bytes,const char* name){
  DirectBafInfo info{9,9,9};
  Verify(!DirectBafValidate(bytes.data(),static_cast<unsigned>(bytes.size()),info)&&
         !info.frames&&!info.tracks&&!info.maximumBone,name);
 }
};

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 Checks checks;
 const Bytes valid=MakeBaf(129,{54,62});
 DirectBafInfo info{};
 checks.Verify(DirectBafValidate(valid.data(),static_cast<unsigned>(valid.size()),info)&&
               info.frames==129&&info.tracks==2&&info.maximumBone==62,"mixed block types");
 const unsigned validSize=static_cast<unsigned>(valid.size());
 for(unsigned prefix=0;prefix<validSize;++prefix){
  info={9,9,9};
  checks.Verify(!DirectBafValidate(valid.data(),prefix,info)&&
                !info.frames&&!info.tracks&&!info.maximumBone,"every truncated prefix");
 }
 checks.Verify(!DirectBafValidate(nullptr,100,info),"null data");

 Bytes changed=valid;
 Set(changed,0,5,4);checks.Reject(changed,"version");
 changed=valid;Set(changed,4,0,2);checks.Reject(changed,"zero tracks");
 changed=valid;Set(changed,4,256,2);checks.Reject(changed,"tracks exceed native byte");
 changed=valid;Set(changed,8,54,2);checks.Reject(changed,"duplicate bone ID");
 changed=valid;Set(changed,10,0,4);checks.Reject(changed,"zero frames");
 changed=valid;Set(changed,10,65536,4);checks.Reject(changed,"frames exceed native short");
 changed=valid;Set(changed,14,0,1);checks.Reject(changed,"zero precision");
 changed=valid;Set(changed,14,16,1);checks.Reject(changed,"precision overflow");
 changed=valid;Set(changed,15,1,2);checks.Reject(changed,"allocation smaller than channel");
 changed=valid;Set(changed,15,65535,2);checks.Reject(changed,"uninitialized extra samples");
 changed=valid;Set(changed,17,0,2);checks.Reject(changed,"empty channel");
 changed=valid;Set(changed,19,0x0280,2);checks.Reject(changed,"zero run");
 changed=valid;Set(changed,19,0x037f,2);checks.Reject(changed,"incorrect literal stride");
 changed=valid;Set(changed,19,0x03ff,2);checks.Reject(changed,"incorrect constant stride");
 changed=valid;Set(changed,19,0x02fe,2);checks.Reject(changed,"incomplete frame coverage");
 changed=valid;Set(changed,10,128,4);checks.Reject(changed,"excess frame coverage");
 changed=valid;changed.push_back(0);checks.Reject(changed,"trailing bytes");

 std::vector<unsigned> maximumTracks;
 for(unsigned i=0;i<255;++i)maximumTracks.push_back(i);
 maximumTracks.back()=65535;
 changed=MakeBaf(1,maximumTracks);
 checks.Verify(DirectBafValidate(changed.data(),static_cast<unsigned>(changed.size()),info)&&
               info.frames==1&&info.tracks==255&&info.maximumBone==65535,"native max track and ID storage");
 changed=MakeBaf(65535,{0});
 checks.Verify(DirectBafValidate(changed.data(),static_cast<unsigned>(changed.size()),info)&&
               info.frames==65535,"native max frame storage");

 FILE* report=std::fopen("direct-baf-fixture.txt","wb");
 if(!report)ExitProcess(2);
 std::fprintf(report,"%u\n%s\n",checks.count,checks.failure?checks.failure:"");
 std::fclose(report);
 if(checks.failure)ExitProcess(1);
}
