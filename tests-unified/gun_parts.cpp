#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "ads_part_binding.hpp"
#include "motion_action_json.hpp"
using u32=unsigned;using u8=unsigned char;
template<class T>static T& field(void* p,u32 offset){return *reinterpret_cast<T*>((u8*)p+offset);}
#include "UniversalRigidPose.h"
#include "GripSpace.h"
static u8 clip[96]={1},pose[70*72],renderer[512];
static u32 lod=1,mask=128,reads,lookups,epoch=1;
static bool animated;
static bool RootReadAssetFrame(void*,u32 slot,u32 frame,PoseMatrix* out){
 ++reads;*out=PoseIdentity();if(animated&&slot==61&&frame==5)out->a[12]=.1f;return true;
}
#include "AdsPoseBasis.h"
namespace AdsPoseReference {enum{Mounted=1};static unsigned source=Mounted;}
static struct {void* sightIdle;u32 sightBranch;} root_cache={clip,0};
static struct {void* instance;u32 start;} root_reload={pose,1};
static bool RootAdsSightMainThread(){return true;}
static bool RootAdsSightOwner(void*,void*,bf2oe_ads_sight::Owner& v){
 v.lod=lod;v.renderer=(u32)renderer;v.meshTemplate=2;v.aimEpoch=epoch;v.idleBundle=(u32)clip;return true;
}
static u32 SideZoomNativeLod(void*){return 1;}
static void* RootSingleAnimation(void* p){return p;}
static int lookup(bf2oe_ads_sight::Owner* v,u32* token){
 ++lookups;if(*token||v->verifiedParts!=bf2oe_ads_sight::PartQuery)return 0;
 v->verifiedParts=mask;return bf2oe_ads_sight::PartReply;
}
static auto ads_sight_lookup=&lookup;
#include "ReloadParts.h"
static bool closePose(const PoseMatrix& a,const PoseMatrix& b){
 for(u32 k=0;k<16;k++)if(!(std::fabs(a.a[k]-b.a[k])<.00002f))return false;
 return true;
}
static bf2oe_sight::Borrowed mesh;
static u8 vb[65536*48];
static int test(u32& checks){
#define CHECK(x) do{++checks;if(!(x))return __LINE__;}while(0)
 const auto id=PoseIdentity();
 auto pivot=PoseFromQuat(PoseUnit({.2f,.4f,.3f,1}));pivot.a[12]=.15f;pivot.a[14]=-.19f;
 auto dest=PoseFromQuat(PoseUnit({0,.2f,.1f,1}));dest.a[13]=-.06f;
 for(int i=0;i<=100;i++){
  auto live=PoseFromQuat(PoseUnit({.003f*i,.005f*i,-.002f*i,1}));live.a[12]=i*.001f;
  auto motion=PoseFromQuat(PoseUnit({.001f*i,0,0,1}));motion.a[14]=-.001f*i;
  GunParts::Basis frame;frame.bind(live,id,dest);
  auto relative=frame.local(PoseMul(pivot,live));
  CHECK(closePose(frame.transfer(relative,pivot,dest),id));
  relative=frame.local(PoseMul(PoseMul(motion,pivot),live));
  CHECK(closePose(frame.transfer(relative,pivot,dest),motion));
 }
 field<unsigned short>(clip,0x3c)=11;field<u32>(renderer,0x1dc)=8;
 CHECK(ReloadParts::select(nullptr,nullptr,pose,1)==128&&reads==6);
 CHECK(ReloadParts::select(nullptr,nullptr,pose,1)==128&&reads==6);
 mask=0;CHECK(!ReloadParts::select(nullptr,nullptr,pose,1));
 lod=0;mask=128;CHECK(!ReloadParts::select(nullptr,nullptr,pose,1));
 lod=1;epoch++;animated=true;CHECK(!ReloadParts::select(nullptr,nullptr,pose,1));
 u32 prior=lookups;CHECK(!ReloadParts::select(nullptr,nullptr,pose,1)&&lookups==prior);
 epoch++;animated=false;CHECK(ReloadParts::select(nullptr,nullptr,pose,1)==128);
 for(u32 j=0;j<70;j++)field<PoseMatrix>(pose,j*72)=id;
 static PoseMatrix staged[69];
 for(auto& m:staged)m=id;
 staged[53]=pivot;
 ReloadParts::align(nullptr,nullptr,pose,1,staged,54);CHECK(closePose(staged[60],id));
 ReloadParts::align(nullptr,nullptr,pose,1,staged,69);CHECK(closePose(staged[60],pivot));
 CHECK(closePose(staged[59],id)&&closePose(staged[61],id));
 PoseMatrix saved[15];u8 raw[sizeof pose];memcpy(raw,pose,sizeof pose);
 CHECK(ReloadParts::apply(pose,pivot,128,saved)==128);
 CHECK(closePose(field<PoseMatrix>(pose,61*72),pivot));
 CHECK(!memcmp(pose,raw,61*72)&&!memcmp(pose+62*72,raw+62*72,8*72));
 ReloadParts::restore(pose,128,saved);CHECK(!memcmp(pose,raw,sizeof pose));
 bf2oe_motion_schedule::PartSample sample={};sample.count=8;sample.before.valid=128;
 std::ostringstream json;bf2oe_motion_schedule::parts_json(json,sample);
 CHECK(json.str().find("[7,0,0,0,0,0,0,0]")!=std::string::npos);
 mesh.stride=48;mesh.count=2;mesh.vb=vb;mesh.vcount=96;
 for(u32 i=0;i<4;i++){
  mesh.lod[i/2].n=2;mesh.lod[i/2].segments[i%2]={i*24,0,24,8,0};
  for(u32 k=0;k<24;k++){
   u8* v=vb+(i*24+k)*48;v[24]=(i%2)?7:0;field<float>(v,0)=k*.002f+(i==1?.2f:0);
  }
 }
 CHECK(bf2oe_part_binding::split(mesh,1)==128);
 CHECK(!bf2oe_part_binding::split(mesh,0));
 vb[72*48+24]=16;CHECK(!bf2oe_part_binding::split(mesh,1));
 vb[72*48+24]=7;field<float>(vb,72*48)=.4f;CHECK(!bf2oe_part_binding::split(mesh,1));
 FILE* motion=nullptr;fopen_s(&motion,"motion.dat","rb");
 if(motion){
  PoseMatrix m[7];u32 frames=0;
  while(fread(m,sizeof(m),1,motion)==1){
   GunParts::Basis basis;basis.bind(m[0],m[1],m[2]);
   CHECK(closePose(basis.transfer(basis.local(m[3]),m[4],m[5]),m[6]));
   frames++;
  }
  CHECK(frames&&feof(motion));fclose(motion);
 }
 FILE* data=nullptr;fopen_s(&data,"assets.dat","rb");
 if(data){
  FILE* log=nullptr;fopen_s(&log,"masks.txt","w");CHECK(log);
  while(fread(&mesh.lod[0].n,4,1,data)==1){
   mesh.vcount=0;
   for(u32 i=0;i<2;i++){
    auto& l=mesh.lod[i];if(i)CHECK(fread(&l.n,4,1,data)==1);
    CHECK(l.n<=128);
    for(u32 j=0;j<l.n;j++){
     auto& s=l.segments[j];s.first=mesh.vcount;
     CHECK(fread(&s.n,4,3,data)==3&&s.n<=65536-mesh.vcount);
     CHECK(fread(vb+48*mesh.vcount,48,s.n,data)==s.n);mesh.vcount+=s.n;
    }
   }
   fprintf(log,"%u\n",bf2oe_part_binding::split(mesh,1));
  }
  fclose(log);fclose(data);
 }
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 u32 checks=0;const int line=test(checks);
 FILE* out=nullptr;if(!fopen_s(&out,"checks.txt","w")){fprintf(out,"%d %u",line,checks);fclose(out);}
}
