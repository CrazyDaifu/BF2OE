#pragma once
struct PoseArc { PoseQuat rotation; u8 valid; };
// Keep the same arc as a moving pair of poses crosses 180 degrees.
// History belongs to one visible transition; commit it only on publication.
static bool PoseRotationBridge(const PoseMatrix& from,const PoseMatrix& to,float t,PoseQuat& previous,u8& valid,PoseMatrix& out){
 if(!(t>=0&&t<=1))return false;
 PoseQuat q=PoseFromMatrix(PoseMul(PoseInv(from),to));
 float dot=valid?(q.x*previous.x+q.y*previous.y+q.z*previous.z+q.w*previous.w):q.w;
 if(dot<0){q.x=-q.x;q.y=-q.y;q.z=-q.z;q.w=-q.w;}
 // A full 360-degree relative turn has no unique bridge axis. Unsupported
 // singular input fails closed, rather than publishing an invalid quaternion.
 if(!(q.w>-.9999f))return false;
 if(t<=0||t>=1){out=t<=0?from:to;previous=q;valid=1;return true;}
 PoseQuat mixed;
 if(q.w>.9995f){mixed={q.x*t,q.y*t,q.z*t,1+(q.w-1)*t};mixed=PoseUnit(mixed);}
 else {float angle=PoseAcos(q.w),s=PoseSin(angle),v=PoseSin(t*angle)/s;mixed={q.x*v,q.y*v,q.z*v,PoseSin(1.5707963267948966f+t*angle)};mixed=PoseUnit(mixed);}
 PoseMatrix result=PoseMul(from,PoseFromQuat(mixed));
 for(u32 j=12;j<15;j++)result.a[j]=from.a[j]+(to.a[j]-from.a[j])*t;
 if(!PoseRigid(result))return false;
 previous=q;valid=1;out=result;return true;
}
