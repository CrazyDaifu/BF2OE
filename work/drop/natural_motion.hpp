#pragma once
static bool MotionFinite(float f){union{float f;uint32_t u;}x;x.f=f;return (x.u&0x7F800000u)!=0x7F800000u;}
static float MotionSqrt(float x){
 float y;
 __asm {
  fld x
  fsqrt
  fstp y
 }
 return y;
}
static bool MotionVectorFinite(const float* x){for(uint32_t i=0;i<3;++i)if(!MotionFinite(x[i])||x[i]>100000.0f||x[i]<-100000.0f)return false;return true;}
static bool BuildNaturalMotion(const float* v,const float* w,const float* pose,uint32_t id,uint32_t gainMilli,uint32_t upMilli,uint32_t sideMilli,float* dv,float* dw,float& gain){
 if(gainMilli<1000||gainMilli>6000||upMilli>6000||sideMilli>2000||!MotionVectorFinite(v)||!MotionVectorFinite(w)||!pose||!MotionFinite(pose[0])||!MotionFinite(pose[2])||pose[0]>10||pose[0]<-10||pose[2]>10||pose[2]<-10)return false;
 for(uint32_t i=0;i<3;++i)dv[i]=dw[i]=0;
 uint32_t h=id*747796405u+2891336453u;h^=h>>16;h*=2246822519u;h^=h>>13;
 float variation=0.875f+(float)((h>>8)&255u)*(0.25f/255.0f);gain=1.0f+((float)gainMilli*0.001f-1.0f)*variation;
 float vn2=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];float wn2=w[0]*w[0]+w[1]*w[1]+w[2]*w[2];
 if(!MotionFinite(vn2)||!MotionFinite(wn2))return false;
 if(vn2<144.0f&&(upMilli||sideMilli)){
  float x=pose[0],z=pose[2],n2=x*x+z*z;if(n2<0.0001f){x=1;z=0;}else{float n=MotionSqrt(n2);x/=n;z/=n;}
  float side=(float)sideMilli*0.001f*variation;if(h&1u)side=-side;
  dv[0]=x*side;dv[1]=(float)upMilli*0.001f*variation;dv[2]=z*side;
 }
 if(wn2>0.000001f&&wn2<100.0f){float length=MotionSqrt(wn2);if(length*gain>10.0f)gain=10.0f/length;for(uint32_t i=0;i<3;++i)dw[i]=w[i]*(gain-1.0f);}
 return MotionVectorFinite(dv)&&MotionVectorFinite(dw);
}
static bool NaturalMotionInterface(void* p,void* root){
 if(!p||*(uint32_t*)p!=0x917FD8||*(void**)((unsigned char*)p+0x10)!=root||*(uint32_t*)((unsigned char*)root+0x28))return false;
#ifndef BF2_KIT_MOCK
 uint32_t* t=*(uint32_t**)p;return t[9]==0x5F1910&&t[23]==0x6EFF90&&t[24]==0x6EFFB0&&t[27]==0x6F37D0&&t[28]==0x682D90;
#else
 return true;
#endif
}
static void ApplyNaturalMotion(Slot* s,void* root,const EquipmentDropMotionConfig& config){
 if(!s||!s->lethalArmor||s->physicsStarted!=1)return;
 s->physicsStarted=2; // Attempt once; never retry after rejection or clamping.
 if(!config.motionEnabled||!root||root!=s->particle||*(uint32_t*)root!=0x9012E0)return;
 uint32_t id=*(uint32_t*)((unsigned char*)root+0x10);void* physical=*(void**)((unsigned char*)root+0x44);
 if(!id||!NaturalMotionInterface(physical,root))return;
 typedef void* (__thiscall *Get)(void*);typedef void (__thiscall *Add)(void*,const float*);
 float* vp=(float*)((Get)(*(uint32_t**)physical)[23])(physical);float* wp=(float*)((Get)(*(uint32_t**)physical)[24])(physical);float* pose=(float*)((Get)(*(uint32_t**)root)[32])(root);
 if(!vp||!wp||!pose)return;float v[3],w[3],dv[3],dw[3],gain;
 for(uint32_t i=0;i<3;++i){v[i]=vp[i];w[i]=wp[i];}
 if(!BuildNaturalMotion(v,w,pose,id,config.spinGainMilli,config.upMilli,config.sideMilli,dv,dw,gain))return;
 bool linear=false,angular=false;for(uint32_t i=0;i<3;++i){linear=linear||dv[i]!=0;angular=angular||dw[i]!=0;}
 if(linear)((Add)(*(uint32_t**)physical)[27])(physical,dv);
 if(angular)((Add)(*(uint32_t**)physical)[28])(physical,dw);
}
