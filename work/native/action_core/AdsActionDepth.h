#pragma once
// Distances in camera space. Preserve small motions and asymptotically
// approach 5 mm, without flattening the top of a bolt or reload stroke.
namespace AdsActionDepth {
constexpr float Knee=.003f,Limit=.005f;
static float soften(float value){
 const float a=value<0?-value:value;
 if(a<=Knee)return value;
 const float room=Limit-Knee;
 const float bounded=Knee+room*((a-Knee)/(a-Knee+room));
 return value<0?-bounded:bounded;
}
// Keep native residuals around their own origin. Only a mechanical
// action pays the depth limit; firing and walking keep their full stroke.
static float mechanical(float sample,float rest,float gain=1.f){
 return soften((sample-rest)*gain);
}
static float goal(float reference,float sample){
 return reference+mechanical(sample,reference);
}
static float weight(void* member){
 const float a=field<float>(member,0x28),b=field<float>(member,0x20),c=field<float>(member,0x24);
 if(!(a>=0&&a<=1.01f&&b>=0&&b<=1.01f&&c>=0&&c<=1.01f))return -1;
 const float w=a*b*c;
 return w<=1.01f?(w>1?1:w):-1;
}
static void translate(PoseMatrix& root,const PoseMatrix& camera,float change){
 for(u32 j=0;j<3;j++)root.a[12+j]+=camera.a[8+j]*change;
}
// The pure pose may still be moving between HIP and ADS. Constrain only
// the extra anti-clip translation. Never pull that transition to the sight.
static float withExtra(float anchor,float pure,float proposed){
 const float lo=pure<anchor-Limit?pure:anchor-Limit;
 const float hi=pure>anchor+Limit?pure:anchor+Limit;
 return proposed<lo?lo:proposed>hi?hi:proposed;
}
static float depth(const PoseMatrix& gun,const PoseMatrix& root,const PoseMatrix& camera){
 float z=0;
 for(u32 j=0;j<3;j++){
  const float x=gun.a[12]*root.a[j]+gun.a[13]*root.a[j+4]+gun.a[14]*root.a[j+8]+root.a[j+12];
  z+=(x-camera.a[j+12])*camera.a[8+j];
 }
 return z;
}
static void constrain(PoseMatrix& root,const PoseMatrix& gun,const PoseMatrix& camera,float baseline,float gain){
 const float dz=depth(gun,root,camera)-baseline;
 translate(root,camera,(soften(dz)-dz)*gain);
}
}
