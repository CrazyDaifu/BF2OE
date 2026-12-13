#pragma once
// Bounded, non-owning pose inputs to the existing B420 mixer. These are not
// animation instances, graph resources, event sources, or authored variants.
// Each queued contribution owns its own view until its hierarchy returns.
namespace WeaponFirePose {
enum {Capacity=64,Bones=70};
struct Track {unsigned short offset[6];const unsigned char* data;};
struct View {
 unsigned int asset[20];Track tracks[Bones];unsigned short ids[Bones],map[Bones];
 unsigned short samples[Bones][14];void* skeleton;unsigned int used;
};
static View views[Capacity]={0};
static View* Acquire(void* skeleton){
 for(unsigned int i=0;i<Capacity;i++)if(!views[i].used){views[i].used=1;views[i].skeleton=skeleton;return &views[i];}
 return 0;
}
static void Cancel(View* view){if(view){view->used=0;view->skeleton=0;}}
// Called only AFTER the outer native hierarchy returns. Queue emptiness alone
// is not a lifetime proof: 7F4D80 frees it before per-bone sampling at 7F4F8E.
static void Retire(void* skeleton){for(unsigned int i=0;i<Capacity;i++)if(views[i].used&&views[i].skeleton==skeleton)Cancel(&views[i]);}
static unsigned int Choose(bool main,bool side,bool slide,bool sprint,bool airborne){return main&&!side&&!slide&&!sprint&&!airborne?1u:0u;}
static bool Quantize(float value,unsigned int scale,short& out){
 float scaled=value*(float)scale;if(!(scaled>=-32767.0f&&scaled<=32767.0f))return false;
 // The /Zl /NODEFAULTLIB payload cannot import MSVC __ftol3. Decode the
 // already-bounded rounded IEEE float instead of a float-to-integer cast.
 union {float value;unsigned int bits;} rounded;rounded.value=scaled+(scaled<0?-.5f:.5f);
 unsigned int exponent=(rounded.bits>>23)&255u,magnitude=exponent<127u?0u:((rounded.bits&0x7fffffu)|0x800000u)>>(150u-exponent);
 out=(short)((rounded.bits&0x80000000u)?-(int)magnitude:(int)magnitude);return true;
}
// Two equal frames, not one: native 7FCD10 intentionally reads frame 0 AND 1
// at time zero. 0x0282 is a two-frame constant RLE block with two ushort words.
static bool Encode(View& v,unsigned int track,const float* quaternion,const float* position,unsigned int precision){
 if(track>=Bones||!quaternion||!position||precision<1||precision>15)return false;
 for(unsigned int c=0;c<7;c++){
  short value;if(!Quantize(c<4?quaternion[c]:position[c-4],c<4?32767u:((1u<<precision)-1u),value))return false;
  v.samples[track][c*2]=0x0282u;v.samples[track][c*2+1]=(unsigned short)value;
  if(c)v.tracks[track].offset[c-1]=(unsigned short)(c*2);
 }v.tracks[track].data=(const unsigned char*)v.samples[track];return true;
}
}
