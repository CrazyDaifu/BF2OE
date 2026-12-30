#include <cstdio>
#include <cmath>
#include <initializer_list>
#include "PlayerSpringAmplitude.h"

static int checks=0;
static const char* failure=nullptr;
static void Check(bool ok,const char* name){if(ok){++checks;return;}if(!failure)failure=name;}
static float Clamp(float a,float b,float c){float v=a;SoldierSpringZoomFovClamp(&v,b,c);return v;}

int main(){
    const float hip=1.0f,first=0.5f;
    Check(Clamp(hip,first,hip)==hip,"hip FOV is untouched");
    Check(Clamp(first,first,hip)==first,"first ADS FOV is untouched");
    Check(Clamp(0.25f,first,hip)==first,"second ADS FOV clamps to the first ADS factor");
    Check(Clamp(0.125f,first,hip)==first,"third ADS FOV clamps to the first ADS factor");
    Check(Clamp(0.02f,first,hip)==first,"narrowest ADS FOV clamps to the first ADS factor");
    Check(Clamp(0.75f,first,hip)==0.75f,"zoom-out/transition between hip and first ADS is untouched");
    Check(Clamp(0.25f,-1.0f,hip)==0.25f,"weapon without ADS is untouched");
    Check(Clamp(0.25f,0.0f,hip)==0.25f,"non-positive first ADS factor is untouched");
    Check(Clamp(0.25f,1.0f,1.0f)==0.25f,"first ADS factor not below hip FOV is untouched");
    Check(Clamp(0.25f,1.5f,1.0f)==0.25f,"non-monotonic zoom template is untouched");
    const float nan=std::nanf("");
    Check(Clamp(nan,first,hip)!=Clamp(nan,first,hip),"NaN current FOV stays NaN/unmodified");
    float value=0.25f;
    SoldierSpringZoomFovClamp(nullptr,first,hip);
    SoldierSpringZoomFovClamp(&value,first,hip);
    Check(value==first,"null target is ignored while valid target clamps");
    // The native amplitude factor is (1-t)+t/(6*zoomDamping), with
    // t = 1-(F-first)/(hip-first). Clamping F to first makes t=1 for every
    // narrower level, so it equals the stable first-ADS amplitude.
    const float zd=10.0f;
    auto amplitude=[](float f,float b,float c,float damping){float t=1.0f-(f-b)/(c-b);return (1.0f-t)+t/(6.0f*damping);};
    const float firstAmp=amplitude(first,first,hip,zd);
    const float rawSecond=amplitude(0.25f,first,hip,zd);
    Check(rawSecond<0.0f&&std::fabs(rawSecond)>std::fabs(firstAmp),"raw higher level is negative and larger before the clamp");
    for(float f:{0.25f,0.125f,0.08f,0.04f,0.02f}){
        const float clamped=Clamp(f,first,hip);
        Check(std::fabs(amplitude(clamped,first,hip,zd)-firstAmp)<1e-6f,"clamped amplitude equals first-ADS amplitude");
    }
    Check(std::fabs(amplitude(hip,first,hip,zd)-1.0f)<1e-6f,"hip amplitude formula is unchanged");
    std::printf("checks=%d failure=%s\n",checks,failure?failure:"");
    return failure?1:0;
}
