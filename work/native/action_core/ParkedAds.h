#pragma once
// Some ADS assets park the main weapon above the camera while leaving
// the sight parts together on axis. Mesh1 is then not a grip anchor.
namespace PoseBaseline {
// All comparisons use row-vector equipment transforms in camera space.
static bool sample(void* clip,u32 frame,PoseMatrix& camera,PoseMatrix& gun){
 PoseMatrix root,mesh;
 if(!RootReadAssetFrame(clip,0,frame,&camera)||!RootReadAssetFrame(clip,1,frame,&root)||
    !RootReadAssetFrame(clip,54,frame,&mesh))return false;
 gun=PoseMul(PoseMul(mesh,root),PoseInv(camera));
 return PoseRigid(gun);
}
static float separation2(const PoseMatrix& a,const PoseMatrix& b){
 float d=0;for(u32 i=12;i<15;i++){const float v=a.a[i]-b.a[i];d+=v*v;}return d;
}
}
namespace ParkedAds {
constexpr u32 Last=58;
static bool aligned(const PoseMatrix& a,const PoseMatrix& b){
 float d=0;
 for(u32 i=0;i<3;i++)for(u32 j=0;j<3;j++){
  const float v=a.a[4*i+j]-b.a[4*i+j];d+=v*v;
 }
 return d<.0025f;
}
// Return only the proven contiguous equipment range. Four aligned sight
// parts suffice on legacy assets. Shorter clusters need a matching visible
// endpoint. A second pattern parks the whole grip below the camera.
static u32 extent(void* clip,const PoseMatrix& relative,const PoseMatrix& rootInCamera,
                  void* transition,bool* matched=nullptr){
 if(matched)*matched=false;
 if(!(relative.a[13]>.65f)||!clip||!PoseRigid(relative)||!PoseRigid(rootInCamera))return 0;
 PoseMatrix first={};
 u32 last=54;
 for(u32 i=55;i<=Last;i++){
  PoseMatrix local;
  if(!RootReadAssetFrame(clip,i,0,&local))continue;
  if(i!=last+1)return 0;
  const PoseMatrix part=PoseMul(local,rootInCamera);
  if(!PoseRigid(part)||!aligned(relative,part))return 0;
  if(i==55)first=part;
  else if(PoseBaseline::separation2(part,first)>.0001f)return 0;
  last=i;
 }
 if(last<56)return 0;
 const float dx=first.a[12]-relative.a[12],dz=first.a[14]-relative.a[14];
 const bool onAxis=relative.a[13]-first.a[13]>.7f&&dx*dx+dz*dz<.01f&&
    first.a[12]*first.a[12]+first.a[13]*first.a[13]<.09f&&first.a[14]>-.1f&&first.a[14]<.6f;
 if(onAxis&&last==Last&&!matched)return last;
 const u32 n=transition?field<unsigned short>(transition,0x3c):0;
 PoseMatrix camera,end;
 const bool ready=n>=2&&n<=10000&&PoseBaseline::sample(transition,n-1,camera,end)&&aligned(relative,end);
 const bool endpoint=ready&&onAxis&&PoseBaseline::separation2(first,end)<=.0001f;
 const bool split=ready&&!onAxis&&last>=57&&first.a[13]<-.7f&&
    relative.a[13]-end.a[13]>.7f&&end.a[13]-first.a[13]>.7f&&
    dx*dx+dz*dz<.09f&&first.a[14]>-.1f&&first.a[14]<.6f&&
    end.a[12]*end.a[12]+end.a[13]*end.a[13]<.09f&&end.a[14]>0&&end.a[14]<.6f;
 if(matched)*matched=endpoint||split;
 return ((onAxis&&last==Last)||endpoint||split)?last:0;
}
}
