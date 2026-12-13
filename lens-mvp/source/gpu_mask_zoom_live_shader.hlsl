// D4 current-frame GPU bbox; no CPU readback. This only renders an already
// identity-locked Legacy whole draw. It is not a new recognition shader.
sampler2D Scene : register(s0);
sampler2D Mask : register(s1);
sampler2D CurrentBounds : register(s2);
float4 Zoom : register(c0); // optical center UV, inverse ratio, thermal grade
float4 Scale : register(c1);
float4 NativeViewport : register(c2); // Exact native pixel-edge viewport; never scale/scissor bounds.
float4 ClipBounds : register(c3);
float4 Pixel : register(c4);
float4 Feather : register(c5);
float4 LiveControl : register(c8); // requested feather (-1 automatic), maximum viewport-short-side extent percent (1..85)
// Bounding limit only. Current Legacy bounds come from the current native draw.
float maximumExtent(float view,float percent) {
    float hundreds=floor(view/100);
    return hundreds*percent+floor((view-hundreds*100)*percent/100);
}
bool liveBoundsEligible(float4 b) {
    float2 extent=b.zw-b.xy,view=NativeViewport.zw-NativeViewport.xy;
    if(!(view.x>0&&view.y>0&&extent.x>0&&extent.y>0))return false;
    float percent=(LiveControl.y>=1&&LiveControl.y<=85)?LiveControl.y:80;
    float limit=maximumExtent(min(view.x,view.y),percent);
    return extent.x<=limit&&extent.y<=limit;
}
float liveMaskAtPixel(float2 p,float4 liveBounds,float inverseScale) {
    float2 uv=(p+.5)/Pixel.xy;
    float2 valid=step(ClipBounds.xy,uv)*(1-step(ClipBounds.zw,uv));
#ifdef BF2OE_UNSCALED
    float2 qi=p;
#else
    float2 center=(liveBounds.xy+liveBounds.zw)*.5;
    float2 qi=floor(center+(p+.5-center)*inverseScale);
#endif
    valid*=step(liveBounds.xy,qi)*(1-step(liveBounds.zw,qi));
    return tex2Dlod(Mask,float4((qi+.5)/Pixel.xy,0,0)).a*valid.x*valid.y;
}
#ifdef BF2OE_UNSCALED
#define ZOOM_INV 1.0
#else
#define ZOOM_INV Scale.z
#endif
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,ZOOM_INV)
#define RADIAL_CONTEXT_PARAMETER ,float4 liveBounds,float4 rayBounds
#define RADIAL_BOUNDS_VALUE rayBounds
#include "gpu_radial_transition.hlsli"
#include "lens_thermal_grade.hlsli"
#undef maskAtPixel
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,Zoom.w>.5?1.0:ZOOM_INV)
float liveInwardWeight(float2 p,float radius,float4 liveBounds) {
    float distance=max(radius,.0001);
    [loop] for(int i=1;i<=8;++i){
        float offset=i<=4?i:i*2-4;
        if(offset-.5<radius){
            float support=min(min(maskAtPixel(p+float2(offset,0)),maskAtPixel(p-float2(offset,0))),
                min(maskAtPixel(p+float2(0,offset)),maskAtPixel(p-float2(0,offset))));
            if(support<.5)distance=min(distance,offset-.5);
        }
    }
    float t=saturate(distance/max(radius,.0001));return t*t*(3-2*t);
}
#undef maskAtPixel
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,ZOOM_INV)
float4 main(float2 uv:TEXCOORD0,float2 pos:VPOS):COLOR0 {
    float4 liveBounds=tex2Dlod(CurrentBounds,float4(.5,.5,0,0));
    clip(liveBoundsEligible(liveBounds)?1:-1);
    clip(min(liveBounds.z-liveBounds.x,liveBounds.w-liveBounds.y)-.5);
    float2 p=floor(pos);
    float2 liveCenter=(liveBounds.xy+liveBounds.zw)*.5;
    // The post effect uses the physical aperture even when zoom is inset.
#ifdef BF2OE_UNSCALED
    clip(float4(p-liveBounds.xy,liveBounds.zw-p-.5));
#else
    float2 reach=(liveBounds.zw-liveBounds.xy)*(.5/(Zoom.w>.5?min(1,Scale.z):Scale.z))+1;
    clip(reach-abs(p-liveCenter));
#endif
    float zoomCoverage=maskAtPixel(p);
#ifdef BF2OE_UNSCALED
    float postCoverage=zoomCoverage;
#else
    float postCoverage=0;
    [branch] if(Zoom.w>.5)postCoverage=liveMaskAtPixel(p,liveBounds,1.0);
#endif
    clip(max(zoomCoverage,postCoverage)-.5);
    float weight = 0;
    [branch] if (RadialControl.x <= 0 || Zoom.w > .5) {
        float shortSide=min(liveBounds.z-liveBounds.x,liveBounds.w-liveBounds.y)/(Zoom.w>.5?1.0:ZOOM_INV);
        float feather=LiveControl.x<0?clamp(floor(shortSide*.05+.5),4,12):LiveControl.x;
        weight=Feather.y*liveInwardWeight(p,Feather.y>0?feather:0,liveBounds);
    }
    bool radial=RadialControl.x>0;
#ifndef BF2OE_UNSCALED
    // Outside the physical pane an expanded zoom must not inherit zero
    // opacity from the post-only edge feather.
    if(Zoom.w>.5&&postCoverage<.5)weight=Feather.y;
#endif
    float2 source=zoomCoverage>.5?lensLinearSource(uv):uv;
    [branch] if(radial&&zoomCoverage>.5){
        float2 center=(liveBounds.xy+liveBounds.zw)*.5;
        float2 radius=(liveBounds.zw-liveBounds.xy)*(.5/ZOOM_INV);
        float4 rayBounds=float4(center-radius-4,center+radius+4);
        source=radialSource(uv,p,Pixel.xy,Feather.y,liveBounds,rayBounds);
    }
    return lensCompositeColor(uv, source, Pixel.xy, weight, radial, postCoverage>.5);
}
