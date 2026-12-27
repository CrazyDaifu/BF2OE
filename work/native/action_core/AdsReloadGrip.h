#pragma once

namespace AdsReloadGrip {
constexpr u32 First=FirstPersonRig::Right,Count=FirstPersonRig::ArmSlots,MaxFrames=512,Ahead=40,Budget=8,Entries=8;
struct Sample {u32 mask;PoseMatrix arm[Count],gun;};
struct Entry {
 void *animation,*storage,*definition;
 u32 frames,prepared,stamp,revision,mask;
 bool invalid;
 u8 rank[MaxFrames];
 PoseMatrix anchor[Count],wrist,middle,end;
};
struct Session {
 void *actor,*weapon,*context,*instance;
 u32 started,revision;
 float lastFrame;
 bool stopped;
};
static Entry entries[Entries]={};
static Session session={};
static void* preparedWeapon=nullptr;
static u32 epoch,stamp,revision,serial,budget;

struct Vec {
 float x,y,z;
 Vec operator+(Vec v)const{return {x+v.x,y+v.y,z+v.z};}
 Vec operator-(Vec v)const{return {x-v.x,y-v.y,z-v.z};}
 Vec operator*(float k)const{return {x*k,y*k,z*k};}
};
struct Joints {Vec position[2];};
struct DisplaySample {Joints native,desired,shown;float mix;};
struct DisplayHistory {
 DisplaySample prior,older;
 PresentationTime::State time;
 float step,tail,gain;
 u32 samples;
};
static DisplayHistory history={};
static void resetHistory(){history.samples=0;history.tail=0;}
static float absValue(float x){return x<0?-x:x;}
static float maxValue(float a,float b){return a>b?a:b;}
static float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static Vec translation(const PoseMatrix& m){return {m.a[12],m.a[13],m.a[14]};}

static Joints joints(const PoseMatrix* local,PoseMatrix root,PoseMatrix& wrist){
 Joints result={};
 for(u32 i=0;i<Count;++i){
  root=PoseMul(local[i],root);
  if(i==1||i==2)result.position[i-1]=translation(root);
 }
 wrist=root;
 return result;
}
static float motionError(Joints value,Joints prior,Joints older,float ratio){
 float error=0;
 for(u32 i=0;i<2;++i){
  const Vec correction=value.position[i]-prior.position[i]-(prior.position[i]-older.position[i])*ratio;
  error=maxValue(error,dot(correction,correction));
 }
 return error;
}

// Rotate the shoulder and elbow about the current anchored wrist across a
// sudden ADS reversal. This leaves the wrist transform and the gun untouched.
static bool correctReversal(PoseMatrix* output,const PoseMatrix& root,const PoseMatrix& wrist,
                           DisplaySample& current,float ratio,float gain){
 Vec radii[2],rhs={};
 float normal[3][3]={};
 for(u32 i=0;i<2;++i){
  const Vec prev=history.prior.shown.position[i],old=history.older.shown.position[i];
  const Vec previousCorrection=prev-history.prior.desired.position[i];
  const Vec olderCorrection=old-history.older.desired.position[i];
  const Vec prediction=prev+(prev-old-(previousCorrection-olderCorrection)*.15f)*ratio;
  const Vec r=radii[i]=current.desired.position[i]-translation(wrist);
  rhs=rhs+cross(prediction-current.desired.position[i],r);
  const float v[]={r.x,r.y,r.z};
  for(u32 j=0;j<3;++j)for(u32 k=0;k<3;++k)
   normal[j][k]+=(j==k?dot(r,r)+.0005f:0)-v[j]*v[k];
 }
 const Vec u={normal[0][0],normal[0][1],normal[0][2]},v={normal[1][0],normal[1][1],normal[1][2]};
 const Vec w={normal[2][0],normal[2][1],normal[2][2]},c=cross(v,w);
 const float det=dot(u,c);
 if(!(det>1.e-10f))return false;
 Vec axis=Vec{dot(c,rhs),dot(cross(w,u),rhs),dot(cross(u,v),rhs)}*(gain/det);
 float bound=dot(axis,axis)/.0049f;
 for(const Vec& r:radii){const Vec movement=cross(r,axis);bound=maxValue(bound,dot(movement,movement)/.000576f);}
 if(bound>1)axis=axis*(1/PoseSqrt(bound));
 if(!(dot(axis,axis)>1.e-12f&&dot(axis,axis)<=.005f))return false;
 PoseMatrix rotate=PoseFromQuat(PoseUnit({axis.x*.5f,axis.y*.5f,axis.z*.5f,1}));
 const PoseMatrix pivot=PoseMul(wrist,rotate);
 for(u32 j=12;j<15;++j)rotate.a[j]=wrist.a[j]-pivot.a[j];
 const PoseMatrix collar=output[0],hand=output[Count-1];
 const PoseMatrix parent=PoseMul(PoseInv(hand),wrist);
 output[0]=PoseMul(PoseMul(PoseMul(collar,root),rotate),PoseInv(root));
 output[Count-1]=PoseMul(wrist,PoseInv(PoseMul(parent,rotate)));
 PoseMatrix after;
 const Joints shown=joints(output,root,after);
 const Vec error=translation(after)-translation(wrist);
 if(!PoseRigid(output[0])||!PoseRigid(output[Count-1])||dot(error,error)>1.e-9f){
  output[0]=collar;output[Count-1]=hand;return false;
 }
 current.shown=shown;
 return true;
}
static void smoothReversal(PoseMatrix* output,const Sample& raw,const PoseMatrix& root,
                           float mix,float lockWeight,u32 now){
 if(history.samples&&history.time.serial==display_scope.serial)return;
 if(!history.samples)PresentationTime::Begin(history.time,now,display_scope.serial,true);
 const float dt=PresentationTime::Step(history.time,now,display_scope.serial,true)*.001f;
 if(history.samples&&(!(dt>0&&dt<=.05f)||(history.samples>=2&&
    (dt>history.step*2||history.step>dt*2))))resetHistory();
 DisplaySample step={};
 PoseMatrix wrist;
 step.mix=mix;
 step.native=joints(raw.arm,root,wrist);
 step.shown=step.desired=joints(output,root,wrist);
 if(mix>=1)history.tail=0;
 if(history.samples>=2&&mix<1){
  const float ratio=dt/history.step;
  const float speed=(mix-history.prior.mix)/dt,prevSpeed=(history.prior.mix-history.older.mix)/history.step;
  if(absValue(speed-prevSpeed)>3.5f&&absValue(speed)<absValue(prevSpeed)&&
     motionError(step.desired,history.prior.desired,history.older.desired,ratio)>
     motionError(step.native,history.prior.native,history.older.native,ratio)){
   const float native=motionError(history.prior.native,history.older.native,history.older.native,0);
   const float desired=motionError(history.prior.desired,history.older.desired,history.older.desired,0);
   const float travel=native>1.e-10f?PoseSqrt(desired/native):1;
   history.tail=.06f;history.gain=.62f*RootSmooth(mix/.42f)*RootSmooth((travel-.5f)/.35f);
  }
  if(history.tail>0){
   const float fade=lockWeight<1-mix?lockWeight:1-mix;
   float amount=history.gain*RootSmooth(history.tail/.04f)*RootSmooth(6*fade);
   if(history.tail==.06f&&speed*prevSpeed>0)amount*=.5f;
   history.tail-=dt;
   if(amount>0)correctReversal(output,root,wrist,step,ratio,amount);
  }
 }
 history.older=history.prior;history.prior=step;history.step=dt;
 if(history.samples<2)++history.samples;
}

static float distance2(const PoseMatrix& a,const PoseMatrix& b){
 float value=0;
 for(u32 i=12;i<15;i++){const float d=a.a[i]-b.a[i];value+=d*d;}
 return value;
}
static u32 classify(const PoseMatrix& a,const PoseMatrix& b,float* confidence=nullptr){
 float dot=0;for(u32 row=0;row<3;++row)for(u32 col=0;col<3;++col)dot+=a.a[row*4+col]*b.a[row*4+col];
 const float angle=(dot-1)*.5f;
 const float d=distance2(a,b);
 // The authored rank still decides when to release. Fade only the final
 // part of the live uncertainty band (23–30 mm or 18–22 degrees).
 if(confidence){
  const float position=(.03f*.03f-d)/(.03f*.03f-.023f*.023f);
  const float rotation=(angle-.92718385f)/(.95105652f-.92718385f);
  *confidence=RootSmooth(position<rotation?position:rotation);
 }
 if(d>.03f*.03f||angle<.92718385f)return 2;
 return d>.016f*.016f||angle<.9702957f?1u:0u;
}
static bool wrist(const Sample& sample,const PoseMatrix* anchor,PoseMatrix& out){
 if(!PoseRigid(sample.gun))return false;
 const bool direct=sample.mask==FirstPersonRig::DirectArm;
 out=PoseIdentity();
 for(u32 i=0;i<Count;++i){
  if(!(sample.mask&(1u<<i)))continue;
  const PoseMatrix& bone=sample.arm[i];
  const float length=bone.a[12]*bone.a[12]+bone.a[13]*bone.a[13]+bone.a[14]*bone.a[14];
  // A direct wrist spans the entire forearm. Reject short helper-sized
  // wrist tracks paired with this rig instead of inventing a grip.
  const float limit=direct&&(i==2||i==Count-1)?.35f*.35f:.09f;
  if(direct&&i==Count-1&&length<.18f*.18f)return false;
  if(!PoseRigid(bone)||(!i&&length>.81f)||
     (i&&(!(length>.0004f&&length<limit)||(anchor&&distance2(bone,anchor[i])>.0004f))))return false;
  out=PoseMul(bone,out);
 }
 out=PoseMul(out,PoseInv(sample.gun));
 return PoseRigid(out)&&out.a[12]*out.a[12]+out.a[13]*out.a[13]+out.a[14]*out.a[14]<2.25f;
}
static bool readFrame(void* animation,u32 frame,u32 mask,Sample& out){
 out.mask=mask;
 if(!RootReadAssetFrame(animation,FirstPersonRig::Equipment,frame,&out.gun))return false;
 for(u32 i=0;i<Count;++i){
  if(!(mask&(1u<<i)))out.arm[i]=PoseIdentity();
  else if(!RootReadAssetFrame(animation,First+i,frame,&out.arm[i]))return false;
 }
 return true;
}
static bool same(const PoseMatrix& a,const PoseMatrix& b){
 for(u32 i=0;i<16;++i)if(a.a[i]!=b.a[i])return false;
 return true;
}
static bool recheck(Entry& e){
 Sample s;PoseMatrix w;
 --budget;
 if(!readFrame(e.animation,0,e.mask,s)||!wrist(s,nullptr,w)||!same(w,e.wrist))return false;
 for(u32 i=0;i<Count;++i){
  const auto hold=i?s.arm[i]:PoseMul(s.arm[0],PoseInv(s.gun));
  if(!same(hold,e.anchor[i]))return false;
 }
 const u32 points[]={e.frames/2,e.frames-1};
 const PoseMatrix* expected[]={&e.middle,&e.end};
 for(u32 i=0;i<2;++i)if(points[i]<e.prepared){
  --budget;
  if(!readFrame(e.animation,points[i],e.mask,s)||!wrist(s,e.anchor,w)||!same(w,*expected[i]))return false;
 }
 return true;
}
static Entry* prepare(void* actor,void* skeleton){
 if(!RuntimeConfig.adsReloadEnabled||!actor||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    field<void*>(actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton))return nullptr;
 const u32 generation=ActionCoreFrame.facts.actorEpoch;
 if(epoch!=generation){for(auto& e:entries)e.revision=0;epoch=generation;preparedWeapon=nullptr;session={};}
 if(serial!=display_scope.serial){serial=display_scope.serial;budget=Budget;}
 void* weapon=inspect_weapon(actor);
 if(!AdsReloadEnabledFor(weapon)||(!RootOwnerBound(actor,weapon)&&
    !(root_reload.actor==actor&&root_reload.weapon==weapon&&ActionOwnerLive(root_reload_owner,actor,weapon))))return nullptr;
 void* z=DefaultSideZoomComponent(weapon);
 void* ac=field<void*>(weapon,0x1a4);
 if(!z||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return nullptr;
 const u32 level=field<u32>(z,0xc);
 if(level>1||(!level&&(actor!=root_reload.actor||weapon!=root_reload.weapon)))return nullptr;
 void* ctx=field<void*>(ac,4);
 // Use only the ordinary singleton currently mounted in the animation graph.
 void* container=RootReloadContainer(RootResolveReload(ctx));
 if(!container)return nullptr;
 const u32 begin=field<u32>(container,8);
 if(field<u32>(container,12)-begin!=4)return nullptr;
 void* bundle=*(void**)begin;
 void* animation=RootSingleAnimation(bundle);
 if(!animation||!field<u8>(animation,0))return nullptr;
 void* storage=field<void*>(animation,0x40);
 const u32 frames=field<unsigned short>(animation,0x3c);
 void* definition=field<void*>(skeleton,8);
 if(!storage||frames<2||frames>MaxFrames)return nullptr;
 const u32 mask=FirstPersonRig::armMask(definition,First);if(!mask)return nullptr;
 Entry* selected=nullptr;
 Entry* oldest=&entries[0];
 for(auto& e:entries){
  if(e.revision&&e.animation==animation&&e.storage==storage&&e.definition==definition&&e.mask==mask&&e.frames==frames){selected=&e;break;}
  if(!e.revision||(oldest->revision&&stamp-e.stamp>stamp-oldest->stamp))oldest=&e;
 }
 if(!level)return preparedWeapon==weapon?selected:nullptr;
 if(selected&&preparedWeapon!=weapon&&selected->prepared&&!selected->invalid){
  if(budget<3)return nullptr;
  if(!recheck(*selected)){selected->revision=0;oldest=selected;selected=nullptr;}
 }
 if(!selected){
  selected=oldest;
  selected->animation=animation;selected->storage=storage;selected->definition=definition;
  selected->mask=mask;selected->frames=frames;selected->prepared=0;selected->invalid=false;selected->revision=++revision;
 }
 preparedWeapon=weapon;
 Entry& e=*selected;e.stamp=++stamp;
 Sample s;PoseMatrix w;
 while(!e.invalid&&budget&&e.prepared<e.frames){
  --budget;const u32 frame=e.prepared;
  if(!readFrame(animation,frame,e.mask,s)||!wrist(s,frame?e.anchor:nullptr,w)){e.invalid=true;break;}
  if(!frame){
   for(u32 i=0;i<Count;++i)e.anchor[i]=s.arm[i];
   e.anchor[0]=PoseMul(s.arm[0],PoseInv(s.gun));e.wrist=w;
  }
  if(frame==e.frames/2)e.middle=w;
  if(frame==e.frames-1)e.end=w;
  e.rank[frame]=(u8)classify(w,e.wrist);++e.prepared;
 }
 return &e;
}
static bool freeAt(const Entry& e,u32 frame){
 const u32 first=frame?frame-1:0;
 const u32 last=frame+1<e.prepared?frame+1:frame;
 for(u32 i=first;i<=last;++i){
  if(e.rank[i]==2)return true;
  if(!e.rank[i])continue;
  for(u32 n=1;n<=3&&i>=n&&e.rank[i-n];++n)if(e.rank[i-n]==2)return true;
  for(u32 n=1;n<=3&&i+n<e.prepared&&e.rank[i+n];++n)if(e.rank[i+n]==2)return true;
 }
 return false;
}
static float weight(const Entry& e,u32 frame){
 if(frame>=e.prepared||freeAt(e,frame))return 0;
 u32 first=frame,last=frame;
 while(first&&frame-first<34&&!freeAt(e,first-1))--first;
 while(last+1<e.prepared&&last-frame<34&&!freeAt(e,last+1))++last;
 const u32 left=first?10:4,right=last+1==e.frames?4:10;
 if(last-first+1<left+right+8)return 0;
 const float a=float(frame-first)/left,b=float(last-frame)/right;
 return RootSmooth(a<b?a:b);
}
static bool solve(const Sample& raw,const Entry& e,float gain,PoseMatrix* out){
 PoseMatrix src=PoseIdentity(),dst=PoseIdentity(),prev=PoseIdentity(),shown=PoseIdentity(),target;
 for(u32 i=0;i<Count;++i){
  if(!(e.mask&(1u<<i))){out[i]=PoseIdentity();continue;}
  src=PoseMul(raw.arm[i],src);
  dst=PoseMul(i?e.anchor[i]:PoseMul(e.anchor[0],raw.gun),dst);
  target=RootArmInterpolate(src,dst,gain);
  out[i]=PoseMul(target,PoseInv(prev));
  if(i)for(u32 j=12;j<15;++j)out[i].a[j]=raw.arm[i].a[j];
  shown=PoseMul(out[i],shown);prev=target;
 }
 for(u32 j=12;j<15;++j)out[0].a[j]+=target.a[j]-shown.a[j];
 Sample checked=raw;
 for(u32 i=0;i<Count;++i)checked.arm[i]=out[i];
 PoseMatrix w;
 return wrist(checked,e.anchor,w)&&classify(w,e.wrist)!=2&&distance2(out[0],raw.arm[0])<=.36f;
}
static bool apply(Entry* e,void* actor,void* weapon,void* ctx,u8* pose,float gain,
                  const PoseMatrix& camera,const PoseMatrix& root,u32 now,PoseMatrix* out){
 if(!e||e->invalid||root_reload.segmented||root_reload.exiting||!root_reload.instance||!root_reload.bundle||
    e->animation!=RootSingleAnimation(root_reload.bundle)||!(gain>0&&gain<=1)||
    !(root_reload.seconds>0&&root_reload.lastElapsed>=0&&root_reload.lastElapsed<=root_reload.seconds+.1f))return false;
 if(session.actor!=actor||session.weapon!=weapon||session.context!=ctx||
    session.instance!=root_reload.instance||session.started!=root_reload.start){
  const u32 needed=e->frames<Ahead?e->frames:Ahead;
  session={actor,weapon,ctx,root_reload.instance,root_reload.start,e->revision,0,e->prepared<needed};
  resetHistory();
 }
 if(session.stopped)return false;
 const float frame=MovementMath::clamp01(root_reload.lastElapsed/root_reload.seconds)*float(e->frames-1);
 // The bounded frame index fits a signed int. This avoids the unsigned
 // floating conversion helper in the freestanding x86 payload.
 const u32 i=(int)frame,next=i+1<e->frames?i+1:i;
 const u32 needed=i+Ahead<e->frames?i+Ahead:e->frames;
 if(session.revision!=e->revision||frame+.05f<session.lastFrame||e->prepared<needed){session.stopped=true;return false;}
 session.lastFrame=frame;
 const float t=frame-i;
 const float lockWeight=weight(*e,i)*(1-t)+weight(*e,next)*t;
 const float alpha=lockWeight*gain;
 if(!(alpha>0))return false;
 Sample raw;raw.mask=e->mask;
 for(u32 j=0;j<16;++j){
  raw.gun.a[j]=field<float>(pose,FirstPersonRig::Equipment*72+j*4);
  for(u32 b=0;b<Count;++b)raw.arm[b].a[j]=field<float>(pose,(First+b)*72+j*4);
 }
 // Keep virtual helpers neutral for the existing reversal filter. Neither
 // publication nor restoration touches their actual local transforms.
 if(raw.mask!=FirstPersonRig::FullArm)for(u32 slot=0;slot<Count;++slot)
  if(!(raw.mask&(1u<<slot)))raw.arm[slot]=PoseIdentity();
 PoseMatrix w;
 float confidence=0;
 if(!wrist(raw,e->anchor,w)||classify(w,e->wrist,&confidence)==2||!solve(raw,*e,alpha*confidence,out)){
  session.stopped=true;return false;
 }
 smoothReversal(out,raw,PoseMul(root,PoseInv(camera)),gain,lockWeight*confidence,now);
 // The reversal filter adjusts only the collar and wrist after solve().
 // A rejected optional grip must leave the original arm and ammo clock alone.
 if(!PoseRigid(out[0])||!PoseRigid(out[Count-1])||distance2(out[0],raw.arm[0])>.36f){
  session.stopped=true;return false;
 }
 return true;
}
}
