#pragma once
// Row-vector transforms; shared with the accepted DefaultSIDE sight-line roll.
static PoseMatrix PresentationAroundSightLine(const PoseMatrix& pose,const PoseMatrix& line,float angle){
 PoseQuat roll={0,0,PoseSin(angle*.5f),PoseSin(1.57079632679f-angle*.5f)};
 return PoseMul(PoseMul(PoseMul(pose,PoseInv(line)),PoseFromQuat(roll)),line);
}
// U15: immutable per-admission settings; defaults reproduce accepted U14.
struct GenericHolsterParams {
 unsigned int durationMs,loweringExponent,retreatExponent;
 float pitchRadians,adsRollRadians,screenRollRadians,loweringMeters,retreatMeters,rotationLead;
};
static unsigned int GenericHolsterClampUnsigned(unsigned int n,unsigned int lo,unsigned int hi){return n<lo?lo:n>hi?hi:n;}
static int GenericHolsterClampSigned(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static GenericHolsterParams GenericHolsterMakeParams(unsigned int duration,int pitch,int adsRoll,int screenRoll,unsigned int lowering,unsigned int retreat,unsigned int lead,unsigned int dropExponent,unsigned int backExponent){
 GenericHolsterParams p;
 p.durationMs=GenericHolsterClampUnsigned(duration,100,2000);
 // Double conversion rounds to the same float angles as the accepted literals.
 p.pitchRadians=(float)(GenericHolsterClampSigned(pitch,-60000,60000)*.000017453292519943295);
 p.adsRollRadians=(float)(GenericHolsterClampSigned(adsRoll,-90000,90000)*.000017453292519943295);
 p.screenRollRadians=(float)(GenericHolsterClampSigned(screenRoll,-90000,90000)*.000017453292519943295);
 p.loweringMeters=(float)GenericHolsterClampUnsigned(lowering,0,1500)/1000.0f;
 p.retreatMeters=(float)GenericHolsterClampUnsigned(retreat,0,750)/1000.0f;
 p.rotationLead=(float)GenericHolsterClampUnsigned(lead,0,100)/100.0f;
 p.loweringExponent=GenericHolsterClampUnsigned(dropExponent,1,5);
 p.retreatExponent=GenericHolsterClampUnsigned(backExponent,1,5);
 return p;
}
static unsigned int GenericHolsterRemainingMs(float distance,const GenericHolsterParams& p){
 unsigned int ms=(unsigned int)(int)((float)p.durationMs*distance);return ms<25?25:ms;
}
static unsigned int GenericHolsterWatchdogMs(unsigned int duration){return duration+500>1500?duration+500:1500;}
// Quintic time easing: zero speed AND acceleration at the two endpoints.
// One reversible phase owns every component; no independent clocks on cancel.
static float GenericHolsterEase(float t){
 if(t<=0)return 0;
 if(t>=1)return 1;
 // Evaluate on [0,.5] to avoid float cancellation near the end.
 float x=t>.5f?1-t:t;
 float eased=x*x*x*(x*(x*6-15)+10);
 return t>.5f?1-eased:eased;
}
static float GenericHolsterPower(float p,unsigned int exponent){float result=p;for(unsigned int i=1;i<exponent;i++)result*=p;return result;}
static float GenericHolsterRotationPhase(float p,const GenericHolsterParams& settings){return p+settings.rotationLead*p*(1-p);}
static float GenericHolsterDropPhase(float p,const GenericHolsterParams& settings){return GenericHolsterPower(p,settings.loweringExponent);}
static float GenericHolsterBackPhase(float p,const GenericHolsterParams& settings){return GenericHolsterPower(p,settings.retreatExponent);}
static bool GenericHolsterPose(PoseMatrix& relative,const PoseMatrix& line,float phase,const GenericHolsterParams& settings){
 if(!(phase>=0&&phase<=1)||!PoseRigid(relative)||!PoseRigid(line))return false;
 if(phase==0)return true;
 // Positive X pitches +Z down in this row-vector convention: use negative X.
 float turn=GenericHolsterRotationPhase(phase,settings);
 float pitch=-settings.pitchRadians*turn;
 PoseQuat q={PoseSin(pitch*.5f),0,0,PoseSin(1.57079632679f-pitch*.5f)};
 // Roll first about the transported ADS optical line, never camera/screen Z.
 // Positive local Z sends +Y towards -X: left roll viewed down the sight line.
 PoseMatrix rolled=PresentationAroundSightLine(relative,line,settings.adsRollRadians*turn);
 float x=rolled.a[12],y=rolled.a[13],z=rolled.a[14];
 PoseMatrix result=PoseMul(rolled,PoseFromQuat(q));
 // Defaults retain the accepted upward lift and downward exit: draw-back
 // p squared precedes drop p cubed. Custom exponents change only this phasing.
 // Keep the original fallback's root-pivot pitch; roll pivot displacement is
 // retained, then apply the model-reviewed camera-relative drop/draw-back offsets.
 result.a[12]=x;result.a[13]=y-settings.loweringMeters*GenericHolsterDropPhase(phase,settings);result.a[14]=z-settings.retreatMeters*GenericHolsterBackPhase(phase,settings);
 // Separate user-requested screen-center roll, AFTER the ADS-line roll,
 // pitch and offsets. Camera-space origin is the pivot, not the gun root.
 float screenAngle=settings.screenRollRadians*turn;
 PoseQuat screenRoll={0,0,PoseSin(screenAngle*.5f),PoseSin(1.57079632679f-screenAngle*.5f)};
 result=PoseMul(result,PoseFromQuat(screenRoll));
 if(!PoseRigid(result))return false;
 relative=result;return true;
}

