#pragma once
// Progress is authored ADS time, independent of native mechanical clocks.
namespace DefaultSidePolicy {
struct State {float phase,lowering,target,lowerPerPhase;unsigned int stamp;bool side,initialized;float offset,offsetPerEase;};
static void Reset(State& s){s=State();}
static float Approach(float value,float target,float amount){
 if(value<target)return value+amount<target?value+amount:target;
 return value-amount>target?value-amount:target;
}
// In a verified HIP entry the full model is already on screen. Use its
// HIP source throughout; the authored SIDE phase supplies the transition.
static float PoseSourceWeight(float phase,bool hipEntry,bool splitModel=false){
 if(!(phase>0&&phase<1))return 0;
 if(phase<=.5f){
  if(hipEntry)return 1;
  const float t=phase*2;
  return t*t*(3-2*t);
 }
 // The scoped idle can place a cut-down model much closer to the camera.
 // Both models use their own poses: the complete one follows the authored
 // path up to MAIN, then the original scoped model takes over at MAIN.
 if(splitModel)return 1;
 const float t=(phase-.5f)*2;
 return (1-t)*(1-t)*(1+2*t);
}
struct SourceBlend {float phase,target,weight,from,to,correction;bool ready,pinned,splitModel;};
static float SourceBlendRemaining(const SourceBlend& s){
 if(s.correction==0)return 0;
 const float t=(s.phase-s.from)/(s.to-s.from);
 if(t>=1)return 0;
 if(t<=0)return 1;
 return (1-t)*(1-t)*(1+2*t);
}
static float SampleSourceBlend(SourceBlend& s,float phase,float target,bool pinHip,bool splitModel=false){
 const float base=PoseSourceWeight(phase,pinHip,splitModel);
 if(!s.ready){s={phase,target,base,phase,phase,0,true,pinHip,splitModel};return base;}
 if(s.pinned!=pinHip||s.splitModel!=splitModel||(s.correction!=0&&s.target!=target)){
  s.from=s.phase;
  // The two source curves already agree at SIDE. A trip to MAIN can
  // finish this handoff there instead of carrying it into the upper half.
  s.to=s.phase<=.5f&&target>.5f?.5f:target;
  s.correction=s.to==s.from?0:s.weight-PoseSourceWeight(s.phase,pinHip,splitModel);
 }
 s.phase=phase;s.target=target;s.pinned=pinHip;s.splitModel=splitModel;
 const float remaining=SourceBlendRemaining(s);
 if(remaining==0)s.correction=0;
 const float weight=base+s.correction*remaining;
 s.weight=weight<0?0:weight>1?1:weight;
 return s.weight;
}
static bool FullModelTransitionPhase(float phase){return phase>=.5f&&phase<1;}
static float MappedSampleWeight(const SourceBlend& blend,bool anchored){
 const float phase=blend.phase;
 if(blend.splitModel&&phase>.5f&&phase<1)return 1;
 if(anchored&&blend.pinned&&phase>0&&phase<=.5f)return 1;
 return blend.weight;
}
// A mild S only for added roll/translation; authored phase and raw lowering
// stay unchanged for native references, direction correction and FOV.
static float OffsetEase(float x){if(x<0)x=0;if(x>1)x=1;return x+.35f*(x*x*(3-2*x)-x);}
static void ReanchorOffset(State& s,float target){
 float remaining=OffsetEase(target)-OffsetEase(s.lowering);
 s.offsetPerEase=remaining!=0?(target-s.offset)/remaining:0;
}
static void Retarget(State& s,float target,float lowerTarget){
 float distance=target-s.phase;if(distance<0)distance=-distance;
 float lowerDistance=lowerTarget-s.lowering;if(lowerDistance<0)lowerDistance=-lowerDistance;
 s.lowerPerPhase=distance>.000001f?lowerDistance/distance:0;
 s.target=target;ReanchorOffset(s,lowerTarget);
}
static bool Advance(State& s,unsigned int now,bool ads,float seconds,float elapsedMilliseconds=-1,bool graphReady=true){
 if(!(seconds>.001f&&seconds<=30))return false;
 if(!s.initialized){s.target=s.phase=ads?1.0f:0.0f;s.lowering=0;s.lowerPerPhase=0;s.offset=s.offsetPerEase=0;s.stamp=now;s.initialized=true;return true;}
 unsigned int ms=now-s.stamp;s.stamp=now;
 // No cached delta is carried across an unavailable owner/frame.
 if(ms>1000)ms=0;
 // A complete half-clip traversal takes the ordinary full ADS entry duration.
 float elapsed=elapsedMilliseconds>=0&&elapsedMilliseconds<=1000?elapsedMilliseconds:(float)ms;
 float amount=elapsed/(seconds*2000.0f);
 const bool side=ads&&s.side&&graphReady;
 float target=ads?(side?.5f:1.0f):0.0f;
 float lowerTarget=side?1.0f:0.0f,oldEase=OffsetEase(s.lowering);
 if(target!=s.target)Retarget(s,target,lowerTarget);
 s.phase=Approach(s.phase,target,amount);
 // SIDE offset has its own phase: MAIN=1 and HIP=0 both require zero.
 s.lowering=s.phase==target?lowerTarget:Approach(s.lowering,lowerTarget,amount*s.lowerPerPhase);
 s.offset=s.lowering==lowerTarget?lowerTarget:s.offset+(OffsetEase(s.lowering)-oldEase)*s.offsetPerEase;
 if(s.offset<0)s.offset=0;if(s.offset>1)s.offset=1;
 return s.phase>=0&&s.phase<=1&&s.lowering>=0&&s.lowering<=1&&s.offset>=0&&s.offset<=1;
}
static float Magnification(float main,unsigned int capPermille){
 float cap=capPermille>=1000&&capPermille<=10000?(float)capPermille*.001f:1.5f;
 float value=main>1?1+(main-1)*.5f:1;return value<cap?value:cap;
}
static float RollRadians(int milliDegrees,float progress){if(milliDegrees< -30000||milliDegrees>30000)milliDegrees=15000;return (float)milliDegrees*.00001745329252f*progress;}
static float Distance(unsigned int millimeters,float lowering){
 return millimeters<=200&&lowering>=0&&lowering<=1?(float)millimeters*.001f*lowering:0;
}
// Camera-space horizontal translation, signed millimeters: right positive.
static float Horizontal(int millimeters,float lowering){
 return millimeters>=-500&&millimeters<=500&&lowering>=0&&lowering<=1?(float)millimeters*.001f*lowering:0;
}

}
