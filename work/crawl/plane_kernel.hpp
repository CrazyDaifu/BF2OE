#pragma once
struct LV{float x,y,z;};struct LM{float v[16];};
static float LA(float x){return x<0?-x:x;}
static bool LF(float x){return x==x&&LA(x)<100000.0f;}
static float LS(float x){float y;__asm{
 fld x
 fsqrt
 fstp y
 }return y;}
static LV V(float x,float y,float z){LV v={x,y,z};return v;}
static LV Add(LV a,LV b){return V(a.x+b.x,a.y+b.y,a.z+b.z);}
static LV Sub(LV a,LV b){return V(a.x-b.x,a.y-b.y,a.z-b.z);}
static LV Scale(LV a,float s){return V(a.x*s,a.y*s,a.z*s);}
static float VD(LV a,LV b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static LV Cross(LV a,LV b){return V(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);}
static float Length(LV a){return LS(VD(a,a));}
static bool UnitV(LV a,LV& b){float d=VD(a,a);if(!(d>.00000001f)||!LF(d))return false;b=Scale(a,1/LS(d));return true;}
static float Clamp(float x,float a,float b){return x<a?a:(x>b?b:x);}
static LV MP(const LM& m){return V(m.v[12],m.v[13],m.v[14]);}
static void SP(LM& m,LV p){m.v[12]=p.x;m.v[13]=p.y;m.v[14]=p.z;}
static void MI(LM& m){for(unsigned i=0;i<16;++i)m.v[i]=i%5==0?1.0f:0.0f;}
static bool MV(const LM& m){for(unsigned i=0;i<16;++i)if(!LF(m.v[i]))return false;if(LA(m.v[3])+LA(m.v[7])+LA(m.v[11])+LA(m.v[15]-1)>.002f)return false;
 for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){float d=0;for(unsigned k=0;k<3;++k)d+=m.v[i*4+k]*m.v[j*4+k];if(LA(d-(i==j?1.0f:0.0f))>.03f)return false;}return true;}
static LM MM(const LM& a,const LM& b){LM c;for(unsigned r=0;r<4;++r)for(unsigned k=0;k<4;++k){float x=0;for(unsigned j=0;j<4;++j)x+=a.v[r*4+j]*b.v[j*4+k];c.v[r*4+k]=x;}return c;}
static LV Point(LV p,const LM& m){return V(p.x*m.v[0]+p.y*m.v[4]+p.z*m.v[8]+m.v[12],p.x*m.v[1]+p.y*m.v[5]+p.z*m.v[9]+m.v[13],p.x*m.v[2]+p.y*m.v[6]+p.z*m.v[10]+m.v[14]);}
static LV Vector(LV p,const LM& m){LM r=m;r.v[12]=r.v[13]=r.v[14]=0;return Point(p,r);}
static LM Inverse(const LM& m){LM r;MI(r);for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)r.v[i*4+j]=m.v[j*4+i];SP(r,Scale(Vector(MP(m),r),-1));return r;}
static LM MovePivot(const LM& r,LV from,LV to){LM d=r;SP(d,Sub(to,Vector(from,r)));return d;}

struct LQ{float x,y,z,w;};
static LQ QuatOf(const LM& m){
 LQ q;float t=m.v[0]+m.v[5]+m.v[10],k;
 if(t>0){k=2*LS(1+t);q.w=k*.25f;q.x=(m.v[6]-m.v[9])/k;q.y=(m.v[8]-m.v[2])/k;q.z=(m.v[1]-m.v[4])/k;}
 else if(m.v[0]>m.v[5]&&m.v[0]>m.v[10]){k=2*LS(1+m.v[0]-m.v[5]-m.v[10]);q.x=k*.25f;q.y=(m.v[1]+m.v[4])/k;q.z=(m.v[2]+m.v[8])/k;q.w=(m.v[6]-m.v[9])/k;}
 else if(m.v[5]>m.v[10]){k=2*LS(1+m.v[5]-m.v[0]-m.v[10]);q.y=k*.25f;q.x=(m.v[1]+m.v[4])/k;q.z=(m.v[6]+m.v[9])/k;q.w=(m.v[8]-m.v[2])/k;}
 else{k=2*LS(1+m.v[10]-m.v[0]-m.v[5]);q.z=k*.25f;q.x=(m.v[2]+m.v[8])/k;q.y=(m.v[6]+m.v[9])/k;q.w=(m.v[1]-m.v[4])/k;}return q;
}
static LM BlendRigid(const LM& a,const LM& b,float gain){
 if(gain<=0)return a;if(gain>=1)return b;LQ x=QuatOf(a),y=QuatOf(b);float sign=x.x*y.x+x.y*y.y+x.z*y.z+x.w*y.w<0?-1.0f:1.0f;
 LQ q={(1-gain)*x.x+gain*sign*y.x,(1-gain)*x.y+gain*sign*y.y,(1-gain)*x.z+gain*sign*y.z,(1-gain)*x.w+gain*sign*y.w};
 float inv=1/LS(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);q.x*=inv;q.y*=inv;q.z*=inv;q.w*=inv;
 LM m;MI(m);m.v[0]=1-2*(q.y*q.y+q.z*q.z);m.v[1]=2*(q.x*q.y+q.z*q.w);m.v[2]=2*(q.x*q.z-q.y*q.w);
 m.v[4]=2*(q.x*q.y-q.z*q.w);m.v[5]=1-2*(q.x*q.x+q.z*q.z);m.v[6]=2*(q.y*q.z+q.x*q.w);
 m.v[8]=2*(q.x*q.z+q.y*q.w);m.v[9]=2*(q.y*q.z-q.x*q.w);m.v[10]=1-2*(q.x*q.x+q.y*q.y);
 SP(m,Add(Scale(MP(a),1-gain),Scale(MP(b),gain)));return m;
}
static float Ease(float x){x=Clamp(x,0,1);return x*x*(3-2*x);}
static LV SmoothPlaneNormal(LV previous,LV target,float dt){
 dt=Clamp(dt,0,.05f);LV a,b;if(!UnitV(previous,a))a=V(0,1,0);if(!UnitV(target,b)||b.y<.5f)b=a;
 float distance=Length(Sub(b,a));float blend=dt/(.035f+dt);if(distance>.00001f)blend=Clamp(blend,0,3.2f*dt/distance);
 LV output;if(!UnitV(Add(Scale(a,1-blend),Scale(b,blend)),output))return a;return output;
}
static LV AdvancePlaneNormal(LV previous,LV target,LV& filteredTarget,float dt){
 dt=Clamp(dt,0,.05f);LV result=previous;
 // Fixed maximum integration step makes low-frame-rate polygon changes gradual too.
 for(unsigned step=0;step<7&&dt>.000001f;++step){float h=dt>.008f?.008f:dt;dt-=h;
  LV a,b;if(!UnitV(filteredTarget,a))a=result;if(!UnitV(target,b)||b.y<.5f)b=a;
  float blend=h/(.040f+h);if(!UnitV(Add(Scale(a,1-blend),Scale(b,blend)),filteredTarget))filteredTarget=a;
  result=SmoothPlaneNormal(result,filteredTarget,h);
 }
 return result;
}
static bool PlaneCorrection(const LM& camera,LV normal,LM& correction,float gain=1,bool calibrated=true){
 if(!MV(camera))return false;if(gain<=0){MI(correction);return true;}LV up;if(!UnitV(normal,up))return false;LV raw=V(camera.v[0],camera.v[1],camera.v[2]);LV right;if(!UnitV(Sub(raw,Scale(up,VD(raw,up))),right))return false;
 LV forward=Cross(right,up);LM flat;MI(flat);
 flat.v[0]=right.x;flat.v[1]=right.y;flat.v[2]=right.z;flat.v[4]=up.x;flat.v[5]=up.y;flat.v[6]=up.z;flat.v[8]=forward.x;flat.v[9]=forward.y;flat.v[10]=forward.z;
 // Calibrate the authored crawl pose, whose forward axis still rises after camera leveling.
 // Fixed 5-degree nose-down offset; terrain normal and choreography stay independent.
 LV tiltedUp=Add(Scale(up,calibrated?.99619470f:1.0f),Scale(forward,calibrated?.08715574f:0.0f));
 LV tiltedForward=Sub(Scale(forward,calibrated?.99619470f:1.0f),Scale(up,calibrated?.08715574f:0.0f));
 flat.v[4]=tiltedUp.x;flat.v[5]=tiltedUp.y;flat.v[6]=tiltedUp.z;
 flat.v[8]=tiltedForward.x;flat.v[9]=tiltedForward.y;flat.v[10]=tiltedForward.z;
 LM rotation=camera;SP(rotation,V(0,0,0));LM identity;MI(identity);LM blended=BlendRigid(identity,MM(Inverse(rotation),flat),gain);correction=MovePivot(blended,MP(camera),MP(camera));SP(correction,Sub(MP(correction),Scale(up,.025f*gain)));return MV(correction);
}
static bool PlanePartValid(unsigned bone,unsigned partMask){return bone<55||(partMask&(1u<<(bone-55)))!=0;}
static bool PlaneTransform(const LM* source,LV normal,LM* output,float gain=1,bool calibrated=true,unsigned partMask=0x7fff){
 LM correction;if(!PlaneCorrection(source[0],normal,correction,gain,calibrated))return false;
 for(unsigned i=1;i<=69;++i)if(PlanePartValid(i,partMask)&&!MV(source[i]))return false;
 for(unsigned i=0;i<70;++i)output[i]=source[i];for(unsigned i=1;i<=69;++i)if(PlanePartValid(i,partMask))output[i]=MM(source[i],correction);
 if(calibrated&&gain>0){LV up,right;if(!UnitV(normal,up))return false;LV raw=V(source[0].v[0],source[0].v[1],source[0].v[2]);if(!UnitV(Sub(raw,Scale(up,VD(raw,up))),right))return false;
  LV backward=Scale(Cross(right,up),-.10f*gain);for(unsigned bone=2;bone<=27;++bone)SP(output[bone],Add(MP(output[bone]),backward));
 }
 return true;
}
