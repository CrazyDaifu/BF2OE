#pragma once
// Presentation phase is independent of the native zoom level. A reversal
// travels the same curve backwards from the already displayed phase.
namespace AdsFovCurve {
static bool finite(float v){return v==v&&v>=-3.4028234e38f&&v<=3.4028234e38f;}
static float clamp(float v){return v<0?0:(v>1?1:v);}
static float weight(float phase,float delay){
 float u=clamp((phase-delay)/(1.0f-delay));return u*u*(3.0f-2.0f*u);
}
static float sample(float phase,float delay,float hip,float ads){return hip+(ads-hip)*weight(phase,delay);}
static float advance(float phase,bool aiming,float dt,float duration){return clamp(phase+(aiming?dt:-dt)/duration);}
static float inverse(float current,float delay,float hip,float ads){
 float w=clamp((current-hip)/(ads-hip));if(w<=0)return 0;if(w>=1)return 1;
 float lo=0,hi=1;
 for(unsigned int i=0;i<22;i++){float m=(lo+hi)*.5f,s=m*m*(3-2*m);if(s<w)lo=m;else hi=m;}
 return delay+(1-delay)*(lo+hi)*.5f;
}
}
