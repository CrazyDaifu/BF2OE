#pragma once
// R6 P-C37/P-C38 input conversion, not a weapon FOV table. All inputs are the
// current native raw values and the same receiver's live +30 scale.
namespace LensFovPolicy {
static bool finite(float v) { return v==v && v>=-3.4028234e38f && v<=3.4028234e38f; }
static bool angle(float v) { return finite(v) && v>0.0f && v<3.14159265f; }
static bool factor(float s,float& a) {
    if(!finite(s)||s<=0.0f)return false;
    a=s<=0.5625f?s*1.7777777910232544f:s>=0.800000011920929f?s*1.3333333730697632f:1.0f;
    return finite(a)&&a>0.0f;
}
static float tangentHalf(float value) {
    float result; const float half=0.5f;
    __asm {
        fld value
        fmul half
        fptan
        fstp st(0)
        fstp result
    }
    return result;
}
static bool magnification(float hip,float current,float a,float& result) {
    const float h=hip*a,c=current*a;
    if(!angle(h)||!angle(c))return false;
    const float th=tangentHalf(h),tc=tangentHalf(c);
    if(!finite(th)||!finite(tc)||th<=0.0f||tc<=0.0f)return false;
    result=th/tc; return finite(result)&&result>0.0f;
}
static bool admitted(float m,float threshold) {
    return finite(m)&&finite(threshold)&&threshold>=1.0f&&threshold<=8.0f&&m>threshold;
}
// Zero is reserved here for an explicit weapon override, never a global setting.
static bool thresholdQualified(float m,float threshold) {
    return threshold==0.0f?(finite(m)&&m>0.0f):admitted(m,threshold);
}
static bool supportsCoupling(float targetGain,float ratio) {
    return targetGain>1.0f&&targetGain>=ratio;
}
static bool map(float raw,float a,float ratio,float& output) {
    const float u=raw*a;
    if(!angle(u)||!finite(a)||a<=0.0f||!finite(ratio)||ratio<0.5f||ratio>4.0f)return false;
    if(ratio==1.0f){output=raw;return true;}
    const float half=0.5f;
    float transformed;
    __asm {
        fld u
        fmul half
        fptan
        fstp st(0)
        fmul ratio
        fld1
        fpatan
        fadd st(0),st(0)
        fstp transformed
    }
    output=transformed/a;
    return angle(transformed)&&finite(output)&&output>0.0f;
}

// A verified generic SIDE target switch retires an existing compensation.
// Interpolate FINAL camera inputs, not compensation ratios, using only native
// progress. Equal native input means equal output, even across render passes.
// No extra clock, duration, zoom multiplier, or native Player write is added.
static bool nativeHandover(float fromNative,float targetNative,float currentNative,
                          float fromOutput,float& progress,float& output) {
    if(!angle(fromNative)||!angle(targetNative)||!angle(currentNative)||!angle(fromOutput)||
       !finite(progress)||progress<0||progress>1)return false;
    const float span=targetNative-fromNative;
    float next=span!=0?(currentNative-fromNative)/span:1.0f;
    if(!finite(next))return false;
    if(next<0)next=0;if(next>1)next=1;
    if(next<progress)next=progress;
    progress=next;
    output=next>=1?targetNative:fromOutput+(targetNative-fromOutput)*next;
    return angle(output);
}

static float clamp01(float x){return x<0.0f?0.0f:x>1.0f?1.0f:x;}
// Apply the final-gain coefficient only as the existing lens split advances.
// Keep the original split state and effective lens ratio; never multiply K in
// the compositor. Late admission retains the original no-catch-up protection.
static bool finalCompensation(float configuredRatio,float effectiveRatio,
                              float compensationRatio,float coefficient,float& result) {
    if(!finite(configuredRatio)||configuredRatio<1.1f||configuredRatio>4.0f||
       !finite(effectiveRatio)||effectiveRatio<1.0f||effectiveRatio>configuredRatio||
       !finite(compensationRatio)||compensationRatio<1.0f||compensationRatio>4.0f||
       !finite(coefficient)||coefficient<1.0f||coefficient>2.0f)return false;
    if(coefficient==1.0f){result=compensationRatio;return true;}
    const float progress=clamp01((effectiveRatio-1.0f)/(configuredRatio-1.0f));
    const float gain=1.0f+(coefficient-1.0f)*progress;
    result=compensationRatio/gain;
    return finite(result)&&result>=0.5f&&result<=4.0f;
}
// D56: learned-session native progress. The three FOV inputs are raw native
// angles; scale is the verified current R6 receiver scale, not a gain. The
// caller latches the ADS target through native exit and owns authorization,
// threshold checks and target/settings changes. No clock or learned state here.
struct NativeProgress {
    bool valid;
    float inner,compensation,progress;
};
static NativeProgress nativeProgress(float nativeDefault,float nativeCurrent,
                                     float latchedAdsTarget,float scale,
                                     float configuredRatio,unsigned strengthPercent,
                                     float coefficient) {
    NativeProgress result={false,1.0f,1.0f,0.0f};
    if(!finite(configuredRatio)||configuredRatio<1.1f||configuredRatio>4.0f||
       !strengthPercent||strengthPercent>100u||
       !finite(coefficient)||coefficient<1.0f||coefficient>2.0f)return result;
    float a,currentGain,targetGain;
    if(!factor(scale,a)||!magnification(nativeDefault,nativeCurrent,a,currentGain)||
       !magnification(nativeDefault,latchedAdsTarget,a,targetGain)||
       !supportsCoupling(targetGain,configuredRatio))return result;
    const float progress=clamp01((currentGain-1.0f)/(targetGain-1.0f));
    // Exact endpoints also avoid a rounded I slightly exceeding configured S.
    const float inner=progress<=0.0f?1.0f:progress>=1.0f?configuredRatio:
                      1.0f+progress*(configuredRatio-1.0f);
    const float compensation=strengthPercent==100u?inner:
                             1.0f+(float(strengthPercent)/100.0f)*(inner-1.0f);
    float mapped;
    if(!finalCompensation(configuredRatio,inner,compensation,coefficient,mapped))return result;
    result.valid=true;result.inner=inner;result.compensation=mapped;result.progress=progress;
    return result;
}

}
