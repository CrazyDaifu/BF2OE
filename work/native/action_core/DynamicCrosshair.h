#pragma once
#include "CrosshairPresentation.h"
#include "RendererImageContract.hpp"
extern "C" void __cdecl BF2OEDynamicCrosshairDiagnostic(u32,u32);
// B420 7A89F4 -> 7A5690, HUD-only consumer. Real deviation/zoom are never written.
// 623770/623908 scales deviation by muzzleVelocity * 0.01 before adding it
// along projectile up/right. Bound all 1024 entries of the native finite
// spread table, not a unit Gaussian scale or a sampled/theoretical envelope.
// This is an instantaneous axis bound, not a future impact prediction.
namespace DynamicCrosshair {
static volatile u32 rendererBase=0;
static volatile u32 lastWorldReport=0,lastWorldLogged=0,lastWorldReportTime=0;
static void reportWorld(u32 status){u32 now=clock_ms();if(status!=lastWorldReport)lastWorldReport=status;if(status!=lastWorldLogged&&u32(now-lastWorldReportTime)>=1000){lastWorldLogged=status;lastWorldReportTime=now;BF2OEDynamicCrosshairDiagnostic(2,status);}}
struct Trace {volatile u32 sequence;u32 calls,applied,reason,clock,actor,weapon,hud,gui,renderer,camera,deviationBits,fovBits,aspectBits,widthBits,heightBits,radiusXBits,radiusYBits,up,down,left,right;};
static bool finite(float x){return x==x&&x>-1.e20f&&x<1.e20f;}
static u32 bits(float x){union{float f;u32 u;}v;v.f=x;return v.u;}
static float tanHalf(float fov){float result;float half=fov*.5f;__asm{fld half} __asm{fptan} __asm{fstp st(0)} __asm{fstp result} return result;}
// HUD coordinates are transformed by the existing native HUD projection.
// Pixel conversion cancels viewport dimensions: rxHUD=(hudW/2)*slope/tanH.
static bool project(float dev,float vfov,float aspect,float width,float height,float& rx,float& ry){
 if(!finite(dev)||dev<0||dev>10000||!finite(vfov)||vfov<.01f||vfov>3.1f||!finite(aspect)||aspect<.1f||aspect>4||!finite(width)||!finite(height)||width<1||height<1||width>100000||height>100000)return false;
 float t=tanHalf(vfov);if(!finite(t)||t<=0)return false;
 float slope=dev*.01f;rx=width*.5f*slope*aspect/t;ry=height*.5f*slope/t;
 // Reject unrepresentable coordinates; do not clamp a larger spread smaller.
 return finite(rx)&&finite(ry)&&rx>=0&&ry>=0&&rx<1000000&&ry<1000000;
}
// B420 623A2E..623A47 initializes this finite table once, then sets ready.
// 6238A3..6238CD masks both indices to 1023; each axis can use every entry.
// Cache only after the native ready flag, never generate or advance RNG.
static bool tableBounds(const float* table,u32 count,float& low,float& high){
 if(!table||count!=1024)return false;
 low=high=table[0];
 for(u32 i=0;i<count;++i){float v=table[i];if(!finite(v))return false;if(v<low)low=v;if(v>high)high=v;}
 return low<0&&high>0;
}
static bool nativeBounds(float& low,float& high){
 static bool ready=false;static float cachedLow=0,cachedHigh=0;
 if(!ready){
  if(!*engine<const u8*>(0x9f5db0))return false;
  if(!tableBounds(engine<const float*>(0x9f4db0),1024,cachedLow,cachedHigh))return false;
  ready=true;
 }
 low=cachedLow;high=cachedHigh;return true;
}
static bool axisBound(float deviation,float low,float high,float offset,float& radius){
 if(!finite(deviation)||deviation<0||deviation>10000||!finite(low)||!finite(high)||low>=0||high<=0||!finite(offset))return false;
 // 623881..62388F skips ALL spread addition at deviation <= 0.01.
 if(deviation<=.01f){radius=0;return true;}
 // 6238E4/6238ED adds the component's stored up/right offsets. These
 // are already ballistic slope units, not camera recoil or zoom changes.
 float a=deviation*low+offset,b=deviation*high+offset;
 if(!finite(a)||!finite(b))return false;
 if(a<0)a=-a;
 if(b<0)b=-b;
 radius=a>b?a:b;return true;
}
static bool world(void*& camera,float& fov,float& aspect,u32& reason){
 u32 base=rendererBase;if(!base){reason=2;return false;}
 void* renderer=field<void*>((void*)base,0x23d098);if(!renderer){reason=2;return false;}
 void* rendererVtable=field<void*>(renderer,0);if(!rendererVtable||field<void*>(rendererVtable,0x48)!=(u8*)base+0xc9c0){reason=3;return false;}
 camera=field<void*>(renderer,0xf8);if(!camera){reason=4;return false;}
 if(field<void*>(camera,0)!=(u8*)base+0x21c968){reason=5;return false;}
 if(field<u32>(camera,0x18)!=0){reason=4;return false;}
 fov=field<float>(camera,0x24);aspect=field<float>(camera,0x30);if(base!=rendererBase){reason=2;return false;}return true;
}
}
extern "C" DynamicCrosshair::Trace DynamicCrosshairDebug={0};
extern "C" unsigned long __cdecl BF2OEDynamicCrosshairEnabled(){return RuntimeConfig.magic==0x32434642u&&RuntimeConfig.version==RuntimeConfigVersion&&RuntimeConfig.dynamicCrosshairEnabled?1u:0u;}
extern "C" u32 __cdecl BF2OEDynamicCrosshairRendererAttach(void* base,u32 enabled,bf2oe_renderer_image::ReadRange reader){
 using namespace DynamicCrosshair;u32 reason=0;bf2oe_renderer_image::View image={nullptr,0};
 if(!enabled){rendererBase=0;lastWorldReport=0;lastWorldLogged=0;return 0;}
 reason=bf2oe_renderer_image::crosshair(base,&image,reader);rendererBase=reason?0:reinterpret_cast<u32>(base);
 static volatile u32 priorBase=0xffffffffu,priorReason=0xffffffffu;u32 chosen=reason?reason:0,at=reinterpret_cast<u32>(base);
 if(priorBase!=at||priorReason!=chosen){priorBase=at;priorReason=chosen;BF2OEDynamicCrosshairDiagnostic(1,chosen);}
 lastWorldReport=0;lastWorldLogged=0;lastWorldReportTime=clock_ms();return reason;
}
static void DynamicCrosshairUpdate(void* hud,void* firearm){
 using namespace DynamicCrosshair;Trace& d=DynamicCrosshairDebug;++d.sequence;++d.calls;d.reason=1;d.clock=clock_ms();
 if(!BF2OEDynamicCrosshairEnabled()){++d.sequence;return;}
 void* a=local_actor();void* w=a?inspect_weapon(a):0;d.actor=(u32)a;d.weapon=(u32)w;d.hud=(u32)hud;d.reason=2;
 if(!a||!w||!hud||!LocalInfantryAccess::aliveAndControlled(a)||field<void*>(a,0x1f4)){reportWorld(1);++d.sequence;return;}
 if(!field<u8>(w,0x1cc)||firearm!=(u8*)w+0x170||field<void*>(firearm,0)!=engine<void*>(0x8ed558)){reportWorld(20);++d.sequence;return;}
 // Native MAIN/special optical reticles retain their own pipeline. Manual
 // fallback SIDE keeps real zoom for precision but selects this weapon's HIP.
 void* wh=field<void*>(w,0x5c);u32 gui=0;
 const bool configured=ProfileCrosshairOverride(w,wh,0,gui);
 const bool side=DefaultSideReticleHud();
 d.reason=3;if(method<int (__thiscall*)(void*)>(firearm,0x108)(firearm)&&!side&&!configured){reportWorld(0);++d.sequence;return;}
 void* tpl=wh?field<void*>(wh,8):0;
 if(!wh||field<void*>(wh,0)!=engine<void*>(0x90ba20)||!tpl||method<void* (__thiscall*)(void*)>(wh,0x50)(wh)!=(u8*)tpl+0x48||field<void*>(field<void*>(tpl,0),0x30)!=engine<void*>(0x615960)){reportWorld(21);++d.sequence;return;}
 // Match the actual HUD presentation: a GUI0 template may now be showing
 // generic SIDE's GUI4. Use the same policy, then the live deviation/camera
 // pipeline below; never replace zoom/precision with HIP parameters.
 if(!configured)gui=CrosshairPresentation::hipIndex(method<u32 (__thiscall*)(void*)>(tpl,0x30)(tpl),side,RuntimeConfig.defaultSideCrosshairEnabled!=0);
 d.gui=gui;d.reason=4;
 if(!CrosshairPresentation::fourTick(gui)){reportWorld(0);++d.sequence;return;}
 void* dev=field<void*>(firearm,0x30);void* devtpl=dev?field<void*>(dev,0x18):0;d.reason=5;
 if(!dev||field<void*>(dev,0)!=engine<void*>(0x8f66e8)||!devtpl||field<float>(devtpl,0x18)!=0){reportWorld(22);++d.sequence;return;}
 float deviation=method<float (__thiscall*)(void*)>(firearm,0xc4)(firearm);
 void* camera=0;float fov=0,aspect=0;d.reason=6;
 u32 worldReason=0;if(!world(camera,fov,aspect,worldReason)){reportWorld(worldReason);++d.sequence;return;}
 typedef void* (__thiscall* HudView)(void*);void* manager=field<void*>(hud,8);void* view=manager?engine<HudView>(0x7ad390)(manager):0;
 if(!view){reportWorld(4);++d.sequence;return;}
  if(field<void*>(view,0)!=(u8*)rendererBase+0x21c968){reportWorld(6);++d.sequence;return;}
 typedef float (__thiscall* Float)(void*);float width=method<Float>(view,0x54)(view),height=method<Float>(view,0x5c)(view),rx=0,ry=0;d.reason=7;
 float low=0,high=0,upBound=0,rightBound=0,unused=0;
 d.reason=8;
 if(!nativeBounds(low,high)||!axisBound(deviation,low,high,field<float>(dev,0x0c),upBound)||!axisBound(deviation,low,high,field<float>(dev,0x10),rightBound)){reportWorld(7);++d.sequence;return;}
 d.reason=7;
 if(!project(rightBound,fov,aspect,width,height,rx,unused)||!project(upBound,fov,aspect,width,height,unused,ry)){reportWorld(7);++d.sequence;return;}
 float size=field<float>(hud,0xf8);if(!finite(size)||size<=0||size>1024){reportWorld(7);++d.sequence;return;}
 // ceil(radius) keeps the inner edge outside the fractional axis bound;
 // same size and native one-pixel asymmetry as the original four tick layout.
 // CrosshairLeft/RightPos are authored 800-canvas node coordinates, not
 // projection-volume coordinates. The widened projection still centers x=400;
 // using width/2 here adds its extra half-width a second time to horizontal
 // ticks only (vertical ticks retain their authored X). Keep width in project()
 // above for the spread radius, but keep this logical center at 400.
 int ix=(int)rx,iy=(int)ry,cx=400,cy=(int)(height*.5f),s=(int)size;
 if((float)ix<rx)++ix;if((float)iy<ry)++iy;if((float)cy<height*.5f)++cy;
 *(int*)((u8*)hud+0x10c)=cy-s-iy;*(int*)((u8*)hud+0x110)=cy+iy+1;*(int*)((u8*)hud+0x114)=cx-s-ix-1;*(int*)((u8*)hud+0x118)=cx+ix;
 reportWorld(0);d.reason=0;++d.applied;d.renderer=rendererBase;d.camera=(u32)camera;d.deviationBits=bits(deviation);d.fovBits=bits(fov);d.aspectBits=bits(aspect);d.widthBits=bits(width);d.heightBits=bits(height);d.radiusXBits=bits(rx);d.radiusYBits=bits(ry);
 d.up=field<u32>(hud,0x10c);d.down=field<u32>(hud,0x110);d.left=field<u32>(hud,0x114);d.right=field<u32>(hud,0x118);++d.sequence;
}
extern "C" void __fastcall DynamicCrosshairTick(void* hud,void*,void* firearm){
 typedef void (__thiscall* Native)(void*,void*);engine<Native>(0x7a5690)(hud,firearm);DynamicCrosshairUpdate(hud,firearm);
}
