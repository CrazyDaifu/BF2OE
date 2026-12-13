#pragma once
// Display-entrance only. M40's right wrist crosses 180 degrees relative to
// ADS during a legal 600 ms bridge. Independently choosing the shortest arc
// each frame flips branches. Lift that relative quaternion continuously;
// native action samples and the full-weight body are not changed.
struct BoltFallbackLift {PoseQuat previous[69];u8 valid[69];};
static bool BoltFallbackBridge(const PoseMatrix& from,const PoseMatrix& to,float t,u32 bone,BoltFallbackLift& lift,PoseMatrix& out){
 if(bone>=69||!(t>=0&&t<=1))return false;
 PoseQuat q=PoseFromMatrix(PoseMul(PoseInv(from),to));
 float dot=lift.valid[bone]?(q.x*lift.previous[bone].x+q.y*lift.previous[bone].y+q.z*lift.previous[bone].z+q.w*lift.previous[bone].w):q.w;
 if(dot<0){q.x=-q.x;q.y=-q.y;q.z=-q.z;q.w=-q.w;}
 // A full 360-degree relative turn has no unique bridge axis. Unsupported
 // singular input fails closed, rather than publishing an invalid quaternion.
 if(!(q.w>-.9999f))return false;
 lift.previous[bone]=q;lift.valid[bone]=1;
 if(t<=0){out=from;return true;}if(t>=1){out=to;return true;}
 PoseQuat mixed;
 if(q.w>.9995f){mixed={q.x*t,q.y*t,q.z*t,1+(q.w-1)*t};mixed=PoseUnit(mixed);}
 else {float angle=PoseAcos(q.w),s=PoseSin(angle),v=PoseSin(t*angle)/s;mixed={q.x*v,q.y*v,q.z*v,PoseSin(1.5707963267948966f+t*angle)};mixed=PoseUnit(mixed);}
 PoseMatrix result=PoseMul(from,PoseFromQuat(mixed));
 for(u32 j=12;j<15;j++)result.a[j]=from.a[j]+(to.a[j]-from.a[j])*t;
 if(!PoseRigid(result))return false;out=result;return true;
}
