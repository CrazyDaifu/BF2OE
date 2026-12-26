// D5 current seed-connected row subset. Initial recognition belongs to the host.
sampler2D Scene : register(s0);
sampler2D Mask : register(s1);
sampler2D CurrentBounds : register(s2);
float4 Zoom : register(c0); // optical center UV, inverse ratio, thermal grade
float4 Scale : register(c1);
float4 NativeViewport : register(c2); // Exact current native pixel-edge bounds, never scaled/scissor bounds.
float4 ClipBounds : register(c3);
float4 Pixel : register(c4);
float4 Feather : register(c5);
float4 LiveControl : register(c8); // requested feather (-1 automatic), maximum viewport-short-side extent percent (1..85)
// Necessary current bbox safety only; no centroid/density/topology/rim reproof.
// Integer spans are exact here. The shorter viewport axis cannot exceed
// 2048 at the supported 4M-pixel cap, so both products are exact at the limit.
void clipSeedBounds(float4 b) {
    float2 extent=b.zw-b.xy,view=NativeViewport.zw-NativeViewport.xy;
    // LiveControl.y is already sanitized when binding the shared compositor.
    float longer=max(extent.x,extent.y);
    clip(float4(b.xy-NativeViewport.xy,NativeViewport.zw-b.zw)-1);
    clip(float3(min(extent.x,extent.y)-2,longer-4,min(view.x,view.y)*LiveControl.y-longer*100));
}
static bool columns,connected;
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
    float2 q=columns?float2(qi.y,qi.x-liveBounds.x):qi;
    float4 span=tex2Dlod(Mask,float4(.5,(q.y+.5)/Pixel.y,0,0));
    float2 inside=step(span.xz,q.x)-step(span.yw,q.x);
    return max(inside.x,connected?inside.y:0)*valid.x*valid.y;
}
#ifdef BF2OE_UNSCALED
#define ZOOM_INV 1.0
#else
#define ZOOM_INV Scale.z
#endif
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,ZOOM_INV)
#define RADIAL_CONTEXT_PARAMETER ,float4 liveBounds,float4 rayBounds
#define RADIAL_BOUNDS_VALUE rayBounds
#define RADIAL_PACKED_RUNS
#include "gpu_radial_transition.hlsli"
#include "lens_thermal_grade.hlsli"
#undef maskAtPixel
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,Zoom.w>.5?1.0:ZOOM_INV)
float liveInwardWeight(float2 p,float radius,float4 liveBounds) {
    float distance=max(radius,.0001);
    [loop] for(int i=1;i<=8;++i){
        float offset=i<=4?i:i*2-4;
        if(offset-.5<radius){
            // Reuse one pair of row probes for the two axes on ps_3_0.
            float support=1;
            [loop] for(int axis=0;axis<2;++axis){
                float2 stepXY=axis==0?float2(offset,0):float2(0,offset);
                support=min(support,min(maskAtPixel(p+stepXY),maskAtPixel(p-stepXY)));
            }
            if(support<.5)distance=min(distance,offset-.5);
        }
    }
    float t=saturate(distance/max(radius,.0001));return t*t*(3-2*t);
}
#undef maskAtPixel
#define maskAtPixel(p) liveMaskAtPixel(p,liveBounds,ZOOM_INV)
float4 main(float2 uv:TEXCOORD0,float2 pos:VPOS):COLOR0 {
    float4 liveBounds=tex2Dlod(CurrentBounds,float4(.5,.5,0,0));
    clipSeedBounds(liveBounds);
    float kind=tex2Dlod(Mask,float4(.5,.5/Pixel.y,0,0)).z;
    columns=kind==2;connected=kind==3;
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
