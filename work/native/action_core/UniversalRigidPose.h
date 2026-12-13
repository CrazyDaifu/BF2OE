#pragma once
struct PoseMatrix {float a[16];};struct PoseQuat {float x,y,z,w;};
static float PoseSqrt(float x){float r;__asm {
 fld x
 fsqrt
 fstp r
 }return r;}
static float PoseSin(float x){float r;__asm {
 fld x
 fsin
 fstp r
 }return r;}
static float PoseAcos(float x){if(x>1)x=1;if(x< -1)x=-1;float y=PoseSqrt(1-x*x),r;__asm {
 fld y
 fld x
 fpatan
 fstp r
 }return r;}
static PoseMatrix PoseIdentity(){PoseMatrix r;for(u32 i=0;i<16;++i)r.a[i]=(i%5==0)?1.0f:0.0f;return r;}
// Keep an independent result: callers assign back to either input. Do not
// substitute a native out-parameter multiply without an explicit alias guard.
static PoseMatrix PoseMul(const PoseMatrix& a,const PoseMatrix& b){PoseMatrix r;for(u32 i=0;i<4;++i)for(u32 j=0;j<4;++j){float v=0;for(u32 k=0;k<4;++k)v+=a.a[i*4+k]*b.a[k*4+j];r.a[i*4+j]=v;}return r;}
static bool PoseRigid(const PoseMatrix& m){
 for(u32 i=0;i<16;++i)if(!(m.a[i]>=-10000&&m.a[i]<=10000))return false;
 for(u32 i=0;i<3;++i)for(u32 j=i;j<3;++j){float d=0;for(u32 k=0;k<3;++k)d+=m.a[i*4+k]*m.a[j*4+k];float e=d-(i==j?1.0f:0.0f);if(e<-.01f||e>.01f)return false;}
 float det=m.a[0]*(m.a[5]*m.a[10]-m.a[6]*m.a[9])-m.a[1]*(m.a[4]*m.a[10]-m.a[6]*m.a[8])+m.a[2]*(m.a[4]*m.a[9]-m.a[5]*m.a[8]);
 return det>.99f&&det<1.01f&&m.a[3]==0&&m.a[7]==0&&m.a[11]==0&&m.a[15]==1;
}
static PoseMatrix PoseInv(const PoseMatrix& m){PoseMatrix r=PoseIdentity();for(u32 i=0;i<3;++i)for(u32 j=0;j<3;++j)r.a[i*4+j]=m.a[j*4+i];for(u32 j=0;j<3;++j)r.a[12+j]=-(m.a[12]*r.a[j]+m.a[13]*r.a[4+j]+m.a[14]*r.a[8+j]);return r;}
static PoseQuat PoseUnit(PoseQuat q){float n=PoseSqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);q.x/=n;q.y/=n;q.z/=n;q.w/=n;return q;}
static PoseQuat PoseFromMatrix(const PoseMatrix& m){PoseQuat q;float tr=m.a[0]+m.a[5]+m.a[10];
 if(tr>0){float s=2*PoseSqrt(tr+1);q.w=.25f*s;q.x=(m.a[6]-m.a[9])/s;q.y=(m.a[8]-m.a[2])/s;q.z=(m.a[1]-m.a[4])/s;}
 else if(m.a[0]>m.a[5]&&m.a[0]>m.a[10]){float s=2*PoseSqrt(1+m.a[0]-m.a[5]-m.a[10]);q.w=(m.a[6]-m.a[9])/s;q.x=.25f*s;q.y=(m.a[4]+m.a[1])/s;q.z=(m.a[8]+m.a[2])/s;}
 else if(m.a[5]>m.a[10]){float s=2*PoseSqrt(1+m.a[5]-m.a[0]-m.a[10]);q.w=(m.a[8]-m.a[2])/s;q.x=(m.a[4]+m.a[1])/s;q.y=.25f*s;q.z=(m.a[9]+m.a[6])/s;}
 else {float s=2*PoseSqrt(1+m.a[10]-m.a[0]-m.a[5]);q.w=(m.a[1]-m.a[4])/s;q.x=(m.a[8]+m.a[2])/s;q.y=(m.a[9]+m.a[6])/s;q.z=.25f*s;}
 return PoseUnit(q);
}
static PoseQuat PoseSlerp(PoseQuat a,PoseQuat b,float t){float d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;if(d<0){b.x=-b.x;b.y=-b.y;b.z=-b.z;b.w=-b.w;d=-d;}float p=1-t,q=t;if(d<.9995f){float ang=PoseAcos(d),s=PoseSin(ang);p=PoseSin((1-t)*ang)/s;q=PoseSin(t*ang)/s;}PoseQuat r={p*a.x+q*b.x,p*a.y+q*b.y,p*a.z+q*b.z,p*a.w+q*b.w};return PoseUnit(r);}
static PoseMatrix PoseFromQuat(PoseQuat q){PoseMatrix r=PoseIdentity();float x=q.x,y=q.y,z=q.z,w=q.w;r.a[0]=1-2*(y*y+z*z);r.a[1]=2*(x*y+z*w);r.a[2]=2*(x*z-y*w);r.a[4]=2*(x*y-z*w);r.a[5]=1-2*(x*x+z*z);r.a[6]=2*(y*z+x*w);r.a[8]=2*(x*z+y*w);r.a[9]=2*(y*z-x*w);r.a[10]=1-2*(x*x+y*y);return r;}
static float PoseClamp(float x,float lim){float u=x/lim;return lim*u/PoseSqrt(1+u*u);}
static bool PoseCorrect(u32* output,const float* source,u32 count,const PoseMatrix& reference,float alpha){
 if(count!=70||!(alpha>=0&&alpha<=1))return false;
 if(alpha==0)return true;
 PoseMatrix camera,gun;for(u32 i=0;i<16;++i){camera.a[i]=source[i];gun.a[i]=source[54*16+i];}
 if(!PoseRigid(camera)||!PoseRigid(gun)||!PoseRigid(reference)||alpha<0||alpha>1)return false;
 PoseMatrix relative=PoseMul(gun,PoseInv(camera));PoseQuat qr=PoseFromMatrix(reference),qc=PoseFromMatrix(relative);float dot=qr.x*qc.x+qr.y*qc.y+qr.z*qc.z+qr.w*qc.w;if(dot<0)dot=-dot;float angle=2*PoseAcos(dot),f=.08f;if(angle>.00001f&&f*angle>.0042878f)f=.0042878f/angle;
 PoseMatrix desired=PoseFromQuat(PoseSlerp(qr,qc,f));
 desired.a[12]=reference.a[12]+.614125f*PoseClamp((relative.a[12]-reference.a[12])*.1f,.004f);
 desired.a[13]=reference.a[13]+.614125f*PoseClamp((relative.a[13]-reference.a[13])*.1f,.003f);
 desired.a[14]=reference.a[14]+PoseClamp((relative.a[14]-reference.a[14])*.35f,.015f);
 desired=PoseMul(desired,camera);PoseMatrix delta=PoseMul(PoseInv(gun),desired);PoseQuat identity={0,0,0,1};delta=PoseFromQuat(PoseSlerp(identity,PoseFromMatrix(delta),alpha));
 for(u32 j=0;j<3;++j){float target=gun.a[12+j]+alpha*(desired.a[12+j]-gun.a[12+j]);delta.a[12+j]=target-(gun.a[12]*delta.a[j]+gun.a[13]*delta.a[4+j]+gun.a[14]*delta.a[8+j]);}
 for(u32 i=1;i<count;++i){PoseMatrix input;for(u32 j=0;j<16;++j)input.a[j]=source[i*16+j];PoseMatrix result=PoseMul(input,delta);for(u32 j=0;j<16;++j)((float*)output)[i*16+j]=result.a[j];}
 return true;
}
