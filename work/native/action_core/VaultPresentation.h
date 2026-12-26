#pragma once

#include "ArmRetarget.h"
#include "VaultArmPoseData.h"
#include "PoseRotationBridge.h"
#include "VaultPresentationClock.h"

// Included by the existing scoped first-person pose writer.
static bool GestureWriteBorrow(void* skeleton,u8* pose,const PoseMatrix* output,const PoseMatrix* root=0,u32 leftBones=26);
static volatile long vaultPresentationGeneration=1;
static volatile long vaultPresentationPublished=0;

namespace VaultPresentation {
enum class LeftPose { Brace, CheckHands, Native, PackBrace };
static LeftPose chooseLeftPose(void* weapon);

struct Session {
    void *actor,*weapon,*player,*view,*kit,*component,*context,*skeleton,*pose,*definition;
    u32 actorId,weaponId;
    VaultPresentationClock::Clock clock,visual;
    long long visualStart;
    long generation;
    LeftPose leftPose;
};

static Session session={0};
static volatile long sessionLock=0;

static bool acquire(){return _InterlockedCompareExchange(&sessionLock,1,0)==0;}
static void release(){_InterlockedExchange(&sessionLock,0);}
static long publishedGeneration(){
    const long published=vaultPresentationPublished;
    return published==vaultPresentationGeneration?published:0;
}
static bool hasPublication(){return publishedGeneration()!=0;}
static void cancelObserved(long observed){
    if(observed)_InterlockedCompareExchange(&vaultPresentationGeneration,
        static_cast<long>(static_cast<u32>(observed)+1u),observed);
}
static void cancel(){_InterlockedIncrement(&vaultPresentationGeneration);}
static bool enabled(){return RadialGestureMode==1&&RuntimeConfig.vaultEnabled==1;}

static void* firstPersonView(void* player,void* actor){
    if(!PlayerFovAccess::validPlayerFovPath(player)||method<void*>(player,0x17c)!=engine<void*>(0x4fe4c0))return 0;
    void* view=method<PtrMethod>(player,0x17c)(player);
    if(!view||field<void*>(view,0)!=engine<void*>(0x8e77a8)||field<u32>(view,8)!=1||
       field<void*>(view,-0x1c8)!=engine<void*>(0x8e7840)||field<void*>(view,-0x1a0)!=actor)return 0;
    return view;
}

static bool binding(void* actor,void* weapon,Session& out){
    if(!actor||actor!=local_actor()||!weapon||!LocalInfantryAccess::aliveAndControlled(actor)||
       field<void*>(actor,0x1f4)||inspect_weapon(actor)!=weapon||!GestureEquipment(weapon))return false;
    void* player=LocalInfantryAccess::currentLocalPlayer();
    void* view=firstPersonView(player,actor);
    if(!view)return false;
    void* skeleton=field<void*>(actor,0x288);
    if(!GestureOwnerProfile(actor,weapon,skeleton,false,true))return false;
    void* pose=field<void*>(skeleton,4);
    if(!PoseRigid(*static_cast<PoseMatrix*>(pose))||!PoseRigid(field<PoseMatrix>(pose,72)))return false;
    out.actor=actor;out.weapon=weapon;out.player=player;out.view=view;
    out.kit=field<void*>(actor,0x1f0);out.component=field<void*>(weapon,0x1a4);out.context=field<void*>(out.component,4);
    out.skeleton=skeleton;out.pose=pose;out.definition=field<void*>(skeleton,8);
    out.actorId=field<u32>(actor,0x10);out.weaponId=field<u32>(weapon,0x10);
    out.leftPose=chooseLeftPose(weapon);
    return true;
}

static bool snapshot(u32 now,Session& out){
    if(!hasPublication()||!enabled()||!acquire())return false;
    const bool current=session.generation==vaultPresentationGeneration;
    const bool active=current&&session.clock.live(now);
    if(active)out=session;
    else if(current)_InterlockedCompareExchange(&vaultPresentationPublished,0,session.generation);
    release();
    return active;
}

static bool owns(u32 now){Session s;return snapshot(now,s);}

static bool available(void* actor,void* weapon){
    if(!enabled()||GestureHasStarted()||gesture_borrow.active||GenericHolsterDisplayOwns(actor,weapon))return false;
    Session next={0};
    return binding(actor,weapon,next);
}

static bool usesThrowEquipment(void* weapon){
    void* animation=field<void*>(weapon,0x1a4);
    void* fire=field<void*>(weapon,0x184);
    return (animation&&field<void*>(animation,0)==engine<void*>(0x8f6ef8))||
           (fire&&field<void*>(fire,0)==engine<void*>(0x8f7c98));
}

enum class HandPose { InView, Parked, Unavailable };

static HandPose handPose(u8* pose,const PoseMatrix& rootInCamera,u32 firstBone,u32 mask=FirstPersonRig::FullArm){
    PoseMatrix wrist=rootInCamera;
    if(!mask)return HandPose::Unavailable;
    const u32 wristBone=firstBone+5;
    for(u32 bone=firstBone;bone<=wristBone;++bone){
        if(!(mask&(1u<<(bone-firstBone))))continue;
        const PoseMatrix local=field<PoseMatrix>(pose,bone*72);
        if(!PoseRigid(local))return HandPose::Unavailable;
        wrist=PoseMul(local,wrist);
    }
    const float x=wrist.a[12],y=wrist.a[13],z=wrist.a[14];
    // Confirm the wrist and distal joints are off the same side of the view.
    bool left=z>=0&&x<-.42f&&x< -1.2f*z;
    bool right=z>=0&&x>.42f&&x>1.2f*z;
    bool below=z>=0&&y<-.40f&&y< -z;
    bool behind=z<-.025f;
    for(u32 first=wristBone+1;first<=wristBone+17&&(left||right||below||behind);first+=4){
        PoseMatrix tip=wrist;
        for(u32 bone=first;bone<first+4;++bone){
            const PoseMatrix local=field<PoseMatrix>(pose,bone*72);
            if(!PoseRigid(local))return HandPose::Unavailable;
            tip=PoseMul(local,tip);
        }
        left=left&&tip.a[12]+.85f*tip.a[14]<-.075f;
        right=right&&tip.a[12]-.85f*tip.a[14]>.075f;
        below=below&&tip.a[13]+.50f*tip.a[14]<-.075f;
        behind=behind&&tip.a[14]<-.025f;
    }
    return left||right||below||behind ? HandPose::Parked : HandPose::InView;
}

static LeftPose chooseLeftPose(void* weapon){
    u32 length=0;
    const char* name=WeaponProfileTemplateName(weapon,length);
    if(name){
        // These packs have verified two-hand poses on a single held part.
        if(WeaponProfile::EqualCommand(name,"medikit")||WeaponProfile::EqualCommand(name,"ammokit")||
           WeaponProfile::EqualCommand(name,"bf3_ammobox"))return LeftPose::PackBrace;
        if(WeaponProfile::EqualCommand(name,"kni_knife")||WeaponProfile::EqualCommand(name,"knife_mki")||
           WeaponProfile::EqualCommand(name,"knife_shank")||
           WeaponProfile::EqualCommand(name,"defibrillator"))return LeftPose::Native;
    }
    if(usesThrowEquipment(weapon))return LeftPose::Native;
    void* ammo=field<void*>(weapon,0x194);
    if(!field<void*>(weapon,0x18c)&&ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5798)&&
       field<void*>(ammo,-4)==weapon)return LeftPose::Native;
    // SingleFireComp is shared by rifles. Check the evaluated pose for a
    // parked hand instead of deciding from the movement-time snapshot.
    return LeftPose::CheckHands;
}

// The caller has bound a supported handheld context. Reuse the engine's fire
// busy check and the existing grenade playback check, including short throws.
static bool throwEquipmentIdle(void* weapon,void* context){
    if(!context||!GenericHolsterFireIdle(weapon))return false;
    void* fire=field<void*>(weapon,0x184);
    if(fire&&field<void*>(fire,0)==engine<void*>(0x8f7c98)&&
       (field<void*>(fire,-4)!=weapon||field<u8>(fire,0x138)||field<u8>(fire,0x139)||field<u8>(fire,0x180)))return false;
    return !field<u8>(context,0x59)&&!field<u8>(context,0x5a)&&!field<u8>(context,0x5b)&&!quick_attack_playing(weapon,4);
}

static bool hip(void* actor,void* weapon){
    if(usesThrowEquipment(weapon)){
        if(!throwEquipmentIdle(weapon,GenericHolsterEquipmentContext(weapon)))return false;
        // With no zoom component, the short-throw message is not an ADS flag.
        if(!field<void*>(weapon,0x18c))return true;
    }
    return !GestureAimBlocked(actor,weapon);
}

static bool start(void* actor,void* weapon,u32 now,u32 movementBudget){
    const long current=vaultPresentationGeneration;
    if(!enabled()||GestureHasStarted()||gesture_borrow.active||
       GenericHolsterDisplayOwns(actor,weapon)||!hip(actor,weapon))return false;
    Session next={0};
    if(!binding(actor,weapon,next)||!acquire())return false;
    if(session.generation==current&&session.clock.live(now)){release();return false;}
    const long nextGeneration=static_cast<long>(static_cast<u32>(current)+1u);
    if(_InterlockedCompareExchange(&vaultPresentationGeneration,nextGeneration,current)!=current){release();return false;}
    next.clock={now,now,0,0,0,false,movementBudget};next.generation=nextGeneration;
    next.visual=next.clock;
    if(!DefaultSideTime::Counter(next.visualStart))next.visualStart=0;
    session=next;
    _InterlockedExchange(&vaultPresentationPublished,nextGeneration);
    release();
    return vaultPresentationGeneration==nextGeneration;
}

// GetTickCount may jump by two frame intervals and then repeat. Only the
// visual timeline uses QPC. The gameplay lease still uses the original clock.
static u32 visualNow(const Session& s,u32 now){
    long long q=0;
    if(!s.visualStart||!DefaultSideTime::Counter(q)||q<s.visualStart)return now;
    const double ms=DefaultSideTime::PositiveCounter(q-s.visualStart)*1000.0/
                    DefaultSideTime::PositiveCounter(DefaultSideTime::frequency);
    if(!(ms>=0&&ms<10000))return now;
    const u32 tick=s.clock.started+static_cast<u32>(static_cast<int>(ms+.5));
    return tick-now<=32u||now-tick<=32u?tick:now;
}

static void advance(float committedProgress,u32 now,u32 stepMs){
    if(!hasPublication()||!acquire())return;
    if(session.generation==vaultPresentationGeneration&&session.clock.live(now)){
        session.clock.commit(committedProgress,now,stepMs);
        session.visual.commit(committedProgress,visualNow(session,now),stepMs);
    }
    release();
}

static bool landed(u32 now){
    if(!hasPublication()||!acquire())return false;
    const bool active=session.generation==vaultPresentationGeneration&&session.clock.live(now);
    if(active){session.clock.land(now);session.visual.land(visualNow(session,now));}
    release();
    return active;
}

static bool stillCurrent(const Session& s){
    if(!enabled()||s.generation!=vaultPresentationGeneration||s.player!=LocalInfantryAccess::currentLocalPlayer()||s.actor!=local_actor()||
       !LocalInfantryAccess::aliveAndControlled(s.actor)||field<void*>(s.actor,0x1f4)||field<void*>(s.actor,0x1f0)!=s.kit||
       field<u32>(s.actor,0x10)!=s.actorId||inspect_weapon(s.actor)!=s.weapon||field<u32>(s.weapon,0x10)!=s.weaponId||
       !GestureEquipment(s.weapon)||field<void*>(s.weapon,0x1a4)!=s.component||field<void*>(s.component,4)!=s.context||
       field<void*>(s.actor,0x288)!=s.skeleton||field<void*>(s.skeleton,4)!=s.pose||
       field<void*>(s.skeleton,8)!=s.definition||!SemanticRig::fixedAllowed(s.actor,s.skeleton))return false;
    return firstPersonView(s.player,s.actor)==s.view&&hip(s.actor,s.weapon)&&s.generation==vaultPresentationGeneration;
}

static float progress(const Session& s,u32 now){return s.visual.progress(visualNow(s,now));}

static constexpr float RadiansPerDegree=.01745329252f;
static constexpr float leftSupportRelease=.28f;
static float transition(float t,float begin,float end){return GenericHolsterEase((t-begin)/(end-begin));}
static float pulse(float t,float begin,float peak,float release,float end){
    return transition(t,begin,peak)*(1-transition(t,release,end));
}

static bool applyCameraMotion(PoseMatrix& camera,float t){
    if(!(t>0&&t<1)||!PoseRigid(camera))return false;
    // Lift with the bracing hand, glance down during the left lean, and
    // level the view before the separate confirmed-footing dip.
    const float lift=7.0f*pulse(t,0,.24f,leftSupportRelease,.64f);
    const float crossDip=2.6f*pulse(t,.30f,.50f,.58f,.76f);
    const float settle=1.8f*pulse(t,VaultPresentationClock::landingProgress,.862f,.875f,1);
    const float pitch=(lift-crossDip-settle)*RadiansPerDegree;
    const float roll=6.0f*pulse(t,.10f,.31f,.39f,.70f)*RadiansPerDegree;
    if(pitch==0&&roll==0)return false;
    const float halfPitch=-pitch*.5f,halfRoll=roll*.5f;
    const PoseQuat pitchRotation={PoseSin(halfPitch),0,0,PoseSin(1.57079632679f-halfPitch)};
    const PoseQuat rollRotation={0,0,PoseSin(halfRoll),PoseSin(1.57079632679f-halfRoll)};
    // Positive roll sends the top of the view toward local left. The roll
    // uses the already pitched forward axis and preserves the camera position.
    const PoseMatrix pitched=PoseMul(PoseFromQuat(pitchRotation),camera);
    const PoseMatrix adjusted=PoseMul(PoseFromQuat(rollRotation),pitched);
    if(!PoseRigid(adjusted))return false;
    camera=adjusted;
    return true;
}

struct ArmSample {u32 low,high;float spline,weight,palmWeight,fingerWeight;};

static ArmSample armSample(float t){
    if(!(t>0&&t<1))return {0,0,0,0,0,0};
    // The last authored key rests below the view. Turn the palm on the way
    // in and start shaping the fingers before the wrist reaches the grip.
    if(t>=VaultPresentationClock::landingProgress){
        const float elapsed=(t-VaultPresentationClock::landingProgress)/(1-VaultPresentationClock::landingProgress);
        // Bias the smoothstep toward the earlier reach and leave a longer
        // deceleration near the grip. Both ends still have zero velocity.
        const float wrist=elapsed<.95f?elapsed/.95f:1.f;
        const float reach=GenericHolsterEase(wrist+.60f*wrist*(1-wrist));
        const float palm=elapsed<.86f?elapsed/.86f:1.f;
        const float turn=palm*palm*(3-2*palm);
        return {3,3,0,1-reach,1-turn,1-transition(elapsed,.35f,1)};
    }
    const float weight=transition(t,.018f,.22f);
    // Turn the palm over the full entry, without concentrating most of
    // the rotation into the middle of the shorter wrist translation.
    const float turn=t<=.018f?0.f:t<.22f?(t-.018f)/.202f:1.f;
    const float palm=turn*turn*(3-2*turn);
    const float fingerWeight=transition(t,0,.18f);
    if(t<.095f)return {0,0,0,weight,palm,fingerWeight};
    if(t<.25f)return {0,1,transition(t,.095f,.25f),weight,palm,fingerWeight};
    if(t<leftSupportRelease)return {1,1,0,weight,weight,fingerWeight};
    if(t<.58f)return {1,2,transition(t,leftSupportRelease,.58f),weight,weight,fingerWeight};
    if(t<.63f)return {2,2,0,weight,weight,fingerWeight};
    if(t<.805f)return {2,3,transition(t,.63f,.805f),weight,weight,fingerWeight};
    return {3,3,0,weight,weight,fingerWeight};
}

struct WristPoint {float x,y,z;};
static WristPoint origin(const PoseMatrix& pose){return {pose.a[12],pose.a[13],pose.a[14]};}
static WristPoint operator+(WristPoint a,WristPoint b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static WristPoint operator-(WristPoint a,WristPoint b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static WristPoint operator*(WristPoint a,float factor){return {a.x*factor,a.y*factor,a.z*factor};}
static float dot(WristPoint a,WristPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static float length(WristPoint p){return PoseSqrt(dot(p,p));}

static bool aimArmSegment(PoseMatrix& joint,WristPoint from,WristPoint to){
    const float a=length(from),b=length(to);
    if(!(a>.0001f&&b>.0001f))return false;
    from=from*(1/a);to=to*(1/b);
    const float cosine=dot(from,to);
    if(!(cosine>-.65f&&cosine<1.0001f))return false;
    const PoseQuat rotation={from.y*to.z-from.z*to.y,from.z*to.x-from.x*to.z,
        from.x*to.y-from.y*to.x,1+cosine};
    PoseMatrix aimed=PoseMul(joint,PoseFromQuat(PoseUnit(rotation)));
    for(u32 i=12;i<15;++i)aimed.a[i]=joint.a[i];
    if(!PoseRigid(aimed))return false;
    joint=aimed;
    return true;
}

struct ArmArcs {PoseArc upper,lower,palm;};

static float segmentWeight(float meters){
    return transition(meters,.12f,.16f)*(1-transition(meters,.30f,.35f));
}

static bool guideWrist(u8* pose,const PoseMatrix& authored,const PoseMatrix& authoredUpper,const PoseMatrix& authoredLower,bool entering,const ArmSample& sample,float correctionLimit,PoseMatrix (&output)[26],ArmArcs& arc,const PoseMatrix* virtualWrist=nullptr){
    // The supported left arm has six chained joints through the wrist.
    // Keep the blended clavicle, then solve the two real
    // segments toward the wrist target in weapon-root space.
    PoseMatrix shown[6],native=PoseIdentity();
    PoseMatrix nativeUpper={},nativeLower={};
    for(u32 i=0;i<6;++i){
        shown[i]=i?PoseMul(output[i],shown[i-1]):output[i];
        const PoseMatrix local=i==FirstPersonRig::Wrist&&virtualWrist?*virtualWrist:field<PoseMatrix>(pose,(i+2)*72);
        native=PoseMul(local,native);
        if(i==1)nativeUpper=native;
        if(i==3)nativeLower=native;
    }
    PoseMatrix wristPose;
    if(!PoseRotationBridge(native,authored,sample.palmWeight,arc.palm.rotation,arc.palm.valid,wristPose))return false;
    const WristPoint shoulder=origin(shown[1]),elbow=origin(shown[3]),oldWrist=origin(shown[5]);
    WristPoint target=origin(native)+(origin(authored)-origin(native))*sample.weight;
    const WristPoint correction=target-oldWrist;
    const float error=length(correction);
    // Keep both approaches continuous near the positional correction limit.
    if(error>correctionLimit*.9f){
        const float reserve=.1f*correctionLimit;
        const float excess=error-(correctionLimit-reserve);
        target=oldWrist+correction*((correctionLimit-reserve*reserve/(reserve+excess))/error);
    }
    const WristPoint upper=elbow-shoulder,lower=oldWrist-elbow;
    const float a=length(upper),b=length(lower);
    const WristPoint nativeElbow=origin(nativeLower);
    float gain=segmentWeight(a)*segmentWeight(b);
    if(!entering){
        // A parked or incompatible grip is not a reachable brace target.
        // Fade out position guidance over one to two full arm spans.
        const float travel=length(origin(native)-origin(authored));
        gain*=segmentWeight(length(origin(native)-nativeElbow))*(1-transition(travel,.7f,1.4f));
    }
    // A helper track can alter the apparent segment length mid-blend.
    // Fade the positional solve without losing the wrist's facing.
    if(!(gain>=0&&gain<=1))return false;
    if(gain<1)target=oldWrist+(target-oldWrist)*gain;
    if(gain<=0){
        arc.upper.valid=arc.lower.valid=0;
        PoseMatrix local=PoseMul(wristPose,PoseInv(shown[4]));
        for(u32 i=12;i<15;++i)local.a[i]=output[5].a[i];
        if(!PoseRigid(local))return false;
        output[5]=local;
        return true;
    }
    const WristPoint reach=target-shoulder;
    const float d=length(reach);
    if(!(a>.12f&&a<.35f&&b>.12f&&b<.35f&&d>.025f&&d<a+b&&
         dot(target-oldWrist,target-oldWrist)<correctionLimit*correctionLimit))return false;
    const WristPoint direction=reach*(1/d);
    const float along=(a*a-b*b+d*d)/(2*d);
    const float perpendicularSquared=a*a-along*along;
    // Blending local joint rotations can swing the elbow across the view
    // even when the wrist path is smooth. Interpolate the elbow guide in
    // the same root space as the wrist before projecting onto the bend plane.
    const WristPoint pole=nativeElbow+(origin(authoredLower)-nativeElbow)*sample.weight-shoulder;
    const WristPoint mixed=gain<1?upper+(pole-upper)*gain:pole;
    WristPoint bend=mixed-direction*dot(mixed,direction);
    const float bendLength=length(bend);
    if(!(perpendicularSquared>.000001f&&bendLength>.002f))return false;
    const WristPoint newElbow=shoulder+direction*along+bend*(PoseSqrt(perpendicularSquared)/bendLength);

    // During recovery, interpolating the chain locally can spin the elbow
    // around the wrist. Aim from the two root-space endpoint orientations.
    PoseMatrix shoulderPose=shown[1];
    if(!entering){
        PoseMatrix preferred;
        if(!PoseRotationBridge(nativeUpper,authoredUpper,sample.weight,arc.upper.rotation,arc.upper.valid,preferred))return false;
        for(u32 i=12;i<15;i++)preferred.a[i]=shown[1].a[i];
        shoulderPose=preferred;
    }
    const WristPoint initial=entering?upper:origin(PoseMul(output[3],PoseMul(output[2],shoulderPose)))-shoulder;
    if(!aimArmSegment(shoulderPose,initial,newElbow-shoulder))return false;
    const PoseMatrix upperTwist=PoseMul(output[2],shoulderPose);
    PoseMatrix elbowPose=PoseMul(output[3],upperTwist);
    if(!entering){
        PoseMatrix preferred;
        if(!PoseRotationBridge(nativeLower,authoredLower,sample.weight,arc.lower.rotation,arc.lower.valid,preferred))return false;
        for(u32 i=12;i<15;i++)preferred.a[i]=elbowPose.a[i];
        elbowPose=preferred;
    }
    const PoseMatrix before=PoseMul(output[5],PoseMul(output[4],elbowPose));
    if(!aimArmSegment(elbowPose,origin(before)-origin(elbowPose),target-origin(elbowPose)))return false;
    const PoseMatrix lowerTwist=PoseMul(output[4],elbowPose);
    const WristPoint wristError=origin(PoseMul(output[5],lowerTwist))-target;
    if(!(dot(wristError,wristError)<.0005f*.0005f))return false;
    wristPose.a[12]=target.x;wristPose.a[13]=target.y;wristPose.a[14]=target.z;
    PoseMatrix upperLocal=PoseMul(shoulderPose,PoseInv(shown[0]));
    PoseMatrix lowerLocal=PoseMul(elbowPose,PoseInv(upperTwist));
    PoseMatrix wristLocal=PoseMul(wristPose,PoseInv(lowerTwist));
    for(u32 i=12;i<15;++i){
        upperLocal.a[i]=output[1].a[i];
        lowerLocal.a[i]=output[3].a[i];
        wristLocal.a[i]=output[5].a[i];
    }
    if(!PoseRigid(upperLocal)||!PoseRigid(lowerLocal)||!PoseRigid(wristLocal))return false;
    output[1]=upperLocal;output[3]=lowerLocal;output[5]=wristLocal;
    return true;
}

static bool armPose(u8* pose,float t,PoseMatrix (&output)[26],const PoseMatrix* displayedRoot,ArmArcs& arc,u32 leftMask=FirstPersonRig::FullArm){
    const ArmSample sample=armSample(t);
    if(!leftMask||(sample.weight<=0&&sample.fingerWeight<=0))return false;
    const PoseMatrix camera=field<PoseMatrix>(pose,0);
    const PoseMatrix root=displayedRoot?*displayedRoot:field<PoseMatrix>(pose,72);
    if(!PoseRigid(camera)||!PoseRigid(root))return false;
    const PoseMatrix parentCompensation=PoseMul(camera,PoseInv(root));
    const bool shortWrist=leftMask!=FirstPersonRig::FullArm&&sample.weight>0;
    PoseMatrix virtualWrist;
    if(shortWrist){
        const PoseMatrix forearm=field<PoseMatrix>(pose,5*72),twist=field<PoseMatrix>(pose,6*72);
        // Evaluate the native grip in the authored six-slot chain. The
        // skipped parents still skin the sleeve and keep their own motion.
        virtualWrist=field<PoseMatrix>(pose,7*72);
        if(!ArmRetarget::wristToFullChain(virtualWrist,forearm,twist,leftMask))return false;
    }
    const bool guide=sample.weight>0&&sample.weight<1;
    PoseMatrix authoredWrist=PoseIdentity();
    PoseMatrix authoredUpper={},authoredLower={};
    for(u32 bone=0;bone<26;++bone){
        const PoseMatrix raw=bone==FirstPersonRig::Wrist&&shortWrist?virtualWrist:field<PoseMatrix>(pose,(bone+2)*72);
        if(!PoseRigid(raw))return false;
        // Slots 0–5 end at the wrist. The thumb chain starts at slot 6.
        const float weight=bone<6?sample.weight:sample.fingerWeight;
        if(weight<=0){output[bone]=raw;continue;}
        const PoseQuat a=VaultArmRotations[sample.low][bone],b=VaultArmRotations[sample.high][bone];
        PoseMatrix target=PoseFromQuat(sample.low==sample.high?a:PoseSlerp(a,b,sample.spline));
        for(u32 axis=0;axis<3;++axis)target.a[12+axis]=VaultArmTranslations[bone][axis];
        if(bone==0)target=PoseMul(target,parentCompensation);
        if(!PoseRigid(target))return false;
        if(guide&&bone<6)authoredWrist=PoseMul(target,authoredWrist);
        if(guide&&bone==1)authoredUpper=authoredWrist;
        if(guide&&bone==3)authoredLower=authoredWrist;
        const float rotationWeight=bone==5?sample.palmWeight:weight;
        output[bone]=PoseFromQuat(PoseSlerp(PoseFromMatrix(raw),PoseFromMatrix(target),rotationWeight));
        for(u32 axis=12;axis<15;++axis)output[bone].a[axis]=raw.a[axis]+weight*(target.a[axis]-raw.a[axis]);
        if(!PoseRigid(output[bone]))return false;
    }
    // Guide both transitions away from and back to the live grip. Keep the
    // local blend if this equipment's wrist cannot be reached safely.
    if(guide){
        const bool entering=t<VaultPresentationClock::landingProgress;
        if(!guideWrist(pose,authoredWrist,authoredUpper,authoredLower,entering,sample,entering?.28f:.18f,
                       output,arc,shortWrist?&virtualWrist:nullptr))arc={};
    }
    if(shortWrist&&!ArmRetarget::wristFromFullChain(output[FirstPersonRig::Wrist],output[3],output[4],leftMask))return false;
    return true;
}

static constexpr float weaponReady=.795f;

static bool equipmentPose(const PoseMatrix& camera,const PoseMatrix& root,float t,PoseMatrix& output,float loweringScale){
    if(!(t>0&&t<1)||!PoseRigid(camera)||!PoseRigid(root))return false;
    // Set the weapon back in the native hold just before the open palm arrives.
    // Once there, the left wrist and fingers can close on a steady grip.
    if(t>=weaponReady){output=root;return true;}
    constexpr float releaseAt=.045f;
    const float tuck=pulse(t,releaseAt,.18f,.26f,.56f);
    const float dip=static_cast<float>(static_cast<int>(GenericHolsterClampUnsigned(RuntimeConfig.vaultHandDipMilliDegrees,0,30000)))/1000.f;
    const float raise=static_cast<float>(static_cast<int>(GenericHolsterClampUnsigned(RuntimeConfig.vaultHandRaiseMilliDegrees,0,45000)))/1000.f;
    // Keep the weapon low while the left palm braces. Raise it through the
    // crossing, while the left arm clears the lower edge of the view.
    const float pitch=raise*pulse(t,leftSupportRelease,.48f,.51f,weaponReady)-dip*pulse(t,releaseAt,.16f,.21f,.44f);
    const auto lower=GenericHolsterClampUnsigned(RuntimeConfig.vaultHandLowerMm,0,180);
    const auto retreat=GenericHolsterClampUnsigned(RuntimeConfig.vaultHandRetreatMm,0,150);
    GenericHolsterParams settings=GenericHolsterMakeParams(600,0,0,0,lower,retreat,0,1,1);
    settings.pitchRadians=pitch*RadiansPerDegree;
    const float roll=static_cast<float>(static_cast<int>(GenericHolsterClampUnsigned(RuntimeConfig.vaultHandRollMilliDegrees,0,20000)))/1000.f;
    settings.adsRollRadians=roll*pulse(t,.16f,.35f,.43f,.745f)*RadiansPerDegree;
    settings.loweringMeters*=tuck*loweringScale;
    settings.retreatMeters*=tuck;
    PoseMatrix relative=PoseMul(root,PoseInv(camera));
    // Cant around a camera-forward axis through the current grip group.
    PoseMatrix pivot=PoseIdentity();
    for(u32 axis=12;axis<15;++axis)pivot.a[axis]=relative.a[axis];
    if(!GenericHolsterPose(relative,pivot,1,settings))return false;
    const float shift=static_cast<float>(static_cast<int>(GenericHolsterClampUnsigned(RuntimeConfig.vaultHandShiftMm,0,120)))/1000.f;
    relative.a[12]+=shift*pulse(t,releaseAt,.21f,.39f,.765f);
    output=PoseMul(relative,camera);
    return PoseRigid(output);
}

static LeftPose evaluatedLeftPose(u8* pose,void* definition=nullptr){
    const PoseMatrix camera=field<PoseMatrix>(pose,0),root=field<PoseMatrix>(pose,72);
    if(!PoseRigid(camera)||!PoseRigid(root))return LeftPose::Native;
    const PoseMatrix rootInCamera=PoseMul(root,PoseInv(camera));
    const u32 left=definition?FirstPersonRig::armMask(definition,FirstPersonRig::Left):FirstPersonRig::FullArm;
    const u32 right=definition?FirstPersonRig::armMask(definition,FirstPersonRig::Right):FirstPersonRig::FullArm;
    return handPose(pose,rootInCamera,FirstPersonRig::Left,left)==HandPose::InView &&
        handPose(pose,rootInCamera,FirstPersonRig::Right,right)==HandPose::InView ?
        LeftPose::Brace : LeftPose::Native;
}

static bool resolveLeftPose(Session& s,u8* pose){
    if(s.leftPose!=LeftPose::CheckHands)return s.leftPose!=LeftPose::Native;
    const LeftPose evaluated=evaluatedLeftPose(pose,s.definition);
    if(!acquire())return false;
    const bool current=session.generation==s.generation&&s.generation==vaultPresentationGeneration;
    if(current){
        if(session.leftPose==LeftPose::CheckHands)session.leftPose=evaluated;
        s.leftPose=session.leftPose;
    }
    release();
    return current&&s.leftPose==LeftPose::Brace;
}

static bool framePose(u8* pose,float t,PoseMatrix& rootOutput,PoseMatrix (&armOutput)[26],LeftPose mode,ArmArcs& arc,void* definition=nullptr){
    if(mode==LeftPose::CheckHands)mode=evaluatedLeftPose(pose,definition);
    if(mode==LeftPose::Native)return false;
    const PoseMatrix camera=field<PoseMatrix>(pose,0),root=field<PoseMatrix>(pose,72);
    // Shared packs sit lower in the native hold and need less vertical tuck.
    if(!equipmentPose(camera,root,t,rootOutput,mode==LeftPose::PackBrace?.67f:1.f))return false;
    // Convert the authored left shoulder into the displayed weapon root
    // before blending it with the native grip in that root's local space.
    const u32 left=definition?FirstPersonRig::armMask(definition,FirstPersonRig::Left):FirstPersonRig::FullArm;
    return armPose(pose,t,armOutput,&rootOutput,arc,left);
}

// Run last so a reload or optic layer can finish consuming the original pose.
// Both hierarchy scopes must be the same live, outer, synchronous invocation.
static void postBlend(void* skeleton,void* actor,u32 caller){
    if(!hasPublication()||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
       !gesture_scope_lock||gesture_scope_thread!=GestureThread()||gesture_scope_depth!=1||gesture_scope_skeleton!=skeleton||
       caller!=(u32)RootHierarchyReturnAddress)return;
    const u32 now=clock_ms();
    Session s;
    if(!snapshot(now,s)||s.leftPose==LeftPose::Native||s.actor!=actor||s.skeleton!=skeleton||!stillCurrent(s))return;
    u8* pose=static_cast<u8*>(s.pose);
    // Resolve an inferred grip once on the first evaluated pose. Rechecking
    // while the player moves can switch a visible bracing arm mid-vault.
    if(!resolveLeftPose(s,pose))return;
    const u32 rawHash=GestureHash(pose,70*72);
    PoseMatrix root,arm[26];
    // Only this locked outer display pass owns the history. A new vault,
    // a reversed clock or a change of phase starts a fresh set of arcs.
    static ArmArcs shownArc={};
    static long shownGeneration=0;
    static float shownProgress=0;
    const float t=progress(s,now);
    const bool entering=t<VaultPresentationClock::landingProgress;
    const bool samePhase=entering==(shownProgress<VaultPresentationClock::landingProgress);
    ArmArcs next=(s.generation==shownGeneration&&samePhase&&t>=shownProgress)?shownArc:ArmArcs{};
    if(framePose(pose,t,root,arm,s.leftPose,next,s.definition)&&field<void*>(skeleton,4)==pose&&field<void*>(skeleton,8)==s.definition&&
       field<u32>(skeleton,0x14)==70&&GestureHash(pose,70*72)==rawHash&&gesture_scope_depth==1&&s.generation==vaultPresentationGeneration){
        if(GestureWriteBorrow(skeleton,pose,arm,&root)){
            shownGeneration=s.generation;shownProgress=t;shownArc=next;
        }
    }
}
}

extern "C" void __cdecl VaultRendererCameraApply(void* player,PoseMatrix* rendererCopy){
    const u32 now=clock_ms();
    VaultPresentation::Session s;
    if(!rendererCopy||!VaultPresentation::snapshot(now,s)||s.player!=player||!VaultPresentation::stillCurrent(s))return;
    PoseMatrix adjusted=*rendererCopy;
    if(VaultPresentation::applyCameraMotion(adjusted,s.visual.cameraProgress(VaultPresentation::visualNow(s,now)))&&
       s.generation==vaultPresentationGeneration)*rendererCopy=adjusted;
}

extern "C" __declspec(naked) void VaultRendererCameraHook(){
    __asm {
        // 4533A3: only the stack copy about to go to renderer camera virtual +60.
        pushfd
        push eax
        mov eax,dword ptr[vaultPresentationPublished]
        cmp eax,dword ptr[vaultPresentationGeneration]
        pop eax
        jne NativeCamera
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        mov eax,dword ptr[ebp+8]
        lea eax,[eax-60h]
        push eax
        push dword ptr[ebp]
        call VaultRendererCameraApply
        add esp,8
        fxrstor [esp]
        mov esp,ebp
        popad
    NativeCamera:
        popfd
        mov edx,dword ptr[eax]
        lea ecx,[ebp-60h]
        ret
    }
}
